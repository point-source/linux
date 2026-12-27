// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Included by iomfb.c to test the event handoff with the DRM vblank core. */

#include <kunit/test.h>

#include <drm/drm_atomic_helper.h>
#include <drm/drm_drv.h>
#include <drm/drm_kunit_helpers.h>
#include <drm/drm_modeset_helper.h>
#include <drm/drm_vblank.h>

#include "../dcp.h"
#include "../dcp_rs_ffi.h"

struct flip_count {
	struct completion done;
	struct completion released;
	atomic_t sent;
};

struct vblank_test {
	struct drm_device drm;
	struct platform_device pdev;
	struct drm_framebuffer held;
	struct apple_crtc crtc;
	struct apple_dcp dcp;
	struct flip_count first, next;
};

static const struct drm_crtc_funcs vblank_funcs = {
	.reset = drm_atomic_helper_crtc_reset,
	.atomic_destroy_state = drm_atomic_helper_crtc_destroy_state,
	.atomic_duplicate_state = drm_atomic_helper_crtc_duplicate_state,
	.enable_vblank = apple_crtc_enable_vblank,
	.disable_vblank = apple_crtc_disable_vblank,
	.get_vblank_timestamp = apple_crtc_get_vblank_timestamp,
};

static int vblank_init(struct kunit *test)
{
	struct device *dev = drm_kunit_helper_alloc_device(test);
	struct vblank_test *ctx;
	struct drm_display_mode *mode;
	struct drm_plane *primary;
	struct drm_device *drm;
	int ret;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dev);
	ctx = drm_kunit_helper_alloc_drm_device(test, dev, struct vblank_test, drm,
					       DRIVER_MODESET | DRIVER_ATOMIC);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, ctx);
	drm = &ctx->drm;
	primary = drm_kunit_helper_create_primary_plane(test, drm, NULL, NULL, NULL, 0, NULL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, primary);
	ret = drmm_crtc_init_with_planes(drm, &ctx->crtc.base, primary, NULL, &vblank_funcs, NULL);
	KUNIT_ASSERT_EQ(test, ret, 0);
	apple_crtc_vblank_init(&ctx->crtc);
	ctx->dcp.crtc = &ctx->crtc;
	ctx->dcp.dev = dev;
	ctx->crtc.dcp = &ctx->pdev;
	platform_set_drvdata(&ctx->pdev, &ctx->dcp);
	spin_lock_init(&ctx->dcp.fb_lock);
	INIT_LIST_HEAD(&ctx->dcp.pending_swaps);
	INIT_LIST_HEAD(&ctx->dcp.retired_swaps);
	mode = drm_kunit_display_mode_from_cea_vic(test, drm, 16);
	KUNIT_ASSERT_NOT_NULL(test, mode);
	drm_mode_set_crtcinfo(mode, 0);
	KUNIT_ASSERT_EQ(test, drm_vblank_init(drm, 1), 0);
	drm_mode_config_reset(drm);
	drm_calc_timestamping_constants(&ctx->crtc.base, mode);
	apple_crtc_vblank_reset(&ctx->crtc);
	drm_crtc_vblank_on(&ctx->crtc.base);
	test->priv = ctx;
	return 0;
}

static void vblank_exit(struct kunit *test)
{
	struct vblank_test *ctx = test->priv;

	iomfb_destroy(&ctx->dcp);
	dcp_drm_crtc_vblank(&ctx->crtc);
	drm_crtc_vblank_off(&ctx->crtc.base);
	hrtimer_cancel(&ctx->crtc.vblank_timer);
	KUNIT_EXPECT_FALSE(test, ctx->crtc.vblank_enabled);
	KUNIT_EXPECT_TRUE(test, list_empty(&ctx->drm.vblank_event_list));
	/* The modeset guard is the only remaining reference. */
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->drm.vblank[0].refcount), 1);
}

static void count_event(struct completion *done)
{
	struct flip_count *count = container_of(done, struct flip_count, done);

	atomic_inc(&count->sent);
	complete(&count->released);
}

static void begin_flip(struct kunit *test, struct flip_count *count)
{
	struct vblank_test *ctx = test->priv;
	struct drm_pending_vblank_event *flip;

	/* Events with no file owner are freed on delivery by the DRM core. */
	flip = kzalloc_obj(*flip);
	KUNIT_ASSERT_NOT_NULL(test, flip);
	init_completion(&count->done);
	init_completion(&count->released);
	atomic_set(&count->sent, 0);
	flip->event.base.type = DRM_EVENT_FLIP_COMPLETE;
	flip->base.completion = &count->done;
	flip->base.completion_release = count_event;
	ctx->crtc.base.state->event = flip;
	apple_crtc_atomic_begin(&ctx->crtc.base, NULL);
	KUNIT_ASSERT_PTR_EQ(test, ctx->crtc.event, flip);
	KUNIT_EXPECT_NULL(test, ctx->crtc.base.state->event);
}

static void queue_swap(struct kunit *test, u32 id)
{
	struct vblank_test *ctx = test->priv;
	struct dcp_swap *frame = kzalloc_obj(*frame);

	KUNIT_ASSERT_NOT_NULL(test, frame);
	frame->mask = BIT(0);
	dcp_swap_stage(&ctx->dcp, frame);
	dcp_host_on_swap_start(&ctx->dcp, id);
}

static void present_swap(struct kunit *test, u32 id)
{
	struct vblank_test *ctx = test->priv;

	dcp_host_on_swap_complete(&ctx->dcp, id, false, 0, 0, NULL, false);
}

enum stale_callback {
	LATE_SWAP,
	DUPLICATE_SWAP,
	UNKNOWN_SWAP,
	BEFORE_FLUSH,
	FAILED_CLEAR,
};

static void check_stale_callback(struct kunit *test, enum stale_callback scenario)
{
	struct vblank_test *ctx = test->priv;

	begin_flip(test, &ctx->first);
	queue_swap(test, 10);
	dcp_host_on_swap_submitted(&ctx->dcp, 0, false);
	if (scenario == DUPLICATE_SWAP)
		present_swap(test, 10);
	else
		dcp_drm_crtc_vblank(&ctx->crtc);
	KUNIT_ASSERT_EQ(test, atomic_read(&ctx->first.sent), 1);

	begin_flip(test, &ctx->next);
	if (scenario != BEFORE_FLUSH) {
		queue_swap(test, 11);
		dcp_host_on_swap_submitted(&ctx->dcp, 0, false);
	}
	if (scenario == FAILED_CLEAR)
		dcp_host_on_swap_submitted(&ctx->dcp, 1, true);
	else
		present_swap(test, scenario == UNKNOWN_SWAP ? 999 : 10);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->next.sent), 0);
	KUNIT_EXPECT_NOT_NULL(test, ctx->crtc.event);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->drm.vblank[0].refcount), 1);
	if (scenario == BEFORE_FLUSH) {
		queue_swap(test, 11);
		dcp_host_on_swap_submitted(&ctx->dcp, 0, false);
	}
	present_swap(test, 11);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->next.sent), 1);
	KUNIT_EXPECT_NULL(test, ctx->crtc.event);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->drm.vblank[0].refcount), 0);
}

static void late_swap(struct kunit *test)
{
	check_stale_callback(test, LATE_SWAP);
}

static void duplicate_swap(struct kunit *test)
{
	check_stale_callback(test, DUPLICATE_SWAP);
}

static void unknown_swap(struct kunit *test)
{
	check_stale_callback(test, UNKNOWN_SWAP);
}

static void between_begin_flush(struct kunit *test)
{
	check_stale_callback(test, BEFORE_FLUSH);
}

static void failed_clear(struct kunit *test)
{
	check_stale_callback(test, FAILED_CLEAR);
}

static void failed_previous(struct kunit *test)
{
	struct vblank_test *ctx = test->priv;

	begin_flip(test, &ctx->first);
	queue_swap(test, 10);
	dcp_drm_crtc_vblank(&ctx->crtc);
	begin_flip(test, &ctx->next);
	dcp_host_on_swap_submitted(&ctx->dcp, 1, false);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->next.sent), 0);
	queue_swap(test, 11);
	dcp_host_on_swap_submitted(&ctx->dcp, 1, false);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->next.sent), 1);
}

static void check_skip(struct kunit *test, bool defer, bool replaced)
{
	struct vblank_test *ctx = test->priv;
	struct dcp_swap *frame = kzalloc_obj(*frame);

	KUNIT_ASSERT_NOT_NULL(test, frame);
	begin_flip(test, &ctx->first);
	ctx->held.base.free_cb = scanout_fb_free;
	kref_init(&ctx->held.base.refcount);
	drm_framebuffer_get(&ctx->held);
	frame->fb[0] = &ctx->held;
	frame->mask = BIT(0);
	dcp_swap_stage(&ctx->dcp, frame);
	if (replaced) {
		dcp_drm_crtc_vblank(&ctx->crtc);
		begin_flip(test, &ctx->next);
	}
	dcp_host_skip_swap(&ctx->dcp, defer);
	KUNIT_EXPECT_NULL(test, ctx->dcp.staged);
	KUNIT_EXPECT_EQ(test, drm_framebuffer_read_refcount(&ctx->held), 1u);
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&ctx->first.released, HZ), 0UL);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->first.sent), 1);
	if (replaced) {
		KUNIT_EXPECT_EQ(test, atomic_read(&ctx->next.sent), 0);
		KUNIT_EXPECT_NOT_NULL(test, ctx->crtc.event);
		dcp_drm_crtc_vblank(&ctx->crtc);
		KUNIT_EXPECT_EQ(test, atomic_read(&ctx->next.sent), 1);
	}
}

static void skip_disconnected(struct kunit *test)
{
	check_skip(test, false, false);
}

static void skip_noop(struct kunit *test)
{
	check_skip(test, true, false);
}

static void skip_late_disconnect(struct kunit *test)
{
	check_skip(test, false, true);
}

static void skip_late_noop(struct kunit *test)
{
	check_skip(test, true, true);
}

static void swap_retires_once(struct kunit *test)
{
	struct vblank_test *ctx = test->priv;

	begin_flip(test, &ctx->first);
	KUNIT_EXPECT_TRUE(test, ctx->crtc.event_vblank_ref);
	drm_crtc_handle_vblank(&ctx->crtc.base);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->first.sent), 0);
	queue_swap(test, 7);
	present_swap(test, 7);
	dcp_host_on_swap_submitted(&ctx->dcp, 0, false);
	dcp_drm_crtc_vblank_next(&ctx->crtc);
	KUNIT_EXPECT_NULL(test, ctx->crtc.event);
	KUNIT_EXPECT_FALSE(test, ctx->crtc.event_vblank_ref);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->first.sent), 1);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->drm.vblank[0].refcount), 0);
}

static void fallback_preserves_next_flip(struct kunit *test)
{
	struct vblank_test *ctx = test->priv;

	begin_flip(test, &ctx->first);
	dcp_drm_crtc_vblank_next(&ctx->crtc);
	KUNIT_EXPECT_NULL(test, ctx->crtc.event);
	KUNIT_EXPECT_FALSE(test, ctx->crtc.event_vblank_ref);
	begin_flip(test, &ctx->next);
	KUNIT_ASSERT_NE(test, wait_for_completion_timeout(&ctx->first.released, HZ), 0UL);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->first.sent), 1);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->next.sent), 0);
	KUNIT_EXPECT_TRUE(test, ctx->crtc.event_vblank_ref);
	queue_swap(test, 9);
	dcp_host_on_swap_submitted(&ctx->dcp, 0, false);
	present_swap(test, 9);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->next.sent), 1);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->drm.vblank[0].refcount), 0);
}

static void disable_drains_fallback(struct kunit *test)
{
	struct vblank_test *ctx = test->priv;

	begin_flip(test, &ctx->first);
	/* Hold the frame boundary until the CRTC is turned off. */
	hrtimer_cancel(&ctx->crtc.vblank_timer);
	dcp_drm_crtc_vblank_next(&ctx->crtc);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->first.sent), 0);
	drm_crtc_vblank_off(&ctx->crtc.base);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->first.sent), 1);

	/* A commit without a vblank reference must still make progress. */
	begin_flip(test, &ctx->next);
	KUNIT_EXPECT_FALSE(test, ctx->crtc.event_vblank_ref);
	dcp_drm_crtc_vblank_next(&ctx->crtc);
	KUNIT_EXPECT_EQ(test, atomic_read(&ctx->next.sent), 1);
	KUNIT_EXPECT_NULL(test, ctx->crtc.event);
}

static void flush_without_transport(struct kunit *test)
{
	struct vblank_test *ctx = test->priv;
	struct drm_device *drm = &ctx->drm;
	struct drm_modeset_acquire_ctx acquire;
	struct drm_atomic_commit *commit;
	struct drm_crtc_state *state;
	int ret;

	begin_flip(test, &ctx->first);
	commit = drm_atomic_commit_alloc(drm);
	KUNIT_ASSERT_NOT_NULL(test, commit);
	commit->acquire_ctx = &acquire;
	DRM_MODESET_LOCK_ALL_BEGIN(drm, acquire, 0, ret);
	state = drm_atomic_get_crtc_state(commit, &ctx->crtc.base);
	ret = PTR_ERR_OR_ZERO(state);
	if (!ret)
		dcp_flush(&ctx->crtc.base, commit);
	if (ret == -EDEADLK)
		drm_atomic_commit_clear(commit);
	DRM_MODESET_LOCK_ALL_END(drm, acquire, ret);
	drm_atomic_commit_put(commit);
	KUNIT_ASSERT_EQ(test, ret, 0);
	KUNIT_EXPECT_NULL(test, ctx->dcp.staged);
	KUNIT_EXPECT_NULL(test, ctx->crtc.event);
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&ctx->first.released, HZ), 0UL);
}

static struct kunit_case vblank_cases[] = {
	KUNIT_CASE(flush_without_transport),
	KUNIT_CASE(swap_retires_once),
	KUNIT_CASE(fallback_preserves_next_flip),
	KUNIT_CASE(disable_drains_fallback),
	KUNIT_CASE(late_swap),
	KUNIT_CASE(duplicate_swap),
	KUNIT_CASE(unknown_swap),
	KUNIT_CASE(between_begin_flush),
	KUNIT_CASE(failed_clear),
	KUNIT_CASE(failed_previous),
	KUNIT_CASE(skip_disconnected),
	KUNIT_CASE(skip_noop),
	KUNIT_CASE(skip_late_disconnect),
	KUNIT_CASE(skip_late_noop),
	{}
};

static struct kunit_suite vblank_suite = {
	.name = "apple-dcp-vblank",
	.init = vblank_init,
	.exit = vblank_exit,
	.test_cases = vblank_cases,
};

kunit_test_suite(vblank_suite);
