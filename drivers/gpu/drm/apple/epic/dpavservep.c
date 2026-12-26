// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Copyright The Asahi Linux Contributors */

#include "dpavservep.h"

#include <kunit/visibility.h>

#include <drm/drm_edid.h>

#include <linux/completion.h>
#include <linux/device.h>
#include <linux/soc/apple/rtkit.h>
#include <linux/types.h>

#include "../afk.h"
#include "../dcp.h"
#include "../dcp-internal.h"
#include "../trace.h"

/* Compact services cannot accept an EDID request until start was sent. */
static void dcpavserv_started(struct apple_epic_service *service)
{
	struct apple_dcp *dcp = service->ep->dcp;
	struct dcpavserv *av = service->cookie;

	if (!av)
		return;

	guard(spinlock_irqsave)(&av->lock);
	atomic_inc(&av->generation);
	if (av->service && av->service != service) {
		dev_info(dcp->dev, "DCPAVSERV: rebinding interface %u to %u\n",
			 av->service->channel, service->channel);
		av->service->cookie = NULL;
		av->service->enabled = false;
	}
	av->service = service;
	WRITE_ONCE(av->enabled, true);
	complete(&av->enable_completion);

	/*
	 * The connector may still be high. Request a new probe only if
	 * DRM already looked for an EDID on this display.
	 */
	if (av->probed && dcp->connector && READ_ONCE(dcp->connector->connected))
		schedule_work(&dcp->connector->hotplug_wq);
	av->probed = false;
}

static void dcpavserv_init(struct apple_epic_service *service, const char *name,
			  const char *class, s64 unit)
{
	struct apple_dcp *dcp = service->ep->dcp;

	trace_dcpavserv_init(dcp, unit);

	if (unit || !name || strcmp(name, "dcpav-service-epic"))
		return;

	service->cookie = &dcp->dcpavserv;
	if (!service->ep->compact)
		dcpavserv_started(service);
}

static void dcpavserv_teardown(struct apple_epic_service *service)
{
	struct apple_dcp *dcp = service->ep->dcp;
	service->enabled = false;

	/* Firmware republishes this service under a new compact interface ID
	 * after hotplug.  A delayed teardown for the old instance must not
	 * invalidate the replacement. */
	guard(spinlock_irqsave)(&dcp->dcpavserv.lock);
	if (dcp->dcpavserv.service == service) {
		atomic_inc(&dcp->dcpavserv.generation);
		WRITE_ONCE(dcp->dcpavserv.enabled, false);
		dcp->dcpavserv.service = NULL;
		service->cookie = NULL;
		reinit_completion(&dcp->dcpavserv.enable_completion);
	}
}

static void dcpdpserv_init(struct apple_epic_service *service, const char *name,
			  const char *class, s64 unit)
{
	if (service->ep->compact)
		service->defer_start = true;
}

static void dcpdpserv_teardown(struct apple_epic_service *service)
{
	service->enabled = false;
}

struct dcpavserv_status_report {
	u32 unk00[4];
	u8 flag0;
	u8 flag1;
	u8 flag2;
	u8 flag3;
	u32 unk14[3];
	u32 status;
	u32 unk24[3];
} __packed;

struct dpavserv_copy_edid_cmd {
	__le64 max_size;
	u8 _pad1[24];
	__le64 used_size;
	u8 _pad2[8];
} __packed;

#define EDID_LEADING_DATA_SIZE		8
#define EDID_BLOCK_SIZE			128
#define EDID_EXT_BLOCK_COUNT_OFFSET	0x7E
#define EDID_MAX_SIZE			SZ_32K
#define EDID_COMPACT_MAX_SIZE		SZ_2K

struct dpavserv_copy_edid_resp {
	__le64 max_size;
	u8 _pad1[24];
	__le64 used_size;
	u8 _pad2[8];
	u8 data[];
} __packed;

static int parse_report(struct apple_epic_service *service, enum epic_subtype type,
			 const void *data, size_t data_size)
{
#if defined(DEBUG)
	struct apple_dcp *dcp = service->ep->dcp;
	const struct epic_service_call *call;
	const void *payload;
	size_t payload_size;

	dev_dbg(dcp->dev, "dcpavserv[ch:%u]: report type:%02x len:%zu\n",
		service->channel, type, data_size);

	if (type != EPIC_SUBTYPE_STD_SERVICE)
		return 0;

	if (data_size < sizeof(*call))
		return 0;

	call = data;

	if (le32_to_cpu(call->magic) != EPIC_SERVICE_CALL_MAGIC) {
		dev_warn(dcp->dev, "dcpavserv[ch:%u]: report magic 0x%08x != 0x%08x\n",
			service->channel, le32_to_cpu(call->magic), EPIC_SERVICE_CALL_MAGIC);
		return 0;
	}

	payload_size = data_size - sizeof(*call);
	if (payload_size < le32_to_cpu(call->data_len)) {
		dev_warn(dcp->dev, "dcpavserv[ch:%u]: report payload size %zu call len %u\n",
			service->channel, payload_size, le32_to_cpu(call->data_len));
		return 0;
	}
	payload_size = le32_to_cpu(call->data_len);
	payload = data + sizeof(*call);

	if (le16_to_cpu(call->group) == 2 && le16_to_cpu(call->command) == 0) {
		if (payload_size == sizeof(struct dcpavserv_status_report)) {
			const struct dcpavserv_status_report *stat = payload;
			dev_info(dcp->dev, "dcpavserv[ch:%u]: flags: 0x%02x,0x%02x,0x%02x,0x%02x status:%u\n",
				service->channel, stat->flag0, stat->flag1,
				stat->flag2, stat->flag3, stat->status);
		} else {
			dev_dbg(dcp->dev, "dcpavserv[ch:%u]: report payload size %zu\n", service->channel, payload_size);
		}
	} else {
		print_hex_dump(KERN_DEBUG, "dcpavserv report: ", DUMP_PREFIX_NONE,
			       16, 1, payload, payload_size, true);
	}
#endif

	return 0;
}

static int dcpavserv_report(struct apple_epic_service *service,
			    enum epic_subtype type, const void *data,
			    size_t data_size)
{
	return parse_report(service, type, data, data_size);
}

static int dcpdpserv_report(struct apple_epic_service *service,
			    enum epic_subtype type, const void *data,
			    size_t data_size)
{
	return parse_report(service, type, data, data_size);
}

static const struct drm_edid *read_edid(struct apple_epic_service *service)
{
	struct dpavserv_copy_edid_cmd cmd;
	struct dpavserv_copy_edid_resp *resp __free(kfree) = NULL;
	size_t edid_max_size, edid_buf_size;
	int num_blocks;
	u64 data_size;
	int ret;

	/* Compact EPIC endpoints on T8132 have a 0x1e80-byte TX ring.  A
	 * 32-KiB inline request can never fit and fails locally with
	 * -EMSGSIZE.  The complete 4-KiB call advances the ring by 0x1100
	 * bytes, so it can also fail with -ENOMEM on an otherwise empty ring
	 * when the remaining tail is too short and wrapping would collide
	 * with the read pointer.  A 2-KiB EDID limit makes the complete call
	 * 0x900 bytes, less than half the ring, while still accommodating 15
	 * extension blocks.  Retain the older maximum for non-compact
	 * endpoints. */
	edid_max_size = service->ep->compact ? EDID_COMPACT_MAX_SIZE :
						EDID_MAX_SIZE;
	edid_buf_size = EDID_LEADING_DATA_SIZE + edid_max_size;

	memset(&cmd, 0, sizeof(cmd));
	cmd.max_size = cpu_to_le64(edid_buf_size);
	resp = kzalloc(sizeof(*resp) + edid_buf_size, GFP_KERNEL);
	if (!resp)
		return ERR_PTR(-ENOMEM);

	ret = afk_service_call(service, 1, 7, &cmd, sizeof(cmd), edid_buf_size,
			       resp, sizeof(*resp) + edid_buf_size, 0);
	if (ret < 0)
		return ERR_PTR(ret);

	if (le64_to_cpu(resp->max_size) != edid_buf_size)
		return ERR_PTR(-EIO);

	// print_hex_dump(KERN_DEBUG, "dpavserv EDID cmd: ", DUMP_PREFIX_NONE,
	// 	       16, 1, resp, 192, true);

	data_size = le64_to_cpu(resp->used_size);
	if (data_size > edid_buf_size ||
	    data_size < EDID_LEADING_DATA_SIZE + EDID_BLOCK_SIZE)
		return ERR_PTR(-EIO);

	num_blocks = resp->data[EDID_LEADING_DATA_SIZE + EDID_EXT_BLOCK_COUNT_OFFSET];
	if ((1 + num_blocks) * EDID_BLOCK_SIZE != data_size - EDID_LEADING_DATA_SIZE)
		return ERR_PTR(-EIO);

	return drm_edid_alloc(resp->data + EDID_LEADING_DATA_SIZE,
			      data_size - EDID_LEADING_DATA_SIZE);
}

/*
 * Compact interfaces are replaced in place on hotplug. Snapshot the
 * command destination while bound, then let the endpoint worker process
 * replies and teardown without holding the binding lock.
 */
const struct drm_edid *dcpavserv_copy_edid(struct dcpavserv *av, u32 *generation)
{
	struct apple_epic_service *cmd __free(kfree) = NULL;
	struct apple_epic_service *service;
	const struct drm_edid *edid;
	u32 current_gen;

	cmd = kzalloc(sizeof(*cmd), GFP_KERNEL);
	if (!cmd)
		return ERR_PTR(-ENOMEM);

	scoped_guard(spinlock_irqsave, &av->lock) {
		service = av->service;
		if (!av->enabled || !service)
			return ERR_PTR(-ENODEV);

		current_gen = atomic_read(&av->generation);
		if (service->ep->compact) {
			cmd->ep = service->ep;
			cmd->channel = service->channel;
			spin_lock_init(&cmd->lock);
			scoped_guard(spinlock, &service->lock)
				cmd->cmd_tag = service->cmd_tag++;
			service = cmd;
		}
	}

	edid = read_edid(service);
	if (IS_ERR_OR_NULL(edid))
		return edid;

	if (current_gen != atomic_read(&av->generation) || !drm_edid_valid(edid)) {
		drm_edid_free(edid);
		return ERR_PTR(-EIO);
	}

	*generation = current_gen;
	return edid;
}

VISIBLE_IF_KUNIT const struct apple_epic_service_ops dpavservep_ops[] = {
	{
		.name = "dcpav-service-epic",
		.init = dcpavserv_init,
		.started = dcpavserv_started,
		.teardown = dcpavserv_teardown,
		.report = dcpavserv_report,
	},
	{
		.name = "dcpdp-service-epic",
		.init = dcpdpserv_init,
		.teardown = dcpdpserv_teardown,
		.report = dcpdpserv_report,
	},
	{},
};

int dpavservep_init(struct apple_dcp *dcp)
{
	u32 endpoint = dcp->hw.dpavserv_endpoint;
	struct apple_dcp_afkep *ep;
	int ret;

	if (!endpoint || dcp->fw_compat != DCP_FIRMWARE_V_26_6 ||
	    !apple_rtkit_has_endpoint(dcp->rtk, endpoint))
		endpoint = DPAVSERV_ENDPOINT;

	init_completion(&dcp->dcpavserv.enable_completion);

	ep = afk_init(dcp, endpoint, dpavservep_ops);
	if (IS_ERR(ep))
		return PTR_ERR(ep);

	ep->match_epic_name = true;
	ep->compact_teardown = endpoint == DPTX_ENDPOINT;
	dcp->dcpavservep = ep;

	ret = afk_start(ep);
	if (ret)
		return ret;

	/* The relocated service is only published on display attachment. */
	if (endpoint == DPAVSERV_ENDPOINT)
		wait_for_completion_timeout(&dcp->dcpavserv.enable_completion,
					    msecs_to_jiffies(1000));

	return 0;
}
