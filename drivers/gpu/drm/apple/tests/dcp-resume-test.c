// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Restore a panel and a tunneled output with no firmware or physical links. */

#include <kunit/test.h>

#include <drm/display/drm_dp.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_crtc_helper.h>
#include <drm/drm_drv.h>
#include <drm/drm_kunit_helpers.h>
#include <drm/drm_managed.h>
#include <drm/drm_modeset_helper.h>

#include "../dcp.h"

struct test_output {
	struct apple_crtc crtc;
	struct drm_encoder encoder;
	struct apple_connector connector;
	struct platform_device pdev;
	struct apple_dcp dcp;
	struct dcp_display_mode mode;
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
		dcp->tunnel_port = &dcp->dptxport[0];
		out->mode.tunnel_port = dcp->tunnel_port;
		dcp->tunnel_port->active_link = (struct dptx_link) {
			.rate = DP_LINK_BW_5_4, .lanes = 2,
		};
	}

	return out;
}

static int enable_output(struct kunit *test, struct drm_device *drm, struct test_output *out)
{
	struct drm_modeset_acquire_ctx ctx;
	int ret;

	DRM_MODESET_LOCK_ALL_BEGIN(drm, ctx, 0, ret);
	ret = drm_kunit_helper_enable_crtc_connector(test, drm, &out->crtc.base,
						     &out->connector.base, &out->mode.mode, &ctx);
	DRM_MODESET_LOCK_ALL_END(drm, ctx, ret);
	return ret;
}

static int setup_display(struct kunit *test)
{
	struct device *dev = drm_kunit_helper_alloc_device(test);
	struct test_display *display;
	struct drm_device *drm;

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
	KUNIT_ASSERT_EQ(test, enable_output(test, drm, display->panel), 0);
	KUNIT_ASSERT_EQ(test, enable_output(test, drm, display->external), 0);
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

static struct kunit_case resume_cases[] = {
	KUNIT_CASE(dcp_resume_retained),
	KUNIT_CASE(dcp_resume_reduced_link),
	KUNIT_CASE(dcp_resume_timing_lost),
	{}
};

static struct kunit_suite resume_suite = {
	.name = "apple-dcp-resume",
	.init = setup_display,
	.test_cases = resume_cases,
};

kunit_test_suite(resume_suite);
