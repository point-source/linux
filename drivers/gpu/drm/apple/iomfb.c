// SPDX-License-Identifier: GPL-2.0-only OR MIT
/*
 * Copyright 2021 Alyssa Rosenzweig
 * Copyright The Asahi Linux Contributors
 * Copyright (c) The Gravity Linux Contributors
 *
 * Thin C host-operations shim and DRM/KMS bridge for the Rust IOMFB engine.
 * All per-chip protocol framing, RPC dispatch tables, swap encoding, and
 * power/modeset state machines live in `iomfb_engine.rs` and `iomfb_tables.rs`.
 */

#include <kunit/visibility.h>
#include <kunit/static_stub.h>
#include <linux/align.h>
#include <linux/backlight.h>
#include <linux/bitfield.h>
#include <linux/bitmap.h>
#include <linux/clk.h>
#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/iommu.h>
#include <linux/kref.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/soc/apple/rtkit.h>
#include <linux/unaligned.h>

#include <drm/drm_atomic.h>
#include <linux/hdmi.h>
#include <drm/drm_edid.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_modes.h>
#include <drm/drm_modeset_lock.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_vblank.h>

#include "dcp.h"
#include "dcp-internal.h"
#include "dcp_rs_ffi.h"
#include "iomfb.h"
#include "parser.h"
#include "plane.h"
#include "retirement.h"
#include "trace.h"


static_assert(sizeof(struct dcp_rs_host_state) == 88);
static_assert(sizeof(struct dcp_rs_host_bw_info) == 32);
static_assert(sizeof(struct dcp_rs_flush_plane_snap) == 560);
static_assert(sizeof(struct dcp_rs_flush_snapshot) == 2328);
static_assert(sizeof(struct dcp_rs_modeset_snap) == 16);

#define REG_DOORBELL_BIT(idx) (2 + (idx))

/* Wait for retained display-off settle before A500 on 26.6+ retirement. */
static unsigned int retire_display_off_settle_ms = 500;
module_param(retire_display_off_settle_ms, uint, 0644);
MODULE_PARM_DESC(retire_display_off_settle_ms,
		 "Delay (ms) between display-off and A500 during retirement");

static inline u64 dcpep_set_shmem(u64 dart_va)
{
	return FIELD_PREP(IOMFB_MESSAGE_TYPE, IOMFB_MESSAGE_TYPE_SET_SHMEM) |
		FIELD_PREP(IOMFB_SHMEM_FLAG, IOMFB_SHMEM_FLAG_VALUE) |
		FIELD_PREP(IOMFB_SHMEM_DVA, dart_va);
}

/* ---- Refcounted completion cookies for async Rust continuations ---- */

struct dcp_rs_wait {
	struct kref refcount;
	struct completion done;
	int err;
	u32 val;
};

static void dcp_rs_wait_release(struct kref *ref)
{
	kfree(container_of(ref, struct dcp_rs_wait, refcount));
}

void *dcp_host_wait_new(void)
{
	struct dcp_rs_wait *w = kzalloc(sizeof(*w), GFP_KERNEL);

	if (!w)
		return NULL;
	kref_init(&w->refcount);
	init_completion(&w->done);
	return w;
}

void dcp_host_wait_get(void *cookie)
{
	struct dcp_rs_wait *w = cookie;

	if (w)
		kref_get(&w->refcount);
}

void dcp_host_wait_put(void *cookie)
{
	struct dcp_rs_wait *w = cookie;

	if (w)
		kref_put(&w->refcount, dcp_rs_wait_release);
}

void dcp_host_wait_complete(void *cookie, int err, u32 val)
{
	struct dcp_rs_wait *w = cookie;

	if (!w)
		return;
	w->err = err;
	w->val = val;
	complete(&w->done);
}

int dcp_host_wait_timeout(void *cookie, u32 timeout_ms, u32 *val_out)
{
	struct dcp_rs_wait *w = cookie;
	unsigned long rem;

	if (!w)
		return -EINVAL;
	rem = wait_for_completion_timeout(&w->done, msecs_to_jiffies(timeout_ms));
	if (rem == 0)
		return -ETIMEDOUT;
	if (val_out)
		*val_out = w->val;
	if (w->err)
		return w->err;
	return 0;
}

/* ---- Transport & ordering hooks ---- */

void dcp_host_send_rtkit(void *dcp_ptr, u64 message)
{
	struct apple_dcp *dcp = dcp_ptr;

	dcp_send_message(dcp, IOMFB_ENDPOINT, message);
}

void dcp_host_dma_rmb(void)
{
	dma_rmb();
}

void dcp_host_dma_wmb(void)
{
	dma_wmb();
}

/* ---- Host state / clock / timer queries ---- */

void dcp_host_get_state(void *dcp_ptr, struct dcp_rs_host_state *out)
{
	struct apple_dcp *dcp = dcp_ptr;

	memset(out, 0, sizeof(*out));
	out->index = dcp->index;
	out->connector_type = dcp->connector_type;
	out->notch_height = dcp->notch_height;
	out->nr_modes = READ_ONCE(dcp->nr_modes);
	out->brightness_nits = dcp->brightness.nits;
	out->brightness_actual_nits = dcp->brightness.actual_nits;
	out->brightness_dac = dcp->brightness.dac;
	out->brightness_max = dcp->brightness.maximum;
	out->brightness_scale = dcp->brightness.scale ? dcp->brightness.scale : 1;
	out->brightness_has_bl_dev = dcp->brightness.bl_dev != NULL;
	if (dcp->brightness.bl_dev)
		out->brightness_requested_bl_dev =
			backlight_get_brightness(dcp->brightness.bl_dev);
	out->refresh_min = dcp->refresh_intervals.minimum;
	out->refresh_max = dcp->refresh_intervals.maximum;
	out->refresh_step = dcp->refresh_intervals.step;
	out->last_fw_present_ticks = READ_ONCE(dcp->last_fw_present_ticks);
	out->has_panel = dcp_has_panel(dcp);
	out->has_mini_led = dcp->panel.has_mini_led;
	out->is_t8132 = dcp_is_t8132(dcp);
	out->main_display = dcp->main_display;
	out->valid_mode = dcp->valid_mode;
	out->vrr_active = dcp->vrr_active;
	out->during_modeset = dcp->during_modeset;
	out->use_timestamps = dcp->use_timestamps;
	out->brightness_update = dcp->brightness.update;
	out->brightness_initialized = dcp->brightness.initialized;
	out->retirement_retained_display = dcp_retirement_retained_display(dcp);
	out->retirement_logically_off = dcp_retirement_logically_off(dcp);
	out->crc_enabled = dcp->crc_enabled;
	out->disable_rt_bandwidth = dcp_disable_rt_bandwidth;
}

void dcp_host_get_bw_info(void *dcp_ptr, struct dcp_rs_host_bw_info *out)
{
	struct apple_dcp *dcp = dcp_ptr;

	memset(out, 0, sizeof(*out));
	out->disabled = dcp_disable_rt_bandwidth;
	if (!dcp_disable_rt_bandwidth && dcp->disp_bw_scratch_index) {
		u32 index = dcp->disp_bw_scratch_index;

		out->has_scratch = true;
		out->scratch_addr = dcp->disp_registers[index]->start +
				    dcp->disp_bw_scratch_offset;
	}
	if (!dcp_disable_rt_bandwidth && dcp->disp_bw_doorbell_index) {
		u32 index = dcp->disp_bw_doorbell_index;

		out->has_doorbell = true;
		out->doorbell_addr = dcp->disp_registers[index]->start;
		out->doorbell_bit = REG_DOORBELL_BIT(dcp->index);
	}
}

u64 dcp_host_get_clk_rate(void *dcp_ptr)
{
	struct apple_dcp *dcp = dcp_ptr;

	return clk_get_rate(dcp->clk);
}

u64 dcp_host_get_time_ms(void)
{
	return ktime_to_ms(ktime_get_real());
}

u64 dcp_host_read_fw_time(void)
{
	return dcp_read_firmware_time();
}

void dcp_host_msleep(u32 ms)
{
	if (ms)
		msleep(ms);
}

/* ---- A18 Pro swap-ack synchronization ---- */

u64 dcp_host_swap_ack_seq(void *dcp_ptr)
{
	struct apple_dcp *dcp = dcp_ptr;

	return smp_load_acquire(&dcp->swap_ack_sequence);
}

void dcp_host_swap_ack_publish(void *dcp_ptr, u32 swap_id)
{
	struct apple_dcp *dcp = dcp_ptr;

	WRITE_ONCE(dcp->swap_acked_id, swap_id);
	smp_store_release(&dcp->swap_ack_sequence, dcp->swap_ack_sequence + 1);
	wake_up_all(&dcp->swap_ack_wait);
}

bool dcp_host_swap_ack_wait(void *dcp_ptr, u64 prev_seq, u32 swap_id,
			    u32 timeout_ms)
{
	struct apple_dcp *dcp = dcp_ptr;
	long ret;

	ret = wait_event_timeout(
		dcp->swap_ack_wait,
		smp_load_acquire(&dcp->swap_ack_sequence) != prev_seq &&
			READ_ONCE(dcp->swap_acked_id) == swap_id,
		msecs_to_jiffies(timeout_ms));
	return ret > 0;
}

/* ---- DMA / IOMMU / PIODMA / register mapping host ops ---- */

void dcp_host_alloc_buffer(void *dcp_ptr, u64 size, u64 *dva_out,
			   u64 *dva_size_out, u32 *id_out)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct dcp_mem_descriptor *memdesc;
	size_t aligned_4k, aligned_16k;
	u32 id;

	*dva_out = 0;
	*dva_size_out = 0;
	*id_out = 0;

	aligned_4k = ALIGN(size, 4096);
	id = find_first_zero_bit(dcp->memdesc_map, DCP_MAX_MAPPINGS);
	if (id >= DCP_MAX_MAPPINGS) {
		dev_warn(dcp->dev, "DCP overflowed mapping table, ignoring\n");
		return;
	}
	set_bit(id, dcp->memdesc_map);
	memdesc = &dcp->memdesc[id];
	memdesc->size = aligned_4k;

	aligned_16k = ALIGN(aligned_4k, SZ_16K);
	memdesc->buf = dma_alloc_coherent(dcp->dev, aligned_16k, &memdesc->dva,
					  GFP_KERNEL);
	if (!memdesc->buf) {
		clear_bit(id, dcp->memdesc_map);
		memdesc->size = 0;
		return;
	}
	dma_get_sgtable(dcp->dev, &memdesc->map, memdesc->buf, memdesc->dva,
			aligned_16k);

	*dva_out = memdesc->dva;
	*dva_size_out = aligned_4k;
	*id_out = id;
}

u8 dcp_host_release_mem_desc(void *dcp_ptr, u32 id)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct dcp_mem_descriptor *memdesc;
	size_t size;

	if (id >= DCP_MAX_MAPPINGS) {
		dev_warn(dcp->dev,
			 "unmap request for out of range mem_desc_id %u\n", id);
		return 0;
	}
	if (!test_and_clear_bit(id, dcp->memdesc_map)) {
		dev_warn(dcp->dev, "unmap request for unused mem_desc_id %u\n",
			 id);
		return 0;
	}

	memdesc = &dcp->memdesc[id];
	size = ALIGN(memdesc->size, SZ_16K);
	if (memdesc->buf) {
		sg_free_table(&memdesc->map);
		dma_free_coherent(dcp->dev, size, memdesc->buf, memdesc->dva);
		memdesc->buf = NULL;
		memset(&memdesc->map, 0, sizeof(memdesc->map));
	} else {
		memdesc->reg = 0;
	}
	memdesc->size = 0;
	return 1;
}

u32 dcp_host_map_piodma(void *dcp_ptr, u64 buf_id, u64 *dva_out)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct dcp_mem_descriptor *memdesc;
	ssize_t ret;

	*dva_out = 0;
	if (buf_id >= ARRAY_SIZE(dcp->memdesc))
		goto reject;

	memdesc = &dcp->memdesc[buf_id];
	if (!memdesc->map.sgl)
		goto reject;

	ret = iommu_map_sgtable(dcp->iommu_dom, memdesc->dva, &memdesc->map,
				IOMMU_READ | IOMMU_WRITE);
	if (ret < 0 || ret != ALIGN(memdesc->size, SZ_16K)) {
		dev_err(dcp->dev,
			"iommu_map_sgtable() returned %zd instead of %zu\n",
			ret, memdesc->size);
		goto reject;
	}
	*dva_out = memdesc->dva;
	return 0;

reject:
	dev_err(dcp->dev, "denying map of invalid buffer %llx for piodma\n",
		buf_id);
	return EINVAL;
}

void dcp_host_unmap_piodma(void *dcp_ptr, u64 buf_id, u64 dva)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct dcp_mem_descriptor *memdesc;

	if (buf_id >= ARRAY_SIZE(dcp->memdesc)) {
		dev_warn(dcp->dev, "unmap request for out of range buffer %llu\n",
			 buf_id);
		return;
	}
	memdesc = &dcp->memdesc[buf_id];
	if (!memdesc->buf) {
		dev_warn(dcp->dev,
			 "unmap for non-mapped buffer %llu iova:0x%08llx\n",
			 buf_id, dva);
		return;
	}
	if (memdesc->dva != dva) {
		dev_warn(dcp->dev,
			 "unmap buffer %llu address mismatch memdesc.dva:%llx dva:%llx\n",
			 buf_id, memdesc->dva, dva);
		return;
	}
	iommu_unmap(dcp->iommu_dom, memdesc->dva, ALIGN(memdesc->size, SZ_16K));
}

void dcp_host_map_physical(void *dcp_ptr, u64 paddr, u64 size, u64 *dva_out,
			   u64 *dva_size_out, u32 *id_out)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct dcp_rs_phys_range regs[MAX_DISP_REGISTERS];
	u64 aligned = 0;
	unsigned int i;
	dma_addr_t dva;
	u32 id;

	*dva_out = 0;
	*dva_size_out = 0;
	*id_out = 0;

	for (i = 0; i < dcp->nr_disp_registers && i < MAX_DISP_REGISTERS; ++i) {
		regs[i].start = dcp->disp_registers[i]->start;
		regs[i].end = dcp->disp_registers[i]->end;
	}
	if (dcp_rs_validate_phys_range(regs, i, paddr, size, &aligned)) {
		dev_err(dcp->dev, "refusing to map phys address %llx size %llx\n",
			paddr, size);
		return;
	}

	id = find_first_zero_bit(dcp->memdesc_map, DCP_MAX_MAPPINGS);
	if (id >= DCP_MAX_MAPPINGS) {
		dev_warn(dcp->dev, "DCP overflowed mapping table, ignoring\n");
		return;
	}
	set_bit(id, dcp->memdesc_map);
	dcp->memdesc[id].size = aligned;
	dcp->memdesc[id].reg = paddr;

	dva = dma_map_resource(dcp->dev, paddr, aligned, DMA_BIDIRECTIONAL, 0);
	WARN_ON(dva == DMA_MAPPING_ERROR);

	*dva_out = dva;
	*dva_size_out = aligned;
	*id_out = id;
}

u32 dcp_host_map_reg(void *dcp_ptr, u32 index, bool direct_pa, bool need_dva,
		     u64 *dva_out, u64 *addr_out, u64 *len_out)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct resource *rsrc;
	size_t size;

	*dva_out = 0;
	*addr_out = 0;
	*len_out = 0;

	if (index >= dcp->nr_disp_registers) {
		dev_warn(dcp->dev, "attempted to read invalid reg index %u\n",
			 index);
		return 1;
	}
	rsrc = dcp->disp_registers[index];
	size = resource_size(rsrc);
	*addr_out = rsrc->start;
	*len_out = size;

	if (need_dva) {
		if (direct_pa) {
			*dva_out = rsrc->start;
		} else {
			dma_addr_t dva = dma_map_resource(dcp->dev, rsrc->start,
							  size,
							  DMA_BIDIRECTIONAL, 0);
			WARN_ON(dva == DMA_MAPPING_ERROR);
			*dva_out = dva;
		}
	}
	return 0;
}

/* ---- DT / provider property / chunked OSSerialize dictionary helpers ---- */

u32 dcp_host_read_provider_prop(void *dcp_ptr, const char *key, u8 *out_buf,
				u32 cap)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct device_node *provider;
	const void *value;
	int size = 0;
	u32 copied = 0;

	provider = of_get_child_by_name(dcp->dev->of_node,
					"apple,provider-properties");
	if (!provider)
		return 0;

	value = of_get_property(provider, key, &size);
	if (value && size > 0 && (u32)size <= cap) {
		memcpy(out_buf, value, size);
		copied = size;
	}
	dev_info(dcp->dev,
		 "private provider property %s capacity=%u returned=%u\n",
		 key, cap, copied);
	of_node_put(provider);
	return copied;
}

u8 dcp_host_prop_start(void *dcp_ptr, u32 len)
{
	struct apple_dcp *dcp = dcp_ptr;

	if (dcp->chunks.data != NULL) {
		dev_warn(dcp->dev, "ignoring spurious transfer start\n");
		return 0;
	}
	/* Pair with dcp_tunnel_reset_modes() before parsing any modes. */
	dcp->chunks.tunnel_generation = smp_load_acquire(&dcp->tunnel_generation);
	dcp->chunks.length = len;
	dcp->chunks.data = devm_kzalloc(dcp->dev, len, GFP_KERNEL);
	if (!dcp->chunks.data) {
		dev_warn(dcp->dev, "failed to allocate chunks\n");
		return 0;
	}
	return 1;
}

u8 dcp_host_prop_chunk(void *dcp_ptr, const u8 *data, u32 offset, u32 len)
{
	struct apple_dcp *dcp = dcp_ptr;

	if (!dcp->chunks.data) {
		dev_warn(dcp->dev, "ignoring spurious chunk\n");
		return 0;
	}
	if ((u64)offset + (u64)len > dcp->chunks.length) {
		dev_warn(dcp->dev, "ignoring overflowing chunk\n");
		return 0;
	}
	memcpy(dcp->chunks.data + offset, data, len);
	return 1;
}

static void dcp_filter_420_modes(struct apple_dcp *dcp);

static void dcp_update_display_attributes(struct apple_dcp *dcp, int width_mm,
					  int height_mm, bool hdr10)
{
	unsigned int i;

	guard(mutex)(&dcp->modes_lock);
	if (dcp->chunks.tunnel_generation != dcp->tunnel_generation)
		return;

	if (!width_mm || !height_mm) {
		width_mm = dcp->panel.width_mm;
		height_mm = dcp->panel.height_mm;
	}

	WRITE_ONCE(dcp->sink_hdr10, hdr10);
	WRITE_ONCE(dcp->width_mm, width_mm);
	WRITE_ONCE(dcp->height_mm, height_mm);

	/* TimingElements may have arrived before DisplayAttributes. */
	for (i = 0; i < dcp->nr_modes; i++) {
		dcp->modes[i].mode.width_mm = width_mm;
		dcp->modes[i].mode.height_mm = height_mm;
	}
}

/* Take ownership even when the transfer belongs to a retired route. */
VISIBLE_IF_KUNIT void dcp_replace_modes(struct apple_dcp *dcp,
					struct dcp_display_mode *modes,
					unsigned int count)
{
	struct dcpavserv *av = &dcp->dcpavserv;

	guard(mutex)(&dcp->modes_lock);
	if (dcp->chunks.tunnel_generation != dcp->tunnel_generation) {
		kfree(modes);
		return;
	}

	kfree(dcp->modes);
	dcp->modes = modes;
	WRITE_ONCE(dcp->nr_modes, count);
	dcp_filter_420_modes(dcp);

	if (!count)
		return;

	guard(spinlock_irqsave)(&av->lock);
	if (av->waiting_for_modes && dcp->connector && READ_ONCE(dcp->connector->connected))
		schedule_work(&dcp->connector->hotplug_wq);
	av->waiting_for_modes = false;
}

u8 dcp_host_prop_end(void *dcp_ptr, const char *key)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct dcp_parse_ctx ctx;
	u8 ok = 1;
	int ret;

	if (!dcp->chunks.data) {
		dev_warn(dcp->dev, "ignoring spurious end\n");
		return 0;
	}

	ret = parse(dcp, dcp->chunks.data, dcp->chunks.length, &ctx);
	if (!strcmp(key, "DisplayAttributes")) {
		int width_mm = 0, height_mm = 0;
		bool hdr10 = false;

		if (!ret)
			ret = parse_display_attributes(&ctx, &width_mm, &height_mm, &hdr10);
		if (ret) {
			dev_warn(dcp->dev, "failed to parse display attributes\n");
			ok = 0;
		}

		dcp_update_display_attributes(dcp, width_mm, height_mm, hdr10);
	} else if (ret) {
		dev_warn(dcp->dev, "bad header on dcpav props\n");
		ok = 0;
	} else if (!strcmp(key, "TimingElements")) {
		struct dcp_display_mode *modes;
		unsigned int count;

		modes = enumerate_modes(&ctx, &count, READ_ONCE(dcp->width_mm),
					READ_ONCE(dcp->height_mm), dcp->notch_height);
		if (IS_ERR(modes)) {
			dev_warn(dcp->dev, "failed to parse modes\n");
			modes = NULL;
			count = 0;
			ok = 0;
		} else if (!count) {
			dev_warn(dcp->dev, "TimingElements without valid modes!\n");
		}

		dcp_replace_modes(dcp, modes, count);
	}

	/* move chunked data to connector to provide it via debugfs */
	dcp_connector_update_dict(dcp->connector, key, &dcp->chunks);
	dcp->chunks.data = NULL;
	dcp->chunks.length = 0;
	return ok;
}

bool dcp_host_get_panel_dims(void *dcp_ptr, u32 *w_out, u32 *h_out)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct device_node *fb;
	u32 width = 0, height = 0;

	scoped_guard(mutex, &dcp->modes_lock) {
		if (dcp->nr_modes == 1) {
			*w_out = dcp->modes[0].mode.hdisplay;
			*h_out = dcp->modes[0].mode.vdisplay;
			dev_info(dcp->dev, "using the sole firmware-advertised panel timing\n");
			return true;
		}
	}
	fb = of_find_compatible_node(NULL, NULL, "simple-framebuffer");
	if (fb) {
		of_property_read_u32(fb, "width", &width);
		of_property_read_u32(fb, "height", &height);
		of_node_put(fb);
	}
	if (width && height && width <= U16_MAX && height <= U16_MAX) {
		*w_out = width;
		*h_out = height;
		dev_info(dcp->dev,
			 "cold panel dimensions from the boot framebuffer\n");
		return true;
	}
	return false;
}

u32 dcp_host_primary_plane_id(void *dcp_ptr)
{
	struct apple_dcp *dcp = dcp_ptr;

	if (!dcp->crtc || !dcp->crtc->base.primary)
		return 0;
	return dcp->crtc->base.primary->base.id;
}

/* ---- Refresh intervals & backlight state updates ---- */

void dcp_host_set_refresh_intervals(void *dcp_ptr, u64 min_iv, u64 max_iv,
				    u64 step)
{
	struct apple_dcp *dcp = dcp_ptr;

	dcp->refresh_intervals.minimum = min_iv;
	dcp->refresh_intervals.maximum = max_iv;
	dcp->refresh_intervals.step = step;
}

void dcp_host_set_brightness_scale(void *dcp_ptr, s32 scale)
{
	struct apple_dcp *dcp = dcp_ptr;

	dcp->brightness.scale = scale;
}

void dcp_host_publish_nits(void *dcp_ptr, u32 raw_prop, bool schedule_register,
			   bool cap_max)
{
	struct apple_dcp *dcp = dcp_ptr;
	int scale = dcp->brightness.scale ? dcp->brightness.scale : 1;

	if (!dcp_has_panel(dcp))
		return;
	if (cap_max) {
		if (!dcp->brightness.initialized)
			dcp->brightness.nits = min_t(u32, raw_prop / scale,
						     dcp->brightness.maximum);
	} else {
		dcp->brightness.nits = raw_prop / scale;
		if (schedule_register && !dcp->brightness.bl_dev &&
		    dcp->brightness.maximum > 0)
			schedule_work(&dcp->bl_register_wq);
		trace_iomfb_brightness(dcp, raw_prop);
	}
}

void dcp_host_mark_brightness_update(void *dcp_ptr, bool schedule_wq)
{
	struct apple_dcp *dcp = dcp_ptr;

	dcp->brightness.update = true;
	if (schedule_wq)
		schedule_work(&dcp->bl_update_wq);
}

void dcp_host_clear_brightness_update(void *dcp_ptr, bool mark_initialized)
{
	struct apple_dcp *dcp = dcp_ptr;

	if (mark_initialized)
		dcp->brightness.initialized = true;
	dcp->brightness.update = false;
}

/* ---- Boot / hotplug / swap completion / mode-flag callbacks ---- */

void dcp_host_on_started(void *dcp_ptr, bool main_display,
			 bool init_m5_brightness, bool schedule_bl_v26)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct apple_connector *connector;

	dev_info(dcp->dev, "DCP is_main_display: %d\n", main_display ? 1 : 0);
	dcp->main_display = main_display;

	if (init_m5_brightness && !dcp->brightness.initialized &&
	    dcp->brightness.actual_nits >= 0)
		dcp->brightness.nits = min_t(u32, dcp->brightness.actual_nits,
					     dcp->brightness.maximum);

	connector = dcp->connector;
	if (connector) {
		connector->connected = READ_ONCE(dcp->nr_modes) > 0;
		schedule_work(&connector->hotplug_wq);
	}

	dcp->active = true;
	if (schedule_bl_v26 && dcp_has_panel(dcp) && dcp->brightness.maximum > 0)
		schedule_work(&dcp->bl_register_wq);

	complete(&dcp->start_done);
}

static bool dcp_set_connected(struct apple_dcp *dcp, bool connected)
{
	struct apple_connector *connector = dcp->connector;
	bool changed;

	lockdep_assert_held(&dcp->link_lock);
	changed = connector && READ_ONCE(connector->connected) != connected;
	if (!connected) {
		WRITE_ONCE(dcp->sink_hdr10, false);
		dcp->tunnel_probe = (struct dptx_probe){};
		WRITE_ONCE(dcp->hdr10_active, false);
	}
	if (!connected || changed)
		WRITE_ONCE(dcp->valid_mode, false);
	if (changed)
		WRITE_ONCE(connector->connected, connected);

	return changed;
}

/*
 * A port can be reused by a different sink. Retire the whole table,
 * including any transfer that started under the previous owner.
 * Even a request withdrawn before HPD can have delivered properties
 * while the port was still NULL.
 */
void dcp_tunnel_reset_modes(struct apple_dcp *dcp, struct dptx_port *port)
{
	KUNIT_STATIC_STUB_REDIRECT(dcp_tunnel_reset_modes, dcp, port);
	lockdep_assert_held(&dcp->hpd_mutex);

	guard(mutex)(&dcp->modes_lock);
	WRITE_ONCE(dcp->nr_modes, 0);
	kfree(dcp->modes);
	dcp->modes = NULL;
	WRITE_ONCE(dcp->sink_hdr10, false);
	dcpavserv_disconnect(&dcp->dcpavserv);
	WRITE_ONCE(dcp->width_mm, 0);
	WRITE_ONCE(dcp->height_mm, 0);
	WRITE_ONCE(dcp->tunnel_port, port);
	/* Publish the port before dcp_host_prop_start() snapshots its generation. */
	smp_store_release(&dcp->tunnel_generation, dcp->tunnel_generation + 1);
}

/*
 * A modeset can mask the only low callback. Once the watched source
 * has gone and withdrawal succeeded, no swap completion is guaranteed.
 * Leave the route to the normal worker after scanout stops.
 */
void dcp_tunnel_disconnected(struct apple_dcp *dcp)
{
	bool notify;

	KUNIT_STATIC_STUB_REDIRECT(dcp_tunnel_disconnected, dcp);
	lockdep_assert_held(&dcp->hpd_mutex);
	dcp_tunnel_reset_modes(dcp, NULL);
	scoped_guard(spinlock_irqsave, &dcp->link_lock)
		notify = dcp_set_connected(dcp, false);

	dcp_drm_crtc_vblank_next(dcp->crtc);
	if (notify)
		schedule_work(&dcp->connector->hotplug_wq);
}

static bool dcp_tunnel_hpd_pending(struct apple_dcp *dcp)
{
	lockdep_assert_held(&dcp->link_lock);
	return dcp->tunnel_hpd == DCP_TUNNEL_HPD_RESUMING ||
	       dcp->tunnel_hpd == DCP_TUNNEL_HPD_AWAIT_MODE ||
	       dcp->tunnel_hpd == DCP_TUNNEL_HPD_CONNECT_PENDING ||
	       dcp->tunnel_hpd == DCP_TUNNEL_HPD_DISCONNECT_PENDING;
}

void dcp_host_on_hotplug(void *dcp_ptr, u64 connected)
{
	struct apple_dcp *dcp = dcp_ptr;
	bool notify = false;
	bool modesetting;
	bool valid;

	if (dcp->main_display || dcp_retirement_logically_off(dcp))
		return;

	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		struct dptx_port *port = READ_ONCE(dcp->tunnel_port);

		/* Do not revive a lost route while the CRTC drains. */
		if (connected && READ_ONCE(dcp->tunnel_retiring))
			return;

		if (port && !connected)
			dptx_forget_idle_link(port);
		modesetting = dcp->during_modeset;
		/*
		 * A link-status retry can see the same low as the first
		 * modeset on resume. Follow the last callback on an attached
		 * tunnel too, without reconnecting a detached sink.
		 */
		if (dcp_tunnel_hpd_pending(dcp) ||
		    (modesetting && dcp->tunnel_hpd == DCP_TUNNEL_HPD_ASSERTED &&
		     dcp->connector && READ_ONCE(dcp->connector->connected))) {
			if (modesetting) {
				WRITE_ONCE(dcp->tunnel_hpd, connected ?
					   DCP_TUNNEL_HPD_CONNECT_PENDING :
					   DCP_TUNNEL_HPD_DISCONNECT_PENDING);
				return;
			}
			/* HPD can precede the first mode command on resume. */
			WRITE_ONCE(dcp->tunnel_hpd, connected ?
				   DCP_TUNNEL_HPD_AWAIT_MODE : DCP_TUNNEL_HPD_ASSERTED);
		}
		valid = dcp->valid_mode;
		if (!modesetting) {
			notify = dcp_set_connected(dcp, connected);
			if (connected && !notify)
				dcp_tunnel_link_changed(dcp);
		}
	}
	if (modesetting) {
		dev_info(dcp->dev,
			 "cb_hotplug() ignored during modeset connected:%llu\n",
			 connected);
		return;
	}

	dev_info(dcp->dev, "cb_hotplug() connected:%llu, valid_mode:%d\n",
		 connected, valid);

	if (!connected) {
		dcpavserv_disconnect(&dcp->dcpavserv);
		dcp_drm_crtc_vblank_next(dcp->crtc);
	}
	if (notify)
		schedule_work(&dcp->connector->hotplug_wq);
}

struct dcp_swap {
	struct list_head head;
	struct drm_framebuffer *fb[DCP_MAX_PLANES];
	unsigned long mask;
	u64 event_seq;
	u32 swap_id;
};

static void dcp_swap_put(struct dcp_swap *swap)
{
	if (!swap)
		return;

	for (int i = 0; i < DCP_MAX_PLANES; i++)
		if (swap->fb[i])
			drm_framebuffer_put(swap->fb[i]);
	kfree(swap);
}

static void dcp_swap_stage(struct apple_dcp *dcp, struct dcp_swap *next)
{
	struct dcp_swap *skipped;
	struct apple_crtc *crtc = dcp->crtc;

	if (next && crtc) {
		guard(spinlock_irqsave)(&crtc->base.dev->event_lock);
		if (crtc->event)
			next->event_seq = crtc->event_seq;
	}

	scoped_guard(spinlock_irqsave, &dcp->fb_lock) {
		skipped = dcp->staged;
		dcp->staged = next;
	}

	/* A no-op or disconnected flush need not reach swap submission. */
	dcp_swap_put(skipped);
}

void dcp_host_on_swap_start(void *dcp_ptr, u32 swap_id)
{
	struct apple_dcp *dcp = dcp_ptr;

	trace_iomfb_swap_submit(dcp, swap_id);

	guard(spinlock_irqsave)(&dcp->fb_lock);
	dcp->submitting = dcp->staged;
	dcp->staged = NULL;
	if (dcp->submitting) {
		dcp->submitting->swap_id = swap_id;
		list_add_tail(&dcp->submitting->head, &dcp->pending_swaps);
	}
}

/* Only the surfaces in this completed swap have been replaced. */
static u64 dcp_swap_present(struct apple_dcp *dcp, u32 swap_id)
{
	struct dcp_swap *frame, *prev, *tmp;
	unsigned int i;

	guard(spinlock_irqsave)(&dcp->fb_lock);
	list_for_each_entry(frame, &dcp->pending_swaps, head) {
		if (frame->swap_id == swap_id)
			goto found;
	}
	return 0;

found:
	for_each_set_bit(i, &frame->mask, DCP_MAX_PLANES)
		swap(frame->fb[i], dcp->scanout[i]);

	/* A later update can overtake a missing completion on the same layer. */
	list_for_each_entry_safe(prev, tmp, &dcp->pending_swaps, head) {
		if (prev == frame)
			break;
		prev->mask &= ~frame->mask;
		if (!prev->mask) {
			if (dcp->submitting == prev)
				dcp->submitting = NULL;
			list_move_tail(&prev->head, &dcp->retired_swaps);
		}
	}
	if (dcp->submitting == frame)
		dcp->submitting = NULL;
	list_move_tail(&frame->head, &dcp->retired_swaps);
	return frame->event_seq;
}

static u64 dcp_swap_finish(struct apple_dcp *dcp, bool failed, bool clear)
{
	struct dcp_swap *frame, *tmp;
	u64 event_seq = 0;
	LIST_HEAD(done);

	scoped_guard(spinlock_irqsave, &dcp->fb_lock) {
		if (!failed)
			list_splice_init(&dcp->retired_swaps, &done);
		if (!clear) {
			if (failed && dcp->submitting) {
				event_seq = dcp->submitting->event_seq;
				list_move_tail(&dcp->submitting->head, &done);
			}
			dcp->submitting = NULL;
		}
	}

	list_for_each_entry_safe(frame, tmp, &done, head)
		dcp_swap_put(frame);
	return event_seq;
}

void dcp_host_on_swap_complete(void *dcp_ptr, u32 swap_id, bool is_v26_6,
			       u8 opaque0, u64 opaque_ts, const u64 *timestamps,
			       bool check_neo_blank)
{
	struct apple_dcp *dcp = dcp_ptr;
	unsigned long irqflags;
	ktime_t now, present;
	u64 counter = 0, event_seq;
	bool from_hw_ts = false;

	local_irq_save(irqflags);
	now = ktime_get();
	if (is_v26_6 && timestamps)
		counter = dcp_read_firmware_time();
	local_irq_restore(irqflags);

	present = now;

	if (is_v26_6 && timestamps) {
		u64 presented = timestamps[2];

		if (presented && presented <= counter &&
		    counter - presented < 24000000) {
			u64 age_ns = mul_u64_u32_div(counter - presented,
						     NSEC_PER_SEC, 24000000);
			present = ktime_sub_ns(now, age_ns);
			from_hw_ts = true;

			if (presented >= READ_ONCE(dcp->last_fw_present_ticks))
				WRITE_ONCE(dcp->last_fw_present_ticks, presented);
		}

		trace_iomfb_swap_complete(dcp, swap_id);
		trace_iomfb_swap_timing(dcp, swap_id, opaque0, opaque_ts,
					counter, timestamps[0], timestamps[1],
					timestamps[2], timestamps[3],
					timestamps[4]);
	} else {
		trace_iomfb_swap_complete(dcp, swap_id);
	}

	event_seq = dcp_swap_present(dcp, swap_id);

	if (check_neo_blank && smp_load_acquire(&dcp->modeset_blank_valid) &&
	    swap_id == READ_ONCE(dcp->modeset_blank_id)) {
		WRITE_ONCE(dcp->modeset_blank_valid, false);
		return;
	}

	dcp_drm_crtc_page_flip(dcp, present, from_hw_ts, event_seq);
	if (dcp->crc_enabled) {
		u32 crc32 = 0;

		drm_crtc_add_crc_entry(&dcp->crtc->base, true, swap_id, &crc32);
	}
}

void dcp_host_on_swap_submitted(void *dcp_ptr, u32 ret_status, bool is_clear)
{
	struct apple_dcp *dcp = dcp_ptr;
	u64 event_seq;

	event_seq = dcp_swap_finish(dcp, ret_status, is_clear);
	if (ret_status) {
		dev_err(dcp->dev, "%s failed! status %u\n",
			is_clear ? "swap_clear" : "swap", ret_status);
		dcp_complete_swap(dcp->crtc, event_seq, false);
	}
}

/* The command engine rejected this flush before it acquired a swap ID. */
void dcp_host_skip_swap(void *dcp_ptr, bool defer)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct dcp_swap *frame;

	scoped_guard(spinlock_irqsave, &dcp->fb_lock) {
		frame = dcp->staged;
		dcp->staged = NULL;
	}
	if (!frame)
		return;

	dcp_complete_swap(dcp->crtc, frame->event_seq, defer);
	dcp_swap_put(frame);
}

void dcp_host_set_crashed(void *dcp_ptr)
{
	struct apple_dcp *dcp = dcp_ptr;
	bool was_crashed = dcp->crashed;

	dcp->crashed = true;
	dcp_drm_crtc_vblank(dcp->crtc);
	if (!was_crashed && dcp->connector) {
		dcp->connector->connected = 0;
		dcpavserv_disconnect(&dcp->dcpavserv);
		schedule_work(&dcp->connector->hotplug_wq);
	}
}

void dcp_host_set_mode_flags(void *dcp_ptr, s32 during_modeset, s32 valid_mode,
			     s32 vrr_active, bool clear_present_ticks,
			     s32 use_timestamps)
{
	struct apple_dcp *dcp = dcp_ptr;
	bool notify = false;

	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (during_modeset > 0)
			dcp->tunnel_stream = (struct dptx_stream){};
		if (during_modeset >= 0)
			dcp->during_modeset = !!during_modeset;
		/*
		 * Firmware can accept the old timing even with the link down.
		 * Fail the modeset without withdrawing the route.
		 */
		if (!during_modeset && dcp->tunnel_hpd == DCP_TUNNEL_HPD_DISCONNECT_PENDING)
			valid_mode = 0;
		if (valid_mode >= 0)
			WRITE_ONCE(dcp->valid_mode, !!valid_mode);
		if (!during_modeset && dcp_tunnel_hpd_pending(dcp)) {
			if (dcp->tunnel_hpd == DCP_TUNNEL_HPD_CONNECT_PENDING && valid_mode == 1 &&
			    !dcp->crashed && !dcp->unbinding && dcp->connector &&
			    !dcp->connector->connected) {
				dcp->connector->connected = true;
				notify = true;
			}
			WRITE_ONCE(dcp->tunnel_hpd, DCP_TUNNEL_HPD_ASSERTED);
		}
		if (!during_modeset && !notify && valid_mode == 1)
			dcp_tunnel_link_changed(dcp);
	}
	if (vrr_active >= 0)
		dcp->vrr_active = !!vrr_active;
	if (clear_present_ticks)
		WRITE_ONCE(dcp->last_fw_present_ticks, 0);
	if (use_timestamps >= 0)
		dcp->use_timestamps = !!use_timestamps;
	if (notify) {
		dev_info(dcp->dev, "DP tunnel connected during resume modeset\n");
		schedule_work(&dcp->connector->hotplug_wq);
	}
}

void dcp_host_set_modeset_blank(void *dcp_ptr, u32 swap_id, bool valid)
{
	struct apple_dcp *dcp = dcp_ptr;

	WRITE_ONCE(dcp->modeset_blank_id, swap_id);
	smp_store_release(&dcp->modeset_blank_valid, valid);
}

/* ---- ftrace bridges ---- */

void dcp_host_trace_push(void *dcp_ptr, const char *tag, const char *name,
			 u32 ctx, u16 offset, u8 depth)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct dcp_method_entry m = { .name = name };

	memcpy(m.tag, tag, 4);
	trace_iomfb_push(dcp, &m, ctx, offset, depth);
}

void dcp_host_trace_cb(void *dcp_ptr, int tag, const char *name)
{
	struct apple_dcp *dcp = dcp_ptr;

	trace_iomfb_callback(dcp, tag, name);
}

void dcp_host_trace_flush_encoded(void *dcp, u64 sequence, bool initializes,
				  u32 flags, u32 visible)
{
	trace_iomfb_flush_encoded(dcp, sequence, initializes, flags, visible);
}

void dcp_host_trace_flush_submitted(void *dcp, u64 sequence, u32 swap_id,
				    bool initializes, u32 flags, u32 visible,
				    u32 status, bool committed)
{
	trace_iomfb_flush_submitted(dcp, sequence, swap_id, initializes, flags,
				   visible, status, committed);
}

void dcp_host_trace_swap_intent(void *dcp_ptr, u32 swap_id, u32 w, u32 h)
{
	struct apple_dcp *dcp = dcp_ptr;

	trace_iomfb_swap_complete_intent_gated(dcp, swap_id, w, h);
}

void dcp_host_trace_abort_swap(void *dcp_ptr, u32 swap_id)
{
	struct apple_dcp *dcp = dcp_ptr;

	trace_iomfb_abort_swap_ap_gated(dcp, swap_id);
}

void dcp_host_log_rpc_err(void *dcp_ptr, u32 kind, u32 ctx, s32 tag, u32 a, u32 b)
{
	struct apple_dcp *dcp = dcp_ptr;

	switch (kind) {
	case 1:
		dev_warn_ratelimited(dcp->dev, "IOMFB RX validate failed ctx=%u off=%u len=%u\n",
				     ctx, a, b);
		break;
	case 2:
		dev_warn(dcp->dev, "IOMFB unknown callback D%03d ctx=%u in=%u out=%u\n",
			 tag, ctx, a, b);
		break;
	case 3:
		dev_warn(dcp->dev, "IOMFB callback D%03d failed ctx=%u in=%u out=%u\n",
			 tag, ctx, a, b);
		break;
	case 4:
		dev_warn_ratelimited(dcp->dev, "IOMFB ACK validate failed ctx=%u off=%u len=%u\n",
				     ctx, a, b);
		break;
	case 5:
		dev_warn_ratelimited(dcp->dev, "IOMFB bad wire tag 0x%08x ctx=%u in=%u out=%u\n",
				     (u32)tag, ctx, a, b);
		break;
	default:
		dev_warn_ratelimited(dcp->dev, "IOMFB RPC err kind=%u ctx=%u tag=%d a=%u b=%u\n",
				     kind, ctx, tag, a, b);
		break;
	}
}

/* ---- DRM hotplug, mode enumeration, and CRTC entry points ---- */

void dcp_hotplug(struct work_struct *work)
{
	struct apple_connector *connector;
	struct drm_connector *base;
	struct apple_dcp *dcp;

	connector = container_of(work, struct apple_connector, hotplug_wq);

	base = &connector->base;
	dcp = platform_get_drvdata(connector->dcp);
	dev_info(dcp->dev, "%s() connected:%d valid_mode:%d nr_modes:%u\n",
		 __func__, connector->connected, dcp->valid_mode, READ_ONCE(dcp->nr_modes));

	if (!connector->connected) {
		dptxep_tunnel_idle(dcp);
	} else {
		/*
		 * HPD clears valid_mode even on first connect. Only a connector
		 * already assigned to a CRTC has a mode to recover. Check the
		 * assignment and update link_status under the same lock as
		 * drm_connector_set_link_status_property().
		 */
		drm_modeset_lock(&base->dev->mode_config.connection_mutex, NULL);
		if (base->state && base->state->crtc && !READ_ONCE(dcp->valid_mode))
			base->state->link_status = DRM_LINK_STATUS_BAD;
		drm_modeset_unlock(&base->dev->mode_config.connection_mutex);
	}

	drm_kms_helper_connector_hotplug_event(base);
}

static bool dcp_vrr_capable(struct apple_dcp *dcp)
{
	unsigned int i;

	if (dcp->fw_compat != DCP_FIRMWARE_V_26_6 || !dcp_has_panel(dcp) ||
	    !dcp->main_display || !dcp->refresh_intervals.minimum ||
	    dcp->refresh_intervals.maximum <= dcp->refresh_intervals.minimum)
		return false;

	guard(mutex)(&dcp->modes_lock);
	for (i = 0; i < dcp->nr_modes; i++)
		if (dcp->modes[i].vrr)
			return true;

	return false;
}

static bool dcp_mode_clock_matches(int clock, int cea_clock)
{
	int fractional = DIV_ROUND_CLOSEST_ULL((u64)cea_clock * 1000, 1001);
	int integer = DIV_ROUND_CLOSEST_ULL((u64)cea_clock * 1001, 1000);

	return abs(clock - cea_clock) <= 1 ||
		abs(clock - fractional) <= 1 || abs(clock - integer) <= 1;
}

/*
 * TimingElements may be replaced between DRM probes. Reapply the current
 * sink's exclusions to every new table before a modeset can look it up.
 * Only the probe owns display_info. Use the bitmap saved under modes_lock.
 */
static void dcp_filter_420_modes(struct apple_dcp *dcp)
{
	struct apple_connector *conn = dcp->connector;
	const u32 sync = DRM_MODE_FLAG_PHSYNC | DRM_MODE_FLAG_NHSYNC |
			 DRM_MODE_FLAG_PVSYNC | DRM_MODE_FLAG_NVSYNC;
	unsigned long vic;
	unsigned int i;

	lockdep_assert_held(&dcp->modes_lock);

	/* A new EDID may lift a previous restriction. */
	for (i = 0; i < dcp->nr_modes; i++)
		if (dcp->modes[i].mode.status == MODE_NO_420)
			dcp->modes[i].mode.status = MODE_OK;

	if (!conn || !dcp->nr_modes || !READ_ONCE(dcp->dcpavserv.enabled) ||
	    conn->edid_generation != atomic_read(&dcp->dcpavserv.generation))
		return;

	for_each_set_bit(vic, conn->y420_only, BITS_PER_TYPE(conn->y420_only)) {
		struct drm_display_mode *cea;

		cea = drm_display_mode_from_cea_vic(conn->base.dev, vic);
		if (!cea)
			continue;

		for (i = 0; i < dcp->nr_modes; i++) {
			struct drm_display_mode *mode = &dcp->modes[i].mode;
			struct drm_display_mode candidate;

			if (!dcp_mode_clock_matches(mode->clock, cea->clock))
				continue;

			candidate = *mode;
			candidate.flags &= ~sync;
			candidate.flags |= cea->flags & sync;
			if (drm_mode_match(&candidate, cea,
					   DRM_MODE_MATCH_TIMINGS | DRM_MODE_MATCH_FLAGS))
				mode->status = MODE_NO_420;
		}
		drm_mode_destroy(conn->base.dev, cea);
	}
}

static bool dcp_edid_current(struct apple_connector *connector, struct apple_dcp *dcp)
{
	return connector->base.edid_blob_ptr && READ_ONCE(dcp->nr_modes) &&
	       READ_ONCE(dcp->dcpavserv.enabled) &&
	       connector->edid_generation == atomic_read(&dcp->dcpavserv.generation);
}

int dcp_get_modes(struct drm_connector *connector)
{
	struct apple_connector *apple_connector = to_apple_connector(connector);
	struct platform_device *pdev = apple_connector->dcp;
	struct apple_dcp *dcp = platform_get_drvdata(pdev);
	struct drm_device *dev = connector->dev;
	const struct hdr_static_metadata *hdr =
		&connector->display_info.hdr_sink_metadata.hdmi_type1;
	struct dcpavserv *av = &dcp->dcpavserv;
	const struct drm_edid *edid = NULL;
	struct drm_display_mode *mode;
	u32 generation = 0;
	bool fetch = false;
	int i, count = 0;

	drm_connector_set_vrr_capable_property(connector, dcp_vrr_capable(dcp));

	/* Keep the firmware call outside modes_lock. DRM owns the cached EDID. */
	scoped_guard(spinlock_irqsave, &av->lock) {
		bool ready = READ_ONCE(dcp->nr_modes);
		bool connected = READ_ONCE(apple_connector->connected);

		av->waiting_for_modes = connected && !ready;
		av->probed = connected && ready;
		fetch = ready && av->enabled && !dcp_edid_current(apple_connector, dcp);
	}
	if (fetch) {
		edid = dcpavserv_copy_edid(av, &generation);
		if (IS_ERR(edid)) {
			dev_dbg(dcp->dev, "copy_edid failed: %pe\n", edid);
			edid = NULL;
		}
	}

	guard(mutex)(&dcp->modes_lock);
	/* The following mode_valid calls describe this probe only. */
	scoped_guard(spinlock_irqsave, &dcp->link_lock)
		dcp->tunnel_probe = (struct dptx_probe){};

	if (edid && dcp->nr_modes && generation == atomic_read(&av->generation)) {
		if (drm_edid_connector_update(connector, edid)) {
			drm_edid_connector_update(connector, NULL);
		} else {
			apple_connector->edid_generation = generation;
			apple_connector->edid_has_size = connector->display_info.width_mm &&
							 connector->display_info.height_mm;
		}
	}
	drm_edid_free(edid);

	if (connector->edid_blob_ptr && !dcp_edid_current(apple_connector, dcp))
		drm_edid_connector_update(connector, NULL);

	/* The commit tail must not follow an unlocked EDID blob. */
	apple_connector->edid_hdr10 = connector->edid_blob_ptr &&
		(hdr->eotf & BIT(HDMI_EOTF_SMPTE_ST2084)) &&
		(hdr->metadata_type & BIT(HDMI_STATIC_METADATA_TYPE1));

	if (connector->edid_blob_ptr && !connector->ycbcr_420_allowed)
		bitmap_copy(apple_connector->y420_only, connector->display_info.hdmi.y420_vdb_modes,
			    BITS_PER_TYPE(apple_connector->y420_only));
	else
		bitmap_zero(apple_connector->y420_only, BITS_PER_TYPE(apple_connector->y420_only));
	dcp_filter_420_modes(dcp);

	/* Publish the current size under the DRM probe lock. Prefer the EDID. */
	if (!connector->edid_blob_ptr || !apple_connector->edid_has_size) {
		connector->display_info.width_mm = dcp->width_mm;
		connector->display_info.height_mm = dcp->height_mm;
	}

	for (i = 0; i < dcp->nr_modes; ++i) {
		struct drm_display_mode *fw_mode = &dcp->modes[i].mode;

		if (fw_mode->status != MODE_OK)
			continue;

		mode = drm_mode_duplicate(dev, fw_mode);
		if (!mode) {
			dev_err(dev->dev, "Failed to duplicate display mode\n");
			return 0;
		}

		drm_mode_probed_add(connector, mode);
		count++;
	}

	return count;
}

static struct dcp_display_mode *lookup_mode(struct apple_dcp *dcp,
					    const struct drm_display_mode *mode)
{
	struct dcp_display_mode *match = NULL;
	u32 flags = DRM_MODE_FLAG_PHSYNC | DRM_MODE_FLAG_NHSYNC |
		    DRM_MODE_FLAG_PVSYNC | DRM_MODE_FLAG_NVSYNC |
		    DRM_MODE_FLAG_INTERLACE;
	bool ambiguous = false;
	int i;

	lockdep_assert_held(&dcp->modes_lock);

	if (dcp_has_panel(dcp))
		flags = 0;

	for (i = 0; i < dcp->nr_modes; ++i) {
		struct dcp_display_mode *candidate = &dcp->modes[i];

		if (candidate->mode.status != MODE_OK ||
		    ((mode->flags ^ candidate->mode.flags) & flags) ||
		    !drm_mode_match(mode, &candidate->mode,
				    DRM_MODE_MATCH_TIMINGS | DRM_MODE_MATCH_CLOCK))
			continue;

		/* Different kHz clocks can have the same period in picoseconds. */
		if (mode->clock == candidate->mode.clock)
			return candidate;

		if (!match)
			match = candidate;
		else if (match->mode.clock != candidate->mode.clock)
			ambiguous = true;
	}

	return ambiguous ? NULL : match;
}

static bool dcp_vrr_requested(struct apple_dcp *dcp,
		       const struct drm_crtc_state *state)
{
	struct dcp_display_mode *mode;

	if (!state->active || !(state->vrr_enabled || dcp_force_vrr) ||
	    !dcp_vrr_capable(dcp))
		return false;

	guard(mutex)(&dcp->modes_lock);
	mode = lookup_mode(dcp, &state->mode);
	return mode && mode->vrr;
}

static unsigned int max_refresh;
module_param(max_refresh, uint, 0644);
MODULE_PARM_DESC(max_refresh, "Limit non-tunneled external refresh in Hz (0 = no limit)");

static struct dptx_link dcp_tunnel_link(struct apple_dcp *dcp, const struct dptx_port *port,
					bool allow_idle)
{
	struct apple_epic_service *service;
	struct dptx_link link;

	lockdep_assert_held(&dcp->link_lock);

	/* Only tables parsed with the unsafe and DSC exclusions are eligible. */
	if (!port || port != READ_ONCE(dcp->tunnel_port))
		return (struct dptx_link){};

	/* A setting from this sequence can still be paired with an old value. */
	if (port->changing_link)
		return (struct dptx_link){};

	link = port->active_link;
	service = READ_ONCE(dcp->tunnel_service);
	if (!service || service != port->service || READ_ONCE(dcp->tunnel_retiring) ||
	    !dptx_link_valid(dcp->tunnel_limit))
		return (struct dptx_link){};

	if (allow_idle && !link.rate && !link.lanes && !port->idle_pending &&
	    dcp_tunnel_active(dcp))
		link = port->idle_link;

	if (link.rate > dcp->tunnel_limit.rate || link.lanes > dcp->tunnel_limit.lanes)
		return (struct dptx_link){};

	return link;
}

/*
 * The route can be withdrawn or retrained while a color update is in
 * flight. Check again before asking for a swap ID. The claim outlives
 * HPD and an idle link is only a budget for a future modeset.
 */
bool dcp_host_can_start_swap(void *dcp_ptr)
{
	struct apple_dcp *dcp = dcp_ptr;
	struct dptx_link link;

	if (!dcp->connector || !READ_ONCE(dcp->connector->connected))
		return false;
	if (!READ_ONCE(dcp->tunnel_service))
		return !dcp_tunnel_active(dcp);

	guard(spinlock_irqsave)(&dcp->link_lock);
	if (dcp->tunnel_hpd != DCP_TUNNEL_HPD_ASSERTED || !dcp->valid_mode ||
	    !dcp->tunnel_stream.clock)
		return false;

	/* Confirmation and later link changes check the stream bandwidth. */
	link = dcp_tunnel_link(dcp, READ_ONCE(dcp->tunnel_port), false);
	return dptx_link_valid(link);
}

/*
 * A retrain can complete after the modeset reply. The final lane count
 * can also follow DID_CHANGE_LINK_CONFIG. Revisit a probe that ran
 * before the link, HPD or the modeset was ready.
 */
void dcp_tunnel_link_changed(struct apple_dcp *dcp)
{
	struct dptx_port *port = READ_ONCE(dcp->tunnel_port);
	struct dptx_link link;

	lockdep_assert_held(&dcp->link_lock);
	if (dcp->tunnel_hpd != DCP_TUNNEL_HPD_ASSERTED &&
	    dcp->tunnel_hpd != DCP_TUNNEL_HPD_AWAIT_MODE)
		return;
	if (!port || dcp->during_modeset || READ_ONCE(dcp->unbinding) ||
	    !dcp->connector || !READ_ONCE(dcp->connector->connected))
		return;

	/* An idle link can restore a mode to the list but cannot drive it. */
	link = dcp_tunnel_link(dcp, port, true);
	if (!dptx_link_valid(link))
		return;

	if (dcp->tunnel_stream.clock && dcp->crtc_active && dcp->valid_mode &&
	    dptx_link_valid(port->active_link) && !dcp_stream_fits(link, dcp->tunnel_stream)) {
		/* Keep the sink attached and request a bandwidth-compatible modeset. */
		WRITE_ONCE(dcp->valid_mode, false);
		dcp_drm_crtc_vblank_next(dcp->crtc);
	} else if (!dcp_probe_ready(&dcp->tunnel_probe, link)) {
		return;
	}

	dcp->tunnel_probe = (struct dptx_probe){};
	schedule_work(&dcp->connector->hotplug_wq);
}

static struct dcp_color_mode *dcp_tunnel_color(struct apple_dcp *dcp,
					       struct dcp_display_mode *mode, bool hdr)
{
	struct dptx_link link;

	scoped_guard(spinlock_irqsave, &dcp->link_lock)
		link = dcp_tunnel_link(dcp, mode->tunnel_port, true);

	return dcp_tunnel_link_color(mode, link, hdr);
}

static enum drm_mode_status dcp_tunnel_mode_valid(struct apple_dcp *dcp,
						  struct dcp_display_mode *mode)
{
	struct dptx_probe probe = {};
	struct dptx_link link;
	unsigned int i;

	if (dcp_tunnel_color(dcp, mode, false))
		return MODE_OK;

	/* Calculate the thresholds outside the transmitter callback lock. */
	dcp_probe_add_mode(&probe, mode);

	guard(spinlock_irqsave)(&dcp->link_lock);
	if (!mode->tunnel_port || mode->tunnel_port != READ_ONCE(dcp->tunnel_port) ||
	    READ_ONCE(dcp->tunnel_retiring) || !dcp->connector ||
	    !READ_ONCE(dcp->connector->connected))
		return MODE_CLOCK_HIGH;

	/* The final lane count may have arrived while computing the thresholds. */
	link = dcp_tunnel_link(dcp, mode->tunnel_port, true);
	if (dcp_probe_ready(&probe, link))
		return MODE_OK;

	for (i = 0; i < ARRAY_SIZE(probe.min_kbytes); i++) {
		u64 *needed = &dcp->tunnel_probe.min_kbytes[i];

		*needed = min_not_zero(*needed, probe.min_kbytes[i]);
	}

	return MODE_CLOCK_HIGH;
}

enum drm_mode_status dcp_mode_valid(struct drm_connector *connector,
				    const struct drm_display_mode *mode)
{
	struct apple_connector *apple_connector = to_apple_connector(connector);
	struct platform_device *pdev = apple_connector->dcp;
	struct apple_dcp *dcp = platform_get_drvdata(pdev);
	struct dcp_display_mode *match;

	guard(mutex)(&dcp->modes_lock);
	match = lookup_mode(dcp, mode);

	if (!match)
		return MODE_BAD;
	if (match->tunnel_port || READ_ONCE(dcp->tunnel_port))
		return dcp_tunnel_mode_valid(dcp, match);

	if (max_refresh && !dcp_has_panel(dcp) &&
	    drm_mode_vrefresh(mode) > max_refresh)
		return MODE_CLOCK_HIGH;
	return MODE_OK;
}

static bool dcp_hdr10_supported(struct apple_dcp *dcp, const struct dcp_display_mode *mode)
{
	struct apple_connector *connector = dcp->connector;

	lockdep_assert_held(&dcp->modes_lock);
	return mode->hdr10_rgb.score >= 0 && READ_ONCE(dcp->sink_hdr10) &&
	       connector->edid_hdr10 && READ_ONCE(dcp->dcpavserv.enabled) &&
	       connector->edid_generation == atomic_read(&dcp->dcpavserv.generation);
}

static bool dcp_same_color(const struct dcp_color_mode *a, const struct dcp_color_mode *b)
{
	return a->id == b->id && a->depth == b->depth && a->format == b->format &&
	       a->colorimetry == b->colorimetry && a->range == b->range && a->eotf == b->eotf;
}

static bool dcp_color_current(struct apple_dcp *dcp, const struct dcp_display_mode *mode,
			      const struct dcp_color_mode *color)
{
	unsigned int i;

	if (color->eotf == DCP_EOTF_ST_2084)
		return dcp_hdr10_supported(dcp, mode) && dcp_same_color(&mode->hdr10_rgb, color);

	for (i = 0; i < mode->num_colors; i++)
		if (dcp_same_color(&mode->colors[i], color))
			return true;

	return false;
}

/*
 * The controller can replace its tables during a modeset. Confirm the
 * programmed pair, even if a different color is now preferred.
 */
VISIBLE_IF_KUNIT bool dcp_tunnel_confirm_mode(struct apple_dcp *dcp,
					      const struct dcp_display_mode *selected,
					      const struct dcp_color_mode *color)
{
	struct dptx_stream stream = dcp_stream_requirements(&selected->mode, color);
	struct dcp_display_mode *mode;
	struct dptx_link link;

	guard(mutex)(&dcp->modes_lock);
	mode = lookup_mode(dcp, &selected->mode);
	if (!mode || mode->tunnel_port != selected->tunnel_port ||
	    mode->mode.clock != selected->mode.clock ||
	    mode->timing_mode_id != selected->timing_mode_id ||
	    !dcp_color_current(dcp, mode, color))
		return false;

	/* Close the gap between checking the active link and tracking changes. */
	guard(spinlock_irqsave)(&dcp->link_lock);
	link = dcp_tunnel_link(dcp, mode->tunnel_port, false);
	if (!dcp->valid_mode || !dcp_stream_fits(link, stream))
		return false;

	dcp->tunnel_stream = stream;
	return true;
}

static bool dcp_mode_available(struct apple_dcp *dcp, const struct drm_display_mode *requested,
			       bool hdr)
{
	struct dcp_display_mode *mode;

	guard(mutex)(&dcp->modes_lock);
	mode = lookup_mode(dcp, requested);
	if (!mode)
		return false;
	if (hdr && (!dcp->connector->base.edid_blob_ptr || !dcp_hdr10_supported(dcp, mode)))
		return false;
	if (mode->tunnel_port || READ_ONCE(dcp->tunnel_port))
		return dcp_tunnel_color(dcp, mode, hdr) != NULL;

	return true;
}

/*
 * Resume restores all CRTCs in one commit. Drop stale modes before one
 * unavailable display can prevent the others from being restored.
 */
bool dcp_crtc_can_restore(struct drm_crtc_state *cs, struct drm_atomic_commit *commit)
{
	struct apple_dcp *dcp = platform_get_drvdata(to_apple_crtc(cs->crtc)->dcp);
	struct drm_connector_state *conn;

	conn = drm_atomic_get_new_connector_state(commit, &dcp->connector->base);
	if (!conn || conn->crtc != cs->crtc)
		return false;

	return dcp_mode_available(dcp, &cs->mode, !!conn->hdr_output_metadata);
}

/*
 * Test only. Select a firmware PQ preset on a type 1 request. Arbitrary
 * mastering metadata is not forwarded through the DCP protocol here.
 */
int dcp_hdr10_atomic_check(struct drm_connector *connector,
			   struct drm_atomic_commit *commit)
{
	struct drm_connector_state *old, *new;
	struct drm_crtc_state *cs;
	struct apple_dcp *dcp = platform_get_drvdata(to_apple_connector(connector)->dcp);
	bool tunnel = READ_ONCE(dcp->tunnel_port);

	if (!connector->colorspace_property && !tunnel)
		return 0;

	old = drm_atomic_get_old_connector_state(commit, connector);
	new = drm_atomic_get_new_connector_state(commit, connector);
	if (!new->crtc)
		return 0;

	cs = drm_atomic_get_new_crtc_state(commit, new->crtc);
	if (!cs)
		return -EINVAL;

	if (!new->hdr_output_metadata && new->colorspace != DRM_MODE_COLORIMETRY_DEFAULT)
		return -EINVAL;

	if (new->hdr_output_metadata) {
		const struct hdr_output_metadata *meta = new->hdr_output_metadata->data;

		if (new->hdr_output_metadata->length != sizeof(*meta) ||
		    !dcp_hdr10_preset(meta) || !connector->colorspace_property ||
		    new->colorspace != DRM_MODE_COLORIMETRY_BT2020_RGB)
			return -EINVAL;
	}

	if (old->colorspace != new->colorspace ||
	    !drm_connector_atomic_hdr_metadata_equal(old, new))
		cs->connectors_changed = true;

	/*
	 * DRM pulls the connector into an ACTIVE-only update. The mode
	 * is still assigned even if its transmitter has powered down.
	 * Recheck the link at enable, after the power-on callback.
	 */
	if (tunnel && cs->active_changed && !cs->mode_changed && !cs->connectors_changed &&
	    cs->mode_blob == drm_atomic_get_old_crtc_state(commit, new->crtc)->mode_blob &&
	    (!new->hdr_output_metadata || connector->edid_blob_ptr))
		return 0;

	if ((tunnel || new->hdr_output_metadata) &&
	    !dcp_mode_available(dcp, &cs->mode, !!new->hdr_output_metadata))
		return -EINVAL;

	return 0;
}

int dcp_crtc_atomic_modeset(struct drm_crtc *crtc,
			    struct drm_atomic_commit *commit)
{
	struct apple_crtc *apple_crtc = to_apple_crtc(crtc);
	struct apple_dcp *dcp = platform_get_drvdata(apple_crtc->dcp);
	struct drm_crtc_state *crtc_state;
	struct dcp_display_mode selected, *mode = &selected;
	struct dcp_color_mode *cmode;
	struct dcp_rs_modeset_snap snap = {};
	struct drm_connector_state *conn_state;
	bool modeset, hdr10;
	u64 tunnel_generation;
	u32 color_id;
	int ret = -EINVAL;

	crtc_state = drm_atomic_get_new_crtc_state(commit, crtc);
	if (!crtc_state)
		return 0;

	modeset = drm_atomic_crtc_needs_modeset(crtc_state) || !dcp->valid_mode;
	if (!modeset)
		return 0;

	/* ignore no mode, poweroff is handled elsewhere */
	if (crtc_state->mode.hdisplay == 0 && crtc_state->mode.vdisplay == 0)
		return 0;

	hdr10 = false;
	if (dcp->connector->base.colorspace_property) {
		conn_state = drm_atomic_get_new_connector_state(commit, &dcp->connector->base);
		hdr10 = conn_state ? !!conn_state->hdr_output_metadata : dcp->hdr10_active;
	}

	/* Firmware can send a replacement table while handling the modeset. */
	scoped_guard(mutex, &dcp->modes_lock) {
		struct dcp_display_mode *match = lookup_mode(dcp, &crtc_state->mode);

		tunnel_generation = dcp->tunnel_generation;
		if (!match) {
			dev_err(dcp->dev, "no match for " DRM_MODE_FMT "\n",
				DRM_MODE_ARG(&crtc_state->mode));
			ret = -EIO;
			goto failed;
		}
		if (hdr10 && !dcp_hdr10_supported(dcp, match))
			goto failed;
		selected = *match;
	}

	if (mode->tunnel_port || READ_ONCE(dcp->tunnel_port)) {
		cmode = dcp_tunnel_color(dcp, mode, hdr10);
		if (!cmode)
			goto failed;
	} else {
		cmode = hdr10 ? &mode->hdr10_rgb : &mode->colors[0];
	}
	color_id = cmode->id;

	dev_info(dcp->dev,
		 "select_mode(color:%d timing:%d) " DRM_MODE_FMT "\n",
		 color_id, mode->timing_mode_id,
		 DRM_MODE_ARG(&crtc_state->mode));
	dev_info(dcp->dev,
		 "select_mode() color mode depth:%u format:%u colorimetry:%u eotf:%u range:%u vrr:%u\n",
		 cmode->depth, cmode->format, cmode->colorimetry,
		 cmode->eotf, cmode->range, mode->vrr);

	/*
	 * Keep the tunnel owner stable through the firmware call. The modes
	 * lock must remain available to incoming TimingElements callbacks.
	 */
	if (mode->tunnel_port) {
		mutex_lock(&dcp->hpd_mutex);
		if (tunnel_generation != dcp->tunnel_generation) {
			mutex_unlock(&dcp->hpd_mutex);
			return -ENOLINK;
		}
	}

	dcp->mode = (struct dcp_set_digital_out_mode_req){
		.color_mode_id = color_id,
		.timing_mode_id = mode->timing_mode_id,
	};
	dcp->use_timestamps = mode->vrr;

	snap.color_mode_id = color_id;
	snap.timing_mode_id = mode->timing_mode_id;
	snap.bootstrap_color_mode_id = mode->bootstrap.id;
	snap.has_bootstrap = mode->bootstrap.score >= 0;
	snap.mode_vrr = mode->vrr;

	ret = dcp_rs_iomfb_modeset(dcp->iomfb_rs, &snap);
	if (!ret && mode->tunnel_port && !dcp_tunnel_confirm_mode(dcp, mode, cmode))
		ret = -ENOLINK;
	if (!ret)
		dcp->hdr10_active = hdr10;
	if (mode->tunnel_port)
		mutex_unlock(&dcp->hpd_mutex);
	if (!ret)
		return 0;

failed:
	/* Atomic enable cannot return an error to userspace. */
	if (!READ_ONCE(dcp->tunnel_port))
		return ret;

	guard(mutex)(&dcp->hpd_mutex);
	if (!dcp->tunnel_port || tunnel_generation != dcp->tunnel_generation ||
	    !dcp_tunnel_active(dcp) || !READ_ONCE(dcp->connector->connected))
		return ret;

	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		dptx_forget_idle_link(dcp->tunnel_port);
		WRITE_ONCE(dcp->valid_mode, false);
	}
	schedule_work(&dcp->connector->hotplug_wq);
	return ret;
}

bool dcp_crtc_mode_fixup(struct drm_crtc *crtc,
			 const struct drm_display_mode *mode,
			 struct drm_display_mode *adjusted_mode)
{
	struct apple_crtc *apple_crtc = to_apple_crtc(crtc);
	struct platform_device *pdev = apple_crtc->dcp;
	struct apple_dcp *dcp = platform_get_drvdata(pdev);

	guard(mutex)(&dcp->modes_lock);
	return lookup_mode(dcp, mode) != NULL;
}

void dcp_flush(struct drm_crtc *crtc, struct drm_atomic_commit *commit)
{
	struct platform_device *pdev = to_apple_crtc(crtc)->dcp;
	struct apple_dcp *dcp = platform_get_drvdata(pdev);
	struct drm_crtc_state *crtc_state;
	struct drm_plane *plane;
	struct drm_plane_state *old_state, *new_state;
	struct dcp_rs_flush_snapshot *snap;
	struct dcp_swap *next;
	int plane_idx;

	static_assert(DCP_MAX_PLANES == SWAP_SURFACES);
	/* Power or modeset failure leaves no swap to complete this flip. */
	if (!dcp->iomfb_rs || to_apple_crtc(crtc)->power_failed ||
	    (dcp_tunnel_active(dcp) && !READ_ONCE(dcp->valid_mode))) {
		dcp_drm_crtc_vblank_next(dcp->crtc);
		return;
	}

	if (dcp_rs_iomfb_cmd_busy(dcp->iomfb_rs)) {
		if (!dcp->warned_cmd_busy) {
			dev_err(dcp->dev, "unexpected busy command channel\n");
			dcp->warned_cmd_busy = true;
		}
		dcp_drm_crtc_vblank_next(dcp->crtc);
		return;
	} else if (dcp->warned_cmd_busy) {
		dcp->warned_cmd_busy = false;
	}

	snap = kzalloc(sizeof(*snap), GFP_KERNEL);
	next = kzalloc_obj(*next);
	if (!snap || !next) {
		kfree(snap);
		kfree(next);
		dcp_drm_crtc_vblank_next(dcp->crtc);
		return;
	}

	crtc_state = drm_atomic_get_new_crtc_state(commit, crtc);
	snap->color_mgmt_changed = crtc_state->color_mgmt_changed;
	if (crtc_state->ctm) {
		struct drm_color_ctm *ctm =
			(struct drm_color_ctm *)crtc_state->ctm->data;

		snap->has_ctm = true;
		memcpy(snap->ctm_matrix, ctm->matrix, sizeof(snap->ctm_matrix));
	}
	snap->crtc_enable = crtc_state->enable;
	snap->crtc_active = crtc_state->active;
	snap->planes_changed = crtc_state->planes_changed;
	snap->vrr_requested = dcp_vrr_requested(dcp, crtc_state);

	for_each_oldnew_plane_in_state(commit, plane, old_state, new_state,
				       plane_idx) {
		struct apple_plane_state *apple_state =
			to_apple_plane_state(new_state);
		struct apple_plane *apl_plane = to_apple_plane(plane);
		unsigned int l;

		if (old_state->crtc != crtc && new_state->crtc != crtc)
			continue;

		l = apl_plane->iomfb_surf;
		if (l >= SWAP_SURFACES)
			continue;

		__set_bit(l, &next->mask);
		snap->planes[l].present = true;
		snap->planes[l].surf_idx = l;
		snap->planes[l].modern = apl_plane->modern;
		snap->planes[l].plane_id = plane->base.id;

		if (!new_state->fb || !new_state->visible)
			continue;

		drm_framebuffer_get(new_state->fb);
		next->fb[l] = new_state->fb;
		snap->planes[l].visible = true;
		snap->planes[l].src_x = apple_state->src_rect.x;
		snap->planes[l].src_y = apple_state->src_rect.y;
		snap->planes[l].src_w = apple_state->src_rect.w;
		snap->planes[l].src_h = apple_state->src_rect.h;
		snap->planes[l].dst_x = apple_state->dst_rect.x;
		snap->planes[l].dst_y = apple_state->dst_rect.y;
		snap->planes[l].dst_w = apple_state->dst_rect.w;
		snap->planes[l].dst_h = apple_state->dst_rect.h;
		snap->planes[l].iova = apple_state->iova;
		static_assert(sizeof(apple_state->surf) ==
			      sizeof(snap->planes[l].raw_surface));
		memcpy(snap->planes[l].raw_surface, &apple_state->surf,
		       sizeof(apple_state->surf));
		if (dcp->hdr10_active && new_state->fb && !new_state->fb->format->is_yuv) {
			u8 *surface = snap->planes[l].raw_surface;

			/* Tag the copy only. An SDR flip must not inherit PQ. */
			surface[offsetof(struct dcp_surface, colorspace)] =
				DCP_COLORSPACE_BG_BT2020;
			surface[offsetof(struct dcp_surface, xfer_func)] =
				DCP_XFER_FUNC_HDR;
		}
	}

	dcp_swap_stage(dcp, next);
	dcp_rs_iomfb_flush(dcp->iomfb_rs, snap);
	kfree(snap);
}

/* ---- Unified IOMFB lifecycle & power entry points ---- */

bool dcp_is_initialized(struct platform_device *pdev)
{
	struct apple_dcp *dcp = platform_get_drvdata(pdev);

	return dcp->active;
}

bool iomfb_channels_idle(struct apple_dcp *dcp)
{
	return dcp_rs_iomfb_is_idle(dcp->iomfb_rs);
}

int iomfb_poweron(struct apple_dcp *dcp)
{
	int ret;

	dev_info(dcp->dev, "dcp_poweron() starting\n");
	ret = dcp_rs_iomfb_poweron(dcp->iomfb_rs);
	if (ret < 0)
		dev_warn(dcp->dev, "dcp_poweron failed: %d\n", ret);

	return ret;
}

void iomfb_poweroff(struct apple_dcp *dcp)
{
	dcp_rs_iomfb_poweroff(dcp->iomfb_rs);
}

void iomfb_sleep(struct apple_dcp *dcp)
{
	dcp_rs_iomfb_sleep(dcp->iomfb_rs);
}

int iomfb_retained_display_off(struct apple_dcp *dcp, bool prepare_display)
{
	return dcp_rs_iomfb_retained_display_off(
		dcp->iomfb_rs, prepare_display,
		READ_ONCE(retire_display_off_settle_ms));
}

int iomfb_panel_prepare_idle(struct apple_dcp *dcp)
{
	return dcp_rs_iomfb_panel_prepare_idle(dcp->iomfb_rs);
}

void iomfb_recv_msg(struct apple_dcp *dcp, u64 message)
{
	dcp_rs_iomfb_recv_msg(dcp->iomfb_rs, message);
}

int iomfb_start_rtkit(struct apple_dcp *dcp)
{
	dma_addr_t shmem_iova;

	if (!dcp_fw_is_26_6(dcp))
		apple_rtkit_start_ep(dcp->rtk, IOMFB_ENDPOINT);
	dcp->shmem = dma_alloc_coherent(dcp->dev, DCP_SHMEM_SIZE,
					&shmem_iova, GFP_KERNEL);
	if (!dcp->shmem)
		return -ENOMEM;

	memset(dcp->shmem, 0, DCP_SHMEM_SIZE);
	dma_wmb();

	if (dcp->iomfb_rs) {
		dcp_rs_iomfb_destroy(dcp->iomfb_rs);
		dcp->iomfb_rs = NULL;
	}
	dcp->iomfb_rs = dcp_rs_iomfb_create(dcp, dcp->chip_profile, dcp->shmem);
	if (!dcp->iomfb_rs)
		return -ENOMEM;

	dcp_send_message(dcp, IOMFB_ENDPOINT, dcpep_set_shmem(shmem_iova));
	return 0;
}

void iomfb_shutdown(struct apple_dcp *dcp)
{
	dcp->active = false;
	dcp->valid_mode = false;
	dcp_rs_iomfb_shutdown(dcp->iomfb_rs);
}

void iomfb_destroy(struct apple_dcp *dcp)
{
	if (dcp->iomfb_rs) {
		dcp_rs_iomfb_destroy(dcp->iomfb_rs);
		dcp->iomfb_rs = NULL;
	}
	/* Transport is down. No further submit can drain pending references. */
	dcp_swap_stage(dcp, NULL);
	list_splice_init(&dcp->pending_swaps, &dcp->retired_swaps);
	dcp_swap_finish(dcp, false, false);
	for (int i = 0; i < DCP_MAX_PLANES; i++) {
		if (dcp->scanout[i])
			drm_framebuffer_put(dcp->scanout[i]);
		dcp->scanout[i] = NULL;
	}
}

#if IS_ENABLED(CONFIG_DRM_APPLE_KUNIT_TEST)
#include "tests/dcp-scanout-test.c"
#if IS_BUILTIN(CONFIG_DRM)
#include "tests/dcp-vblank-test.c"
#endif
#endif
