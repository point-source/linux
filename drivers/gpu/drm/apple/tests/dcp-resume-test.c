// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Restore a panel and a tunneled output with no firmware or physical links. */

#include <kunit/test.h>
#include <kunit/static_stub.h>
#include <linux/hdmi.h>

#include <drm/display/drm_dp.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_atomic_uapi.h>
#include <drm/drm_crtc_helper.h>
#include <drm/drm_drv.h>
#include <drm/drm_edid.h>
#include <drm/drm_kunit_helpers.h>
#include <drm/drm_managed.h>
#include <drm/drm_modeset_helper.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_vblank.h>

#include "../afk.h"
#include "../dcp.h"
#include "../retirement.h"

struct test_output {
	struct apple_crtc crtc;
	struct drm_encoder encoder;
	struct apple_connector connector;
	struct platform_device pdev;
	struct apple_dcp dcp;
	struct dcp_display_mode mode;
	unsigned int probes;
	unsigned int hpd_irqs;
	int hpd_irq_error;
	bool lose_timing;
};

struct test_display {
	struct drm_device drm;
	struct test_output *panel;
	struct test_output *external;
};

static void reset_crtc(struct drm_crtc *crtc)
{
	struct test_output *output = container_of(to_apple_crtc(crtc), struct test_output, crtc);

	drm_atomic_helper_crtc_reset(crtc);
	if (output->lose_timing)
		output->dcp.nr_modes = 0;
}

static const struct drm_crtc_funcs crtc_funcs = {
	.reset = reset_crtc,
	.atomic_destroy_state = drm_atomic_helper_crtc_destroy_state,
	.atomic_duplicate_state = drm_atomic_helper_crtc_duplicate_state,
};

static const struct drm_crtc_helper_funcs crtc_helpers = {
	.mode_fixup = dcp_crtc_mode_fixup,
	.atomic_check = dcp_crtc_atomic_check,
};

static const struct drm_connector_funcs connector_funcs = {
	.reset = drm_atomic_helper_connector_reset,
	.atomic_destroy_state = drm_atomic_helper_connector_destroy_state,
	.atomic_duplicate_state = drm_atomic_helper_connector_duplicate_state,
};

static const struct drm_connector_helper_funcs connector_helpers = {
	.get_modes = dcp_get_modes,
	.mode_valid = dcp_mode_valid,
	.atomic_check = dcp_hdr10_atomic_check,
};

static const struct drm_encoder_helper_funcs encoder_helpers = {};

static struct test_output *add_output(struct kunit *test, struct drm_device *drm, bool panel)
{
	struct test_output *out = drmm_kzalloc(drm, sizeof(*out), GFP_KERNEL);
	struct drm_display_mode *mode;
	struct drm_plane *primary;
	struct apple_dcp *dcp;
	int ret;

	KUNIT_ASSERT_NOT_NULL(test, out);
	dcp = &out->dcp;
	dcp->dev = drm->dev;
	dcp->main_display = panel;
	mutex_init(&dcp->modes_lock);
	mutex_init(&dcp->hpd_mutex);
	spin_lock_init(&dcp->link_lock);
	spin_lock_init(&dcp->dcpavserv.lock);
	platform_set_drvdata(&out->pdev, dcp);
	out->crtc.dcp = &out->pdev;
	out->connector.dcp = &out->pdev;
	out->connector.connected = true;
	dcp_link(&out->pdev, &out->crtc, &out->connector);

	primary = drm_kunit_helper_create_primary_plane(test, drm, NULL, NULL, NULL, 0, NULL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, primary);
	ret = drmm_crtc_init_with_planes(drm, &out->crtc.base, primary, NULL, &crtc_funcs, NULL);
	KUNIT_ASSERT_EQ(test, ret, 0);
	drm_crtc_helper_add(&out->crtc.base, &crtc_helpers);
	ret = drmm_encoder_init(drm, &out->encoder, NULL, DRM_MODE_ENCODER_TMDS, NULL);
	KUNIT_ASSERT_EQ(test, ret, 0);
	out->encoder.possible_crtcs = drm_crtc_mask(&out->crtc.base);
	drm_encoder_helper_add(&out->encoder, &encoder_helpers);
	ret = drmm_connector_init(drm, &out->connector.base, &connector_funcs,
				  panel ? DRM_MODE_CONNECTOR_eDP : DRM_MODE_CONNECTOR_DisplayPort,
				  NULL);
	KUNIT_ASSERT_EQ(test, ret, 0);
	drm_connector_helper_add(&out->connector.base, &connector_helpers);
	ret = drm_connector_attach_encoder(&out->connector.base, &out->encoder);
	KUNIT_ASSERT_EQ(test, ret, 0);

	mode = drm_kunit_display_mode_from_cea_vic(test, drm, 16);
	KUNIT_ASSERT_NOT_NULL(test, mode);
	drm_mode_copy(&out->mode.mode, mode);
	out->mode.mode.status = MODE_OK;
	out->mode.num_colors = 1;
	out->mode.colors[0].depth = 8;
	dcp->nr_modes = 1;
	dcp->modes = &out->mode;
	if (!panel) {
		struct apple_dcp_afkep *ep;

		ep = kunit_kzalloc(test, sizeof(*ep), GFP_KERNEL);
		KUNIT_ASSERT_NOT_NULL(test, ep);
		ep->dcp = dcp;
		dcp->tunnel_cookie = 1;
		dcp->tunnel_service = &ep->services[0];
		dcp->tunnel_service->ep = ep;
		dcp->tunnel_port = &dcp->dptxport[0];
		dcp->tunnel_service->cookie = dcp->tunnel_port;
		dcp->tunnel_port->service = dcp->tunnel_service;
		dcp->tunnel_port->lane_count = 2;
		init_completion(&dcp->tunnel_port->linkcfg_completion);
		dcp->tunnel_hpd = DCP_TUNNEL_HPD_ASSERTED;
		out->mode.tunnel_port = dcp->tunnel_port;
		dcp->tunnel_port->active_link = (struct dptx_link) {
			.rate = DP_LINK_BW_5_4, .lanes = 2,
		};
		dcp->tunnel_limit = dcp->tunnel_port->active_link;
	}

	return out;
}

enum display_request {
	SET_PANEL,
	SET_BOTH,
	BLANK_BOTH,
	UNBLANK_BOTH,
};

static int set_output(struct drm_atomic_commit *state, struct test_output *out,
		      enum display_request request)
{
	struct drm_connector_state *conn;
	struct drm_crtc_state *crtc;
	int ret;

	crtc = drm_atomic_get_crtc_state(state, &out->crtc.base);
	if (IS_ERR(crtc))
		return PTR_ERR(crtc);

	if (request == BLANK_BOTH || request == UNBLANK_BOTH) {
		crtc->active = request == UNBLANK_BOTH;
		return 0;
	}

	conn = drm_atomic_get_connector_state(state, &out->connector.base);
	if (IS_ERR(conn))
		return PTR_ERR(conn);

	ret = drm_atomic_set_crtc_for_connector(conn, &out->crtc.base);
	if (ret)
		return ret;

	crtc->active = true;
	return drm_atomic_set_mode_for_crtc(crtc, &out->mode.mode);
}

static int commit_outputs(struct test_display *display, enum display_request request)
{
	struct drm_device *drm = &display->drm;
	struct drm_modeset_acquire_ctx ctx;
	struct drm_atomic_commit *state;
	int ret;

	state = drm_atomic_commit_alloc(drm);
	if (!state)
		return -ENOMEM;
	state->acquire_ctx = &ctx;

	DRM_MODESET_LOCK_ALL_BEGIN(drm, ctx, 0, ret);
	ret = set_output(state, display->panel, request);
	if (!ret && request != SET_PANEL)
		ret = set_output(state, display->external, request);
	if (!ret)
		ret = drm_atomic_commit(state);
	if (ret == -EDEADLK)
		drm_atomic_commit_clear(state);
	DRM_MODESET_LOCK_ALL_END(drm, ctx, ret);
	drm_atomic_commit_put(state);

	return ret;
}

/* This suite supplies a prepared source; watch/provider lifetime is separate. */
static int resume_clock_prepare(struct apple_epic_service *service, u64 claim)
{
	return 0;
}

static int resume_clock_valid(struct apple_epic_service *service, u64 claim, u32 rate)
{
	return 0;
}

static bool resume_clock_current(struct apple_epic_service *service, u64 claim)
{
	struct apple_dcp *dcp = service->ep->dcp;

	lockdep_assert_held(&dcp->link_lock);
	return claim && claim == dcp->tunnel_cookie &&
	       dcp->tunnel_service == service && dcp->tunnel_port == service->cookie;
}

static int setup_display(struct kunit *test)
{
	struct device *dev = drm_kunit_helper_alloc_device(test);
	struct test_display *display;
	struct drm_device *drm;

	kunit_activate_static_stub(test, dptxep_tunnel_clock_prepare, resume_clock_prepare);
	kunit_activate_static_stub(test, dptxep_tunnel_clock_valid, resume_clock_valid);
	kunit_activate_static_stub(test, dptxep_tunnel_clock_current, resume_clock_current);

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dev);
	display = drm_kunit_helper_alloc_drm_device(test, dev, struct test_display, drm,
						   DRIVER_MODESET | DRIVER_ATOMIC);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, display);
	test->priv = display;
	drm = &display->drm;
	drm->mode_config.funcs = &apple_mode_config_funcs;
	display->panel = add_output(test, drm, true);
	display->external = add_output(test, drm, false);
	drm_mode_config_reset(drm);
	KUNIT_ASSERT_EQ(test, commit_outputs(display, SET_BOTH), 0);
	return drm_mode_config_helper_suspend(drm);
}

static void check_restore(struct kunit *test, bool external)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;

	KUNIT_ASSERT_EQ(test, drm_mode_config_helper_resume(&display->drm), 0);
	KUNIT_EXPECT_TRUE(test, display->panel->crtc.base.state->active);
	KUNIT_EXPECT_EQ(test, out->crtc.base.state->active, external);
	KUNIT_EXPECT_EQ(test, !!out->crtc.base.state->encoder_mask, external);
	KUNIT_EXPECT_EQ(test, !!out->connector.base.state->best_encoder, external);
	KUNIT_EXPECT_EQ(test, !!out->connector.base.state->crtc, external);
}

static void dcp_resume_retained(struct kunit *test)
{
	check_restore(test, true);
}

static void dcp_resume_reduced_link(struct kunit *test)
{
	struct test_display *display = test->priv;

	display->external->dcp.tunnel_port->active_link.lanes = 1;
	display->external->dcp.tunnel_port->active_link.rate = DP_LINK_BW_1_62;
	check_restore(test, false);
}

static void dcp_resume_timing_lost(struct kunit *test)
{
	struct test_display *display = test->priv;

	display->external->lose_timing = true;
	check_restore(test, false);
}

/* Exercise the same group-zero service callbacks as the transmitter. */
static void link_command(struct kunit *test, u32 command, u32 value)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = &display->external->dcp;
	__le64 data[4] = { [2] = cpu_to_le64(value) };
	__le64 reply[4] = {};

	KUNIT_ASSERT_EQ(test, dptxport_call(dcp->tunnel_service, 0, command,
					    data, sizeof(data), reply, sizeof(reply)), 0);
	KUNIT_ASSERT_EQ(test, le64_to_cpu(reply[0]), 0);
}

static void idle_output(struct kunit *test)
{
	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, 0);
	link_command(test, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0);
}

static void dcp_resume_idle(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct dptx_port *port = display->external->dcp.tunnel_port;

	idle_output(test);
	check_restore(test, true);
	KUNIT_EXPECT_EQ(test, port->active_link.rate, 0);
	KUNIT_EXPECT_EQ(test, port->active_link.lanes, 0);
}

static void free_replacement(void *data)
{
	struct apple_dcp *dcp = data;

	kfree(dcp->modes);
	dcp->modes = NULL;
	dcp->nr_modes = 0;
}

/* The normal fixture embeds its mode. Replacement owns both arrays. */
static void allow_replacement(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = &display->external->dcp;

	dcp->modes = kmemdup(dcp->modes, sizeof(*dcp->modes), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, dcp->modes);
	KUNIT_ASSERT_EQ(test, kunit_add_action_or_reset(test, free_replacement, dcp), 0);
}

static void dcp_resume_retired_table(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = &display->external->dcp;

	allow_replacement(test);
	/* A late, empty reply from the previous route must leave the mode intact. */
	dcp->tunnel_generation++;
	dcp_replace_modes(dcp, NULL, 0);
	KUNIT_ASSERT_EQ(test, dcp->nr_modes, 1);
	check_restore(test, true);
}

static void check_timing_replacement(struct kunit *test, unsigned int restricted_vic,
				     bool stale_edid)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	struct drm_display_mode *mode;
	struct dcp_display_mode *next;
	bool allowed = stale_edid || restricted_vic != 97;

	/* Save a working RGB mode at 4K60 with enough capacity for restore. */
	check_restore(test, true);
	mode = drm_kunit_display_mode_from_cea_vic(test, &display->drm, 97);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, mode);
	drm_mode_copy(&out->mode.mode, mode);
	dcp->tunnel_limit.lanes = 4;
	link_command(test, DPTX_APCALL_GET_MAX_LANE_COUNT, 0);
	KUNIT_ASSERT_EQ(test, dcp->tunnel_port->lane_count, 4);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 4);
	KUNIT_ASSERT_EQ(test, commit_outputs(display, SET_BOTH), 0);
	KUNIT_ASSERT_EQ(test, drm_mode_config_helper_suspend(&display->drm), 0);
	idle_output(test);

	/* Model the 4:2:0-only list cached at probe, then a new timing table. */
	dcp->dcpavserv.enabled = true;
	set_bit(restricted_vic, out->connector.y420_only);
	if (stale_edid)
		atomic_inc(&dcp->dcpavserv.generation);

	allow_replacement(test);
	next = kmemdup(&out->mode, sizeof(*next), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, next);
	dcp_replace_modes(dcp, next, 1);
	KUNIT_ASSERT_EQ(test, dcp->nr_modes, 1);
	KUNIT_EXPECT_EQ(test, dcp_mode_valid(&out->connector.base, mode),
			allowed ? MODE_OK : MODE_BAD);
	check_restore(test, allowed);
}

static void dcp_resume_420_only(struct kunit *test)
{
	check_timing_replacement(test, 97, false);
}

static void dcp_resume_other_vic(struct kunit *test)
{
	check_timing_replacement(test, 96, false);
}

static void dcp_resume_earlier_edid(struct kunit *test)
{
	check_timing_replacement(test, 97, true);
}

static void count_probes(struct work_struct *work)
{
	struct apple_connector *conn = container_of(work, struct apple_connector, hotplug_wq);
	struct test_output *out = container_of(conn, struct test_output, connector);

	out->probes++;
}

static void dcp_resume_power_error(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	int ret;

	check_restore(test, true);
	INIT_WORK(&out->connector.hotplug_wq, count_probes);
	dcp->valid_mode = true;
	dcp->hdr10_active = true;

	/* This fixture has no IOMFB engine. Power-on must fail. */
	ret = dcp_poweron(&out->pdev);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);
	KUNIT_EXPECT_FALSE(test, dcp->valid_mode);
	KUNIT_EXPECT_FALSE(test, dcp->hdr10_active);
	KUNIT_EXPECT_TRUE(test, out->connector.connected);
	KUNIT_EXPECT_EQ(test, out->probes, 1);
	/* Only the worker may change link status after the commit. */
	KUNIT_EXPECT_EQ(test, out->connector.base.state->link_status, DRM_LINK_STATUS_GOOD);
}

static unsigned int probe_mode_count(struct test_output *out)
{
	struct drm_connector *conn = &out->connector.base;

	guard(mutex)(&conn->dev->mode_config.mutex);
	drm_helper_probe_single_connector_modes(conn, 8192, 8192);
	return list_count_nodes(&conn->modes);
}

/* Probe a connected sink after the panel alone has been restored. */
static struct test_output *probe_before_link(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;

	check_restore(test, false);
	INIT_WORK(&out->connector.hotplug_wq, count_probes);
	out->connector.base.status = connector_status_connected;
	KUNIT_ASSERT_EQ(test, probe_mode_count(out), 0);
	return out;
}

static void dcp_probe_late_lanes(struct kunit *test)
{
	struct test_output *out;

	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0);
	out = probe_before_link(test);

	/* RBR on two lanes is still too small for the 1080p60 mode. */
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_1_62);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 2);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->probes, 0);

	/* A new rate paired with the previous lane count is provisional. */
	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_2_7);
	KUNIT_EXPECT_EQ(test, probe_mode_count(out), 0);
	link_command(test, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->probes, 1);
	KUNIT_EXPECT_EQ(test, probe_mode_count(out), 1);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_5_4);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->probes, 1);
}

static void dcp_probe_while_idle(struct kunit *test)
{
	struct test_output *out;

	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, 0);
	out = probe_before_link(test);
	link_command(test, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->probes, 1);
	KUNIT_EXPECT_EQ(test, probe_mode_count(out), 1);
}

static void dcp_resume_deferred(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;

	/* Lose bandwidth without unplugging. Only the panel can resume. */
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_1_62);
	dcp->tunnel_hpd = DCP_TUNNEL_HPD_RESUMING;
	check_restore(test, false);
	out->crtc.resume_claim = 1;
	INIT_WORK(&out->connector.hotplug_wq, count_probes);
	out->connector.base.status = connector_status_connected;
	dcp->valid_mode = true;
	dcp->hdr10_active = true;
	apple_resume_tunnel(&out->crtc, 1);
	KUNIT_EXPECT_FALSE(test, dcp->valid_mode);
	KUNIT_EXPECT_FALSE(test, dcp->hdr10_active);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->probes, 1);
	KUNIT_EXPECT_EQ(test, probe_mode_count(out), 0);

	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_5_4);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->probes, 2);
	KUNIT_EXPECT_EQ(test, probe_mode_count(out), 1);

	/* Neither a probe nor a repeated high completes the first modeset. */
	dcp_host_on_hotplug(dcp, 1);
	dcp_host_set_mode_flags(dcp, 1, -1, -1, false, -1);
	dcp_host_on_hotplug(dcp, 0);
	dcp_host_set_mode_flags(dcp, 0, 1, 0, true, -1);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_FALSE(test, dcp->valid_mode);
	KUNIT_EXPECT_TRUE(test, out->connector.connected);
	KUNIT_EXPECT_EQ(test, out->probes, 2);
}

static void dcp_resume_replaced(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;

	out->dcp.nr_modes = 0;
	check_restore(test, false);
	out->crtc.resume_claim = 1;
	INIT_WORK(&out->connector.hotplug_wq, count_probes);
	apple_resume_tunnel(&out->crtc, 0);
	apple_resume_tunnel(&out->crtc, 2);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->probes, 0);
	KUNIT_EXPECT_EQ(test, out->dcp.tunnel_hpd, DCP_TUNNEL_HPD_ASSERTED);
}

static void dcp_probe_during_resume(struct kunit *test)
{
	struct test_output *out;

	link_command(test, DPTX_APCALL_SET_LINK_RATE, 0);
	out = probe_before_link(test);
	out->dcp.tunnel_hpd = DCP_TUNNEL_HPD_RESUMING;
	dcp_host_set_mode_flags(&out->dcp, 1, -1, -1, false, -1);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_5_4);
	dcp_host_on_hotplug(&out->dcp, 1);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->probes, 0);

	dcp_host_set_mode_flags(&out->dcp, 0, 1, 0, false, -1);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->probes, 1);
	KUNIT_EXPECT_EQ(test, probe_mode_count(out), 1);
}

static void check_late_modes(struct kunit *test, bool lost)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	struct dcp_display_mode *modes;

	check_restore(test, true);
	allow_replacement(test);
	INIT_WORK(&out->connector.hotplug_wq, count_probes);
	dcp_replace_modes(dcp, NULL, 0);
	scoped_guard(mutex, &display->drm.mode_config.mutex)
		KUNIT_EXPECT_EQ(test, dcp_get_modes(&out->connector.base), 0);

	if (lost)
		dcpavserv_disconnect(&dcp->dcpavserv);

	/* An obsolete transfer and an empty table cannot satisfy this probe. */
	dcp->chunks.tunnel_generation++;
	dcp_replace_modes(dcp, NULL, 0);
	dcp->chunks.tunnel_generation--;
	dcp_replace_modes(dcp, NULL, 0);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_ASSERT_EQ(test, out->probes, 0);

	/* Only the first usable table should request another probe. */
	for (int i = 0; i < 2; i++) {
		modes = kmemdup(&out->mode, sizeof(*modes), GFP_KERNEL);
		KUNIT_ASSERT_NOT_NULL(test, modes);
		dcp_replace_modes(dcp, modes, 1);
		flush_work(&out->connector.hotplug_wq);
		KUNIT_EXPECT_EQ(test, out->probes, lost ? 0 : 1);
	}
}

static void dcp_late_modes(struct kunit *test)
{
	check_late_modes(test, false);
}

static void dcp_late_modes_after_loss(struct kunit *test)
{
	check_late_modes(test, true);
}

static void check_unbind_hotplug(struct kunit *test, bool restart_failed)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct work_struct *probe = &out->connector.hotplug_wq;
	struct apple_dcp *dcp = &out->dcp;
	int ret;

	INIT_WORK(probe, count_probes);
	dptxep_init_tunnel(dcp);
	schedule_work(probe);
	flush_work(probe);
	KUNIT_ASSERT_EQ(test, out->probes, 1);

	/* An incomplete idle transition returns before any hardware work. */
	dcp->diag_idle_done = restart_failed;
	dcp->diag_idle_complete = false;
	ret = dcp_prepare_unbind(&out->pdev);
	KUNIT_EXPECT_EQ(test, ret, restart_failed ? -EIO : 0);

	/* A late message may still request work during final blanking. */
	KUNIT_EXPECT_FALSE(test, schedule_work(probe));
	flush_work(probe);
	KUNIT_EXPECT_EQ(test, out->probes, 1);
}

static void dcp_unbind_hotplug(struct kunit *test)
{
	check_unbind_hotplug(test, false);
}

static void dcp_unbind_hotplug_failed_restart(struct kunit *test)
{
	check_unbind_hotplug(test, true);
}

enum av_order {
	AV_EARLY,
	AV_LATE,
	AV_LOST,
	AV_REBOUND,
};

/* Use only the service callbacks. There is no endpoint to send commands to. */
static void check_av_start(struct kunit *test, enum av_order order)
{
	const struct apple_epic_service_ops *ops = dpavservep_ops;
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	struct dcpavserv *av = &dcp->dcpavserv;
	struct apple_epic_service *service;
	struct apple_dcp_afkep *ep;

	check_restore(test, true);
	INIT_WORK(&out->connector.hotplug_wq, count_probes);
	init_completion(&av->enable_completion);
	ep = kunit_kzalloc(test, sizeof(*ep), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, ep);
	ep->dcp = dcp;
	ep->compact = true;
	service = &ep->services[0];
	service->ep = ep;
	service->enabled = true;
	service->ops = ops;

	ops->init(service, "dcpav-service-epic", NULL, 0);
	KUNIT_ASSERT_FALSE(test, av->enabled);
	KUNIT_ASSERT_FALSE(test, completion_done(&av->enable_completion));

	if (order != AV_EARLY) {
		guard(mutex)(&display->drm.mode_config.mutex);

		KUNIT_EXPECT_EQ(test, dcp_get_modes(&out->connector.base), 1);
		KUNIT_EXPECT_PTR_EQ(test, out->connector.base.edid_blob_ptr, NULL);
	}

	if (order == AV_LOST)
		dcpavserv_disconnect(av);

	KUNIT_ASSERT_NOT_NULL(test, ops->started);
	service->started = true;
	ops->started(service);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_TRUE(test, av->enabled);
	KUNIT_EXPECT_TRUE(test, completion_done(&av->enable_completion));
	KUNIT_EXPECT_EQ(test, out->probes, order == AV_LATE || order == AV_REBOUND);

	if (order == AV_REBOUND) {
		/* Reuse the slot before DRM handles the first notification. */
		ops->teardown(service);
		service->channel++;
		service->enabled = true;
		service->started = false;
		ops->init(service, "dcpav-service-epic", NULL, 0);
		service->started = true;
		ops->started(service);
		flush_work(&out->connector.hotplug_wq);
		KUNIT_EXPECT_EQ(test, out->probes, 1);
	}
	ops->teardown(service);
}

static void dcp_av_before_probe(struct kunit *test)
{
	check_av_start(test, AV_EARLY);
}

static void dcp_av_after_probe(struct kunit *test)
{
	check_av_start(test, AV_LATE);
}

static void dcp_av_after_disconnect(struct kunit *test)
{
	check_av_start(test, AV_LOST);
}

static void dcp_av_before_reprobe(struct kunit *test)
{
	check_av_start(test, AV_REBOUND);
}

static void clear_edid(void *data)
{
	struct drm_connector *conn = data;

	drm_property_replace_blob(&conn->edid_blob_ptr, NULL);
}

/* Exercise the saved HDR request without a DCP or an EDID transaction. */
static void check_hdr_restore(struct kunit *test, bool external)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct drm_connector *conn = &out->connector.base;
	struct drm_device *drm = &display->drm;
	struct drm_connector_state *saved;
	u32 colorspaces = BIT(DRM_MODE_COLORIMETRY_BT2020_RGB);
	struct drm_property_blob *blob;
	struct hdr_output_metadata pq = {
		.hdmi_metadata_type1.eotf = HDMI_EOTF_SMPTE_ST2084,
	};

	KUNIT_ASSERT_EQ(test, drm_mode_create_dp_colorspace_property(conn, colorspaces), 0);
	KUNIT_ASSERT_EQ(test, drm_connector_attach_colorspace_property(conn), 0);
	drm_connector_attach_hdr_output_metadata_property(conn);

	out->mode.hdr10_rgb = (struct dcp_color_mode) {
		.format = DCP_COLOR_FORMAT_RGB,
		.colorimetry = DCP_COLORIMETRY_BT2020_RGB,
		.eotf = DCP_EOTF_ST_2084,
		.depth = 10,
	};
	out->dcp.sink_hdr10 = true;
	out->dcp.dcpavserv.enabled = true;
	out->connector.edid_hdr10 = true;
	saved = drm_atomic_get_new_connector_state(drm->mode_config.suspend_state, conn);
	KUNIT_ASSERT_NOT_NULL(test, saved);
	KUNIT_ASSERT_NULL(test, saved->hdr_output_metadata);
	blob = drm_property_create_blob(drm, sizeof(pq), &pq);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, blob);
	saved->hdr_output_metadata = blob;
	saved->colorspace = DRM_MODE_COLORIMETRY_BT2020_RGB;

	/* Only the presence and generation of the cached EDID are checked. */
	blob = drm_property_create_blob(drm, EDID_LENGTH, NULL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, blob);
	conn->edid_blob_ptr = blob;
	KUNIT_ASSERT_EQ(test, kunit_add_action_or_reset(test, clear_edid, conn), 0);

	check_restore(test, external);
	KUNIT_EXPECT_EQ(test, !!conn->state->hdr_output_metadata, external);
	KUNIT_EXPECT_EQ(test, conn->state->colorspace, external ?
			DRM_MODE_COLORIMETRY_BT2020_RGB : DRM_MODE_COLORIMETRY_DEFAULT);
}

/* Replacing a table can change the programmed stream without changing its budget. */
static void dcp_confirm_sdr(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	const struct dcp_color_mode *color = &out->mode.colors[0];
	struct dcp_display_mode *mode;

	allow_replacement(test);
	mode = kmemdup(dcp->modes, sizeof(*mode), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, mode);
	dcp->valid_mode = true;
	mode->num_colors = 2;
	mode->colors[1] = *color;
	mode->colors[0].id++;
	mode->colors[0].depth = 10;
	dcp_replace_modes(dcp, mode, 1);
	KUNIT_EXPECT_TRUE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));

	mode->colors[1].depth = 10;
	KUNIT_EXPECT_FALSE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));
	mode->colors[1] = *color;
	mode->timing_mode_id++;
	KUNIT_EXPECT_FALSE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));
	dcp_replace_modes(dcp, NULL, 0);
	KUNIT_EXPECT_FALSE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));
}

static void dcp_confirm_hdr(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	const struct dcp_color_mode *color = &out->mode.hdr10_rgb;

	check_hdr_restore(test, true);
	allow_replacement(test);
	dcp->valid_mode = true;
	dcp->modes->hdr10_rgb.score++;
	KUNIT_EXPECT_TRUE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_2_7);
	KUNIT_EXPECT_FALSE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_5_4);
	KUNIT_EXPECT_TRUE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));

	dcp->modes->hdr10_rgb.id++;
	KUNIT_EXPECT_FALSE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));
	dcp->modes->hdr10_rgb = *color;
	dcp->sink_hdr10 = false;
	KUNIT_EXPECT_FALSE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));
	dcp->sink_hdr10 = true;
	atomic_inc(&dcp->dcpavserv.generation);
	KUNIT_EXPECT_FALSE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));
}

static struct test_output *start_stream(struct kunit *test, bool hdr)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	const struct dcp_color_mode *color;

	if (hdr)
		check_hdr_restore(test, true);
	else
		check_restore(test, true);

	INIT_WORK(&out->connector.hotplug_wq, count_probes);
	dcp->crtc_active = true;
	dcp->valid_mode = true;
	color = hdr ? &out->mode.hdr10_rgb : &out->mode.colors[0];
	KUNIT_ASSERT_TRUE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, color));
	return out;
}

static void dcp_swap_after_stop(struct kunit *test)
{
	struct test_output *out = start_stream(test, true);
	struct apple_dcp *dcp = &out->dcp;

	KUNIT_ASSERT_TRUE(test, dcp_host_can_start_swap(dcp));
	/* The connector can remain attached throughout a link change. */
	idle_output(test);
	KUNIT_EXPECT_TRUE(test, out->connector.connected);
	KUNIT_EXPECT_FALSE(test, dcp_host_can_start_swap(dcp));

	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_5_4);
	link_command(test, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0);
	KUNIT_EXPECT_FALSE(test, dcp_host_can_start_swap(dcp));
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 2);
	KUNIT_EXPECT_TRUE(test, dcp_host_can_start_swap(dcp));

	link_command(test, DPTX_APCALL_DEACTIVATE, 0);
	KUNIT_EXPECT_FALSE(test, dcp_host_can_start_swap(dcp));
}

static void dcp_swap_during_withdrawal(struct kunit *test)
{
	struct test_output *out = start_stream(test, false);
	struct apple_dcp *dcp = &out->dcp;

	KUNIT_ASSERT_TRUE(test, dcp_host_can_start_swap(dcp));
	/* The HPD withdrawal reply and connector callback are still pending. */
	dcp->tunnel_hpd = DCP_TUNNEL_HPD_OFF;
	dcp->tunnel_stream = (struct dptx_stream){};
	KUNIT_EXPECT_TRUE(test, out->connector.connected);
	KUNIT_EXPECT_TRUE(test, dcp->valid_mode);
	KUNIT_EXPECT_FALSE(test, dcp_host_can_start_swap(dcp));
}

static void dcp_retrain_late_lanes(struct kunit *test)
{
	struct test_output *out = start_stream(test, true);
	struct drm_pending_vblank_event *flip;

	flip = kzalloc_obj(*flip);
	KUNIT_ASSERT_NOT_NULL(test, flip);
	flip->event.base.type = DRM_EVENT_FLIP_COMPLETE;
	out->crtc.base.state->event = flip;
	apple_crtc_atomic_begin(&out->crtc.base, NULL);

	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_2_7);
	link_command(test, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0);
	KUNIT_EXPECT_TRUE(test, out->dcp.valid_mode);
	KUNIT_EXPECT_NOT_NULL(test, out->crtc.event);

	/* Two HBR lanes no longer carry RGB10. Report the loss once. */
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 2);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_FALSE(test, out->dcp.valid_mode);
	KUNIT_EXPECT_TRUE(test, out->connector.connected);
	KUNIT_EXPECT_NULL(test, out->crtc.event);
	dcp_drm_crtc_vblank(&out->crtc);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 2);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->probes, 1);
}

static void dcp_retrain_fallback(struct kunit *test)
{
	struct test_output *out = start_stream(test, true);
	struct apple_dcp *dcp = &out->dcp;
	__le64 data[4] = { [2] = cpu_to_le64(DP_LINK_BW_8_1) };
	__le64 reply[4] = {};

	dcp->tunnel_limit.lanes = 4;
	dcp->tunnel_port->lane_count = 4;
	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	/* Reject HBR3 above the input limit, then train four lanes at HBR. */
	KUNIT_ASSERT_EQ(test, dptxport_call(dcp->tunnel_service, 0, DPTX_APCALL_SET_LINK_RATE,
					    data, sizeof(data), reply, sizeof(reply)), 0);
	KUNIT_EXPECT_EQ(test, le64_to_cpu(reply[0]), 1);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_2_7);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 2);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 4);
	link_command(test, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_TRUE(test, dcp->valid_mode);
	KUNIT_EXPECT_EQ(test, out->probes, 0);
}

static void dcp_retrain_lane_loss(struct kunit *test)
{
	struct test_output *out = start_stream(test, true);

	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 1);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_FALSE(test, out->dcp.valid_mode);
	KUNIT_EXPECT_EQ(test, out->probes, 1);
}

static void dcp_retrain_sdr(struct kunit *test)
{
	struct test_output *out = start_stream(test, false);

	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_2_7);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_TRUE(test, out->dcp.valid_mode);
	KUNIT_EXPECT_EQ(test, out->probes, 0);
}

static void dcp_resume_hdr_idle(struct kunit *test)
{
	idle_output(test);
	check_hdr_restore(test, true);
}

static void dcp_resume_hdr_reduced(struct kunit *test)
{
	/* Two HBR lanes can carry 1080p60 RGB8 but cannot carry RGB10. */
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_2_7);
	idle_output(test);
	check_hdr_restore(test, false);
}

static void dcp_resume_hdr_stale(struct kunit *test)
{
	struct test_display *display = test->priv;

	idle_output(test);
	/* The display service changed while the old EDID was still cached. */
	atomic_inc(&display->external->dcp.dcpavserv.generation);
	check_hdr_restore(test, false);
}

static void dcp_enable_idle_pair(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct drm_device *drm = &display->drm;
	struct drm_atomic_commit *pair = drm->mode_config.suspend_state;

	/* Restore both outputs without the driver's system sleep fixups. */
	drm->mode_config.suspend_state = NULL;
	idle_output(test);
	KUNIT_EXPECT_EQ(test, drm_atomic_helper_resume(drm, pair), 0);
	KUNIT_EXPECT_TRUE(test, display->panel->crtc.base.state->active);
	KUNIT_EXPECT_TRUE(test, display->external->crtc.base.state->active);
}

static void suspend_blanked(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct drm_device *drm = &display->drm;

	check_restore(test, true);

	/* The compositor detached both CRTCs before system suspend. */
	drm_atomic_helper_shutdown(drm);
	KUNIT_ASSERT_FALSE(test, display->panel->crtc.base.state->enable);
	KUNIT_ASSERT_FALSE(test, display->external->crtc.base.state->enable);
	KUNIT_ASSERT_EQ(test, drm_mode_config_helper_suspend(drm), 0);
	idle_output(test);
	KUNIT_ASSERT_EQ(test, drm_mode_config_helper_resume(drm), 0);
	KUNIT_ASSERT_FALSE(test, display->panel->crtc.base.state->active);
	KUNIT_ASSERT_FALSE(test, display->external->crtc.base.state->active);
}

static void dcp_enable_after_blank(struct kunit *test)
{
	struct test_display *display = test->priv;

	suspend_blanked(test);
	KUNIT_ASSERT_EQ(test, commit_outputs(display, SET_BOTH), 0);
	KUNIT_EXPECT_TRUE(test, display->panel->crtc.base.state->active);
	KUNIT_EXPECT_TRUE(test, display->external->crtc.base.state->active);
}

static void dcp_reject_after_blank(struct kunit *test)
{
	struct test_display *display = test->priv;

	suspend_blanked(test);
	display->external->dcp.tunnel_limit = (struct dptx_link) {
		.rate = DP_LINK_BW_1_62, .lanes = 1,
	};

	/* A failed desktop request must leave both outputs untouched. */
	KUNIT_EXPECT_EQ(test, commit_outputs(display, SET_BOTH), -EINVAL);
	KUNIT_EXPECT_FALSE(test, display->panel->crtc.base.state->active);
	KUNIT_EXPECT_FALSE(test, display->external->crtc.base.state->active);

	KUNIT_ASSERT_EQ(test, commit_outputs(display, SET_PANEL), 0);
	KUNIT_EXPECT_TRUE(test, display->panel->crtc.base.state->active);
	KUNIT_EXPECT_FALSE(test, display->external->crtc.base.state->active);
}

static void dcp_resume_incomplete_change(struct kunit *test)
{
	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, 0);
	check_restore(test, false);
}

static void dcp_resume_missing_rate(struct kunit *test)
{
	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, 0);
	link_command(test, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0);
	check_restore(test, false);
}

static void dcp_resume_unannounced_loss(struct kunit *test)
{
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, 0);
	check_restore(test, false);
}

static void dcp_resume_changed_link(struct kunit *test)
{
	idle_output(test);
	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_1_62);
	link_command(test, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 1);
	check_restore(test, false);
}

static void dcp_resume_deactivated(struct kunit *test)
{
	idle_output(test);
	link_command(test, DPTX_APCALL_DEACTIVATE, 0);
	check_restore(test, false);
}

static void dcp_resume_active_loss(struct kunit *test)
{
	struct test_display *display = test->priv;

	display->external->dcp.crtc_active = true;
	display->external->dcp.valid_mode = true;
	idle_output(test);
	check_restore(test, false);
}

/* Apply a reconnect only once, after a successful restore. */
static void dcp_resume_hotplug_order(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	static const struct {
		const char *edges;
		bool success;
		bool connected;
	} cases[] = {
		{ "1", true, true },
		{ "11", true, true },
		{ "10", true, false },
		{ "01", true, true },
		{ "101", true, true },
		{ "1", false, false },
		{ "01", false, false },
	};
	unsigned int i;

	INIT_WORK(&out->connector.hotplug_wq, count_probes);
	for (i = 0; i < ARRAY_SIZE(cases); i++) {
		const char *edges = cases[i].edges;
		const char *edge;

		out->connector.connected = false;
		out->probes = 0;
		dcp->tunnel_hpd = DCP_TUNNEL_HPD_RESUMING;
		dcp_host_set_mode_flags(dcp, 1, -1, -1, false, -1);
		for (edge = edges; *edge; edge++)
			dcp_host_on_hotplug(dcp, *edge == '1');
		flush_work(&out->connector.hotplug_wq);
		KUNIT_EXPECT_FALSE(test, out->connector.connected);
		KUNIT_EXPECT_EQ(test, out->probes, 0);

		dcp_host_set_mode_flags(dcp, 0, cases[i].success, -1, false, -1);
		flush_work(&out->connector.hotplug_wq);
		KUNIT_EXPECT_EQ_MSG(test, dcp->valid_mode, cases[i].connected,
				    "resume hotplug sequence %s", edges);
		KUNIT_EXPECT_EQ_MSG(test, out->connector.connected, cases[i].connected,
				    "resume hotplug sequence %s", edges);
		KUNIT_EXPECT_EQ_MSG(test, out->probes, (unsigned int)cases[i].connected,
				    "resume hotplug sequence %s", edges);
		KUNIT_EXPECT_EQ(test, dcp->tunnel_hpd, DCP_TUNNEL_HPD_ASSERTED);
	}
}

static void check_terminal_low(struct kunit *test, bool early_high)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;

	check_restore(test, true);
	INIT_WORK(&out->connector.hotplug_wq, count_probes);
	dcp->tunnel_hpd = DCP_TUNNEL_HPD_RESUMING;
	if (early_high)
		dcp_host_on_hotplug(dcp, 1);
	dcp_host_set_mode_flags(dcp, 1, -1, -1, false, -1);
	dcp_host_on_hotplug(dcp, 0);
	dcp_host_set_mode_flags(dcp, 0, 1, 0, true, -1);
	flush_work(&out->connector.hotplug_wq);

	/* The link needs a retry. The tunnel still owns the connector. */
	KUNIT_EXPECT_FALSE(test, dcp->valid_mode);
	KUNIT_EXPECT_TRUE(test, out->connector.connected);
	KUNIT_EXPECT_EQ(test, dcp->tunnel_hpd, DCP_TUNNEL_HPD_ASSERTED);
	KUNIT_EXPECT_EQ(test, out->probes, 0);

	/* The next ordinary modeset can still complete. */
	dcp_host_set_mode_flags(dcp, 1, -1, -1, false, -1);
	dcp_host_set_mode_flags(dcp, 0, 1, 0, true, -1);
	KUNIT_EXPECT_TRUE(test, dcp->valid_mode);
}

static void dcp_resume_terminal_low(struct kunit *test)
{
	check_terminal_low(test, false);
}

static void dcp_resume_early_high(struct kunit *test)
{
	check_terminal_low(test, true);
}

static void dcp_tunnel_retry(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;

	check_restore(test, true);
	INIT_WORK(&out->connector.hotplug_wq, count_probes);

	/* A retry after resume has an asserted tunnel and an assigned CRTC. */
	dcp_host_set_mode_flags(dcp, 1, -1, -1, false, -1);
	dcp_host_on_hotplug(dcp, 1);
	dcp_host_on_hotplug(dcp, 0);
	dcp_host_set_mode_flags(dcp, 0, 1, 0, true, -1);
	KUNIT_EXPECT_FALSE(test, dcp->valid_mode);
	KUNIT_EXPECT_TRUE(test, out->connector.connected);
	KUNIT_EXPECT_EQ(test, dcp->tunnel_hpd, DCP_TUNNEL_HPD_ASSERTED);

	/* A subsequent high on the same route can confirm the next mode. */
	dcp_host_set_mode_flags(dcp, 1, -1, -1, false, -1);
	dcp_host_on_hotplug(dcp, 0);
	dcp_host_on_hotplug(dcp, 1);
	dcp_host_set_mode_flags(dcp, 0, 1, 0, true, -1);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_TRUE(test, dcp->valid_mode);
	KUNIT_EXPECT_TRUE(test, out->connector.connected);
	KUNIT_EXPECT_EQ(test, out->probes, 0);
}

static void dcp_resume_unplug(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = &display->external->dcp;

	idle_output(test);
	/* Even an HPD low ignored during a modeset must retire the budget. */
	dcp->during_modeset = true;
	dcp_host_on_hotplug(dcp, 0);
	dcp->during_modeset = false;
	check_restore(test, false);
}

static void check_source_loss(struct kunit *test, bool during_modeset)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	struct drm_pending_vblank_event *flip;

	check_restore(test, true);
	INIT_WORK(&out->connector.hotplug_wq, count_probes);
	dcp->valid_mode = true;
	dcp->hdr10_active = true;
	dcp->sink_hdr10 = true;
	dcp->during_modeset = during_modeset;
	dcp_host_on_hotplug(dcp, 0);
	dcp->during_modeset = false;
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_EQ(test, out->connector.connected, during_modeset);
	KUNIT_EXPECT_EQ(test, out->probes, during_modeset ? 0 : 1);

	/* A modeset can leave one flip outstanding after the last callback. */
	flip = kzalloc_obj(*flip);
	KUNIT_ASSERT_NOT_NULL(test, flip);
	flip->event.base.type = DRM_EVENT_FLIP_COMPLETE;
	out->crtc.base.state->event = flip;
	apple_crtc_atomic_begin(&out->crtc.base, NULL);

	/* Replace the embedded fixture before the route frees its modes. */
	dcp->modes = kmemdup(&out->mode, sizeof(out->mode), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, dcp->modes);
	scoped_guard(mutex, &dcp->hpd_mutex) {
		dcp->tunnel_hpd = DCP_TUNNEL_HPD_OFF;
		dcp->tunnel_retiring = 1;
		dcp_tunnel_disconnected(dcp);
	}
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_FALSE(test, out->connector.connected);
	KUNIT_EXPECT_FALSE(test, dcp->valid_mode);
	KUNIT_EXPECT_FALSE(test, dcp->hdr10_active);
	KUNIT_EXPECT_FALSE(test, dcp->sink_hdr10);
	KUNIT_EXPECT_NULL(test, dcp->tunnel_port);
	KUNIT_EXPECT_NULL(test, dcp->modes);
	KUNIT_EXPECT_NULL(test, out->crtc.event);
	dcp_drm_crtc_vblank(&out->crtc);
	KUNIT_EXPECT_EQ(test, out->probes, 1);

	/* A late high must not revive the route before the disabling commit. */
	dcp_host_on_hotplug(dcp, 1);
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_FALSE(test, out->connector.connected);
	KUNIT_EXPECT_EQ(test, out->probes, 1);
	KUNIT_EXPECT_TRUE(test, out->crtc.base.state->active);
	KUNIT_EXPECT_TRUE(test, display->panel->crtc.base.state->active);
}

static void dcp_withdraw_before_hpd(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	struct dcp_display_mode *late;
	u32 edid;

	dcp->nr_modes = 0;
	check_restore(test, false);
	INIT_WORK(&out->connector.hotplug_wq, count_probes);

	/* A callback can arrive before a display request returns an error. */
	dcp->tunnel_port = NULL;
	dcp->tunnel_hpd = DCP_TUNNEL_HPD_OFF;
	dcp->modes = kmemdup(&out->mode, sizeof(out->mode), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, dcp->modes);
	dcp->nr_modes = 1;
	dcp->width_mm = 600;
	dcp->height_mm = 400;
	dcp->chunks.tunnel_generation = dcp->tunnel_generation;
	edid = atomic_read(&dcp->dcpavserv.generation);

	scoped_guard(mutex, &dcp->hpd_mutex) {
		dcp->tunnel_retiring = 1;
		dcp_tunnel_disconnected(dcp);
	}
	flush_work(&out->connector.hotplug_wq);
	KUNIT_EXPECT_FALSE(test, out->connector.connected);
	KUNIT_EXPECT_NE(test, edid, atomic_read(&dcp->dcpavserv.generation));
	KUNIT_EXPECT_EQ(test, dcp->width_mm, 0);
	KUNIT_EXPECT_EQ(test, dcp->height_mm, 0);
	KUNIT_EXPECT_EQ(test, dcp->nr_modes, 0);
	KUNIT_EXPECT_NULL(test, dcp->modes);

	/* The final chunk of the old transfer cannot restore the table. */
	late = kmemdup(&out->mode, sizeof(out->mode), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, late);
	dcp_replace_modes(dcp, late, 1);
	KUNIT_EXPECT_EQ(test, dcp->nr_modes, 0);
	KUNIT_EXPECT_NULL(test, dcp->modes);
}

static void dcp_loss_after_masked_low(struct kunit *test)
{
	check_source_loss(test, true);
}

static void dcp_loss_after_reported_low(struct kunit *test)
{
	check_source_loss(test, false);
}

static void dcp_resume_reallocated(struct kunit *test)
{
	struct test_display *display = test->priv;

	idle_output(test);
	display->external->dcp.tunnel_limit.lanes = 1;
	check_restore(test, false);
}

static void dcp_resume_replaced_service(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = &display->external->dcp;

	idle_output(test);
	dcp->tunnel_service = &dcp->tunnel_service->ep->services[1];
	check_restore(test, false);
}

static void dcp_resume_lower_limit(struct kunit *test)
{
	struct test_display *display = test->priv;

	/* Two RBR lanes can no longer carry the saved 1080p60 RGB mode. */
	display->external->dcp.tunnel_limit.rate = DP_LINK_BW_1_62;
	check_restore(test, false);
}

static void dcp_resume_no_owner(struct kunit *test)
{
	struct test_display *display = test->priv;

	display->external->dcp.tunnel_service = NULL;
	check_restore(test, false);
}

static void dcp_resume_withdrawing(struct kunit *test)
{
	struct test_display *display = test->priv;

	display->external->dcp.tunnel_retiring = 1;
	check_restore(test, false);
}

static void dcp_resume_bad_grant(struct kunit *test)
{
	struct test_display *display = test->priv;

	display->external->dcp.tunnel_limit.lanes = 3;
	check_restore(test, false);
}

static void dcp_resume_changed_owner(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = &display->external->dcp;

	dcp->tunnel_service = &dcp->tunnel_service->ep->services[1];
	check_restore(test, false);
}

static void dcp_resume_lower_rate(struct kunit *test)
{
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_2_7);
	check_restore(test, true);
}

static void blank_with_mode(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;

	check_restore(test, true);
	KUNIT_ASSERT_EQ(test, commit_outputs(display, BLANK_BOTH), 0);
	KUNIT_ASSERT_TRUE(test, out->crtc.base.state->enable);
	KUNIT_ASSERT_FALSE(test, out->crtc.base.state->active);
	KUNIT_ASSERT_PTR_EQ(test, out->connector.base.state->crtc, &out->crtc.base);

	/* No completed change to idle, so there is no saved link. */
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, 0);
}

static void dcp_unblank_assigned(struct kunit *test)
{
	struct test_display *display = test->priv;

	blank_with_mode(test);
	KUNIT_ASSERT_EQ(test, commit_outputs(display, UNBLANK_BOTH), 0);
	KUNIT_EXPECT_TRUE(test, display->panel->crtc.base.state->active);
	KUNIT_EXPECT_TRUE(test, display->external->crtc.base.state->active);
}

static void dcp_unblank_new_mode(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;

	blank_with_mode(test);
	/* A different MODE_ID can have the same period in picoseconds. */
	out->mode.mode.clock--;
	KUNIT_ASSERT_TRUE(test, drm_mode_equal(&out->mode.mode, &out->crtc.base.state->mode));
	KUNIT_EXPECT_EQ(test, commit_outputs(display, SET_BOTH), -EINVAL);
	KUNIT_EXPECT_FALSE(test, display->panel->crtc.base.state->active);
	KUNIT_EXPECT_FALSE(test, out->crtc.base.state->active);
}

static void dcp_retry_idle_invalid_mode(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;
	struct dptx_port *port = dcp->tunnel_port;

	check_restore(test, true);
	/* Firmware lost the mode while the desktop kept its CRTC active. */
	dcp->crtc_active = true;
	dcp->valid_mode = false;
	idle_output(test);
	KUNIT_EXPECT_EQ(test, port->active_link.rate, 0);
	KUNIT_EXPECT_EQ(test, port->active_link.lanes, 0);
	KUNIT_ASSERT_EQ(test, dcp_mode_valid(&out->connector.base, &out->mode.mode), MODE_OK);
	KUNIT_EXPECT_EQ(test, commit_outputs(display, SET_BOTH), 0);
	KUNIT_EXPECT_FALSE(test, dcp_host_can_start_swap(dcp));

	/* A proposal budget must not satisfy the final stream confirmation. */
	dcp->valid_mode = true;
	KUNIT_EXPECT_FALSE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, &out->mode.colors[0]));
	dcp->valid_mode = false;
	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_5_4);
	link_command(test, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 2);
	KUNIT_EXPECT_FALSE(test, dcp_host_can_start_swap(dcp));
	dcp->valid_mode = true;
	KUNIT_ASSERT_TRUE(test, dcp_tunnel_confirm_mode(dcp, &out->mode, &out->mode.colors[0]));
	KUNIT_EXPECT_TRUE(test, dcp_host_can_start_swap(dcp));
}

static void dcp_retry_idle_partial_pair(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;

	check_restore(test, true);
	dcp->crtc_active = true;
	dcp->valid_mode = false;
	link_command(test, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0);
	link_command(test, DPTX_APCALL_SET_LINK_RATE, 0);
	KUNIT_EXPECT_EQ(test, dcp_mode_valid(&out->connector.base, &out->mode.mode),
			MODE_CLOCK_HIGH);
	link_command(test, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0);
	KUNIT_EXPECT_EQ(test, dcp_mode_valid(&out->connector.base, &out->mode.mode),
			MODE_CLOCK_HIGH);
	KUNIT_EXPECT_EQ(test, commit_outputs(display, SET_BOTH), -EINVAL);
}

static void dcp_retry_idle_changed_service(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct test_output *out = display->external;
	struct apple_dcp *dcp = &out->dcp;

	check_restore(test, true);
	dcp->crtc_active = true;
	dcp->valid_mode = false;
	idle_output(test);
	dcp->tunnel_service = &dcp->tunnel_service->ep->services[1];
	KUNIT_EXPECT_EQ(test, dcp_mode_valid(&out->connector.base, &out->mode.mode),
			MODE_CLOCK_HIGH);
	KUNIT_EXPECT_EQ(test, commit_outputs(display, SET_BOTH), -EINVAL);
}

static int test_hpd_irq(struct apple_dcp *dcp, u64 claim,
			struct apple_epic_service *service)
{
	int ret;

	dcp_lifecycle_lock();
	mutex_lock(&dcp->hpd_mutex);
	ret = dptxep_tunnel_hpd_irq(dcp, claim, service);
	mutex_unlock(&dcp->hpd_mutex);
	dcp_lifecycle_unlock();
	return ret;
}

static int hpd_irq_reply(struct apple_epic_service *service)
{
	struct test_output *out = container_of(service->ep->dcp, struct test_output, dcp);

	out->hpd_irqs++;
	return out->hpd_irq_error;
}

static struct apple_dcp *prepare_hpd_irq(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = &display->external->dcp;

	check_restore(test, true);
	dcp->active = true;
	dcp->dptxport[0].enabled = true;
	dcp->tunnel_service->enabled = true;
	dcp->tunnel_cookie = 3;
	dcp->tunnel_phase = DCP_TUNNEL_WITHDRAW;
	kunit_activate_static_stub(test, dptxport_hpd_irq, hpd_irq_reply);
	return dcp;
}

static void dcp_hpd_irq_without_mode(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = prepare_hpd_irq(test);

	dcp->valid_mode = false;
	dcp->crtc_active = false;
	dcp->tunnel_port->active_link = (struct dptx_link){};
	KUNIT_EXPECT_EQ(test, test_hpd_irq(dcp, 3, dcp->tunnel_service), 0);
	KUNIT_EXPECT_EQ(test, display->external->hpd_irqs, 1);
	KUNIT_EXPECT_FALSE(test, dcp->valid_mode);
	KUNIT_EXPECT_EQ(test, dcp->tunnel_hpd, DCP_TUNNEL_HPD_ASSERTED);
}

static void dcp_hpd_irq_stale_owner(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = prepare_hpd_irq(test);
	struct apple_epic_service *old = dcp->tunnel_service;
	struct apple_epic_service *next = &old->ep->services[1];

	KUNIT_EXPECT_EQ(test, test_hpd_irq(dcp, 2, old), -ESTALE);
	dcp->tunnel_service = next;
	dcp->dptxport[0].service = next;
	KUNIT_EXPECT_EQ(test, test_hpd_irq(dcp, 3, old), -ESTALE);
	KUNIT_EXPECT_EQ(test, display->external->hpd_irqs, 0);
}

static void dcp_hpd_irq_pending_mode(struct kunit *test)
{
	const enum dcp_tunnel_hpd states[] = {
		DCP_TUNNEL_HPD_RESUMING, DCP_TUNNEL_HPD_AWAIT_MODE,
		DCP_TUNNEL_HPD_CONNECT_PENDING, DCP_TUNNEL_HPD_DISCONNECT_PENDING,
	};
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = prepare_hpd_irq(test);
	int i;

	dcp->valid_mode = false;
	dcp->during_modeset = true;
	dcp->tunnel_port->active_link = (struct dptx_link){};
	for (i = 0; i < ARRAY_SIZE(states); i++) {
		dcp->tunnel_hpd = states[i];
		KUNIT_EXPECT_EQ(test, test_hpd_irq(dcp, 3, dcp->tunnel_service), 0);
		KUNIT_EXPECT_EQ(test, dcp->tunnel_hpd, states[i]);
		KUNIT_EXPECT_FALSE(test, dcp->valid_mode);
	}
	KUNIT_EXPECT_EQ(test, display->external->hpd_irqs, ARRAY_SIZE(states));
}

static void dcp_hpd_irq_during_teardown(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = prepare_hpd_irq(test);
	struct apple_epic_service *service = dcp->tunnel_service;

	dcp->tunnel_retiring = 3;
	KUNIT_EXPECT_EQ(test, test_hpd_irq(dcp, 3, service), -ESTALE);
	dcp->tunnel_retiring = 0;
	dcp->tunnel_hpd = DCP_TUNNEL_HPD_OFF;
	KUNIT_EXPECT_EQ(test, test_hpd_irq(dcp, 3, service), -ESTALE);
	dcp->tunnel_hpd = DCP_TUNNEL_HPD_ASSERTED;
	dcp->tunnel_phase = DCP_TUNNEL_DRAINING;
	KUNIT_EXPECT_EQ(test, test_hpd_irq(dcp, 3, service), -ESTALE);
	dcp->tunnel_phase = DCP_TUNNEL_WITHDRAW;
	service->torndown = true;
	KUNIT_EXPECT_EQ(test, test_hpd_irq(dcp, 3, service), -ESTALE);
	service->torndown = false;
	dcp->unbinding = true;
	KUNIT_EXPECT_EQ(test, test_hpd_irq(dcp, 3, service), -ESTALE);
	KUNIT_EXPECT_EQ(test, display->external->hpd_irqs, 0);
}

static void dcp_hpd_irq_rpc_error(struct kunit *test)
{
	struct test_display *display = test->priv;
	struct apple_dcp *dcp = prepare_hpd_irq(test);

	display->external->hpd_irq_error = -EIO;
	KUNIT_EXPECT_EQ(test, test_hpd_irq(dcp, 3, dcp->tunnel_service), -EIO);
	KUNIT_EXPECT_EQ(test, display->external->hpd_irqs, 1);
	KUNIT_EXPECT_EQ(test, dcp->tunnel_hpd, DCP_TUNNEL_HPD_ASSERTED);
	KUNIT_EXPECT_EQ(test, dcp->tunnel_phase, DCP_TUNNEL_WITHDRAW);
	KUNIT_EXPECT_EQ(test, dcp->tunnel_retiring, 0);
}

static struct kunit_case resume_cases[] = {
	KUNIT_CASE(dcp_hpd_irq_without_mode),
	KUNIT_CASE(dcp_hpd_irq_stale_owner),
	KUNIT_CASE(dcp_hpd_irq_pending_mode),
	KUNIT_CASE(dcp_hpd_irq_during_teardown),
	KUNIT_CASE(dcp_hpd_irq_rpc_error),
	KUNIT_CASE(dcp_resume_retained),
	KUNIT_CASE(dcp_resume_reduced_link),
	KUNIT_CASE(dcp_resume_timing_lost),
	KUNIT_CASE(dcp_resume_idle),
	KUNIT_CASE(dcp_resume_retired_table),
	KUNIT_CASE(dcp_resume_420_only),
	KUNIT_CASE(dcp_resume_other_vic),
	KUNIT_CASE(dcp_resume_earlier_edid),
	KUNIT_CASE(dcp_resume_power_error),
	KUNIT_CASE(dcp_probe_late_lanes),
	KUNIT_CASE(dcp_probe_while_idle),
	KUNIT_CASE(dcp_resume_deferred),
	KUNIT_CASE(dcp_resume_replaced),
	KUNIT_CASE(dcp_probe_during_resume),
	KUNIT_CASE(dcp_late_modes),
	KUNIT_CASE(dcp_late_modes_after_loss),
	KUNIT_CASE(dcp_unbind_hotplug),
	KUNIT_CASE(dcp_unbind_hotplug_failed_restart),
	KUNIT_CASE(dcp_av_before_probe),
	KUNIT_CASE(dcp_av_after_probe),
	KUNIT_CASE(dcp_av_after_disconnect),
	KUNIT_CASE(dcp_av_before_reprobe),
	KUNIT_CASE(dcp_confirm_sdr),
	KUNIT_CASE(dcp_confirm_hdr),
	KUNIT_CASE(dcp_swap_after_stop),
	KUNIT_CASE(dcp_swap_during_withdrawal),
	KUNIT_CASE(dcp_retrain_late_lanes),
	KUNIT_CASE(dcp_retrain_fallback),
	KUNIT_CASE(dcp_retrain_lane_loss),
	KUNIT_CASE(dcp_retrain_sdr),
	KUNIT_CASE(dcp_resume_hdr_idle),
	KUNIT_CASE(dcp_resume_hdr_reduced),
	KUNIT_CASE(dcp_resume_hdr_stale),
	KUNIT_CASE(dcp_enable_idle_pair),
	KUNIT_CASE(dcp_enable_after_blank),
	KUNIT_CASE(dcp_reject_after_blank),
	KUNIT_CASE(dcp_resume_incomplete_change),
	KUNIT_CASE(dcp_resume_missing_rate),
	KUNIT_CASE(dcp_resume_unannounced_loss),
	KUNIT_CASE(dcp_resume_changed_link),
	KUNIT_CASE(dcp_resume_deactivated),
	KUNIT_CASE(dcp_resume_active_loss),
	KUNIT_CASE(dcp_retry_idle_invalid_mode),
	KUNIT_CASE(dcp_retry_idle_partial_pair),
	KUNIT_CASE(dcp_retry_idle_changed_service),
	KUNIT_CASE(dcp_resume_unplug),
	KUNIT_CASE(dcp_resume_hotplug_order),
	KUNIT_CASE(dcp_resume_terminal_low),
	KUNIT_CASE(dcp_resume_early_high),
	KUNIT_CASE(dcp_tunnel_retry),
	KUNIT_CASE(dcp_withdraw_before_hpd),
	KUNIT_CASE(dcp_loss_after_masked_low),
	KUNIT_CASE(dcp_loss_after_reported_low),
	KUNIT_CASE(dcp_resume_reallocated),
	KUNIT_CASE(dcp_resume_replaced_service),
	KUNIT_CASE(dcp_resume_lower_limit),
	KUNIT_CASE(dcp_resume_changed_owner),
	KUNIT_CASE(dcp_resume_no_owner),
	KUNIT_CASE(dcp_resume_withdrawing),
	KUNIT_CASE(dcp_resume_bad_grant),
	KUNIT_CASE(dcp_resume_lower_rate),
	KUNIT_CASE(dcp_unblank_assigned),
	KUNIT_CASE(dcp_unblank_new_mode),
	{}
};

static struct kunit_suite resume_suite = {
	.name = "apple-dcp-resume",
	.init = setup_display,
	.test_cases = resume_cases,
};

kunit_test_suite(resume_suite);
