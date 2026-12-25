// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* A delayed fallback must not signal the flip that follows it. */

#include <kunit/test.h>

#include <drm/drm_device.h>
#include <drm/drm_vblank.h>

#include "../dcp.h"
#include "../dcp_rs_ffi.h"

struct vblank_test {
	struct drm_device drm;
	struct apple_crtc crtc;
	struct drm_crtc_state state;
	struct apple_dcp dcp;
	struct completion running;
	struct completion proceed;
	unsigned int calls;
	bool preserved;
};

static void hold_first_vblank(struct work_struct *work)
{
	struct apple_dcp *dcp = container_of(work, struct apple_dcp, vblank_wq);
	struct vblank_test *ctx = container_of(dcp, struct vblank_test, dcp);

	if (++ctx->calls == 1) {
		complete(&ctx->running);
		wait_for_completion(&ctx->proceed);
	}

	dcp_delayed_vblank(work);
	if (ctx->calls == 1)
		ctx->preserved = ctx->crtc.event != NULL;
}

static void check_replacement(struct kunit *test, bool requeue)
{
	struct drm_pending_vblank_event *first, *next;
	struct vblank_test *ctx;

	ctx = kunit_kzalloc(test, sizeof(*ctx), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, ctx);
	spin_lock_init(&ctx->drm.event_lock);
	ctx->crtc.base.dev = &ctx->drm;
	ctx->crtc.base.state = &ctx->state;
	ctx->dcp.crtc = &ctx->crtc;
	init_completion(&ctx->running);
	init_completion(&ctx->proceed);
	INIT_WORK(&ctx->dcp.vblank_wq, hold_first_vblank);

	/* DRM frees these on delivery since they have no file owner. */
	first = kzalloc_obj(*first);
	KUNIT_ASSERT_NOT_NULL(test, first);
	next = kzalloc_obj(*next);
	if (!next) {
		kfree(first);
		KUNIT_FAIL(test, "Could not allocate replacement flip");
		return;
	}
	first->event.base.type = DRM_EVENT_FLIP_COMPLETE;
	next->event.base.type = DRM_EVENT_FLIP_COMPLETE;

	ctx->state.event = first;
	apple_crtc_atomic_begin(&ctx->crtc.base, NULL);
	dcp_host_schedule_vblank(&ctx->dcp);
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&ctx->running, HZ), 0UL);
	dcp_drm_crtc_page_flip(&ctx->dcp, ktime_get());
	KUNIT_EXPECT_NULL(test, ctx->crtc.event);

	ctx->state.event = next;
	apple_crtc_atomic_begin(&ctx->crtc.base, NULL);
	if (requeue)
		dcp_host_schedule_vblank(&ctx->dcp);

	complete(&ctx->proceed);
	flush_work(&ctx->dcp.vblank_wq);
	KUNIT_EXPECT_TRUE(test, ctx->preserved);
	KUNIT_EXPECT_EQ(test, ctx->calls, requeue ? 2 : 1);
	KUNIT_EXPECT_EQ(test, ctx->crtc.event == NULL, requeue);
	dcp_drm_crtc_vblank(&ctx->crtc);
}

static void real_swap_then_flip(struct kunit *test)
{
	check_replacement(test, false);
}

static void real_swap_then_fallback(struct kunit *test)
{
	check_replacement(test, true);
}

static struct kunit_case vblank_cases[] = {
	KUNIT_CASE(real_swap_then_flip),
	KUNIT_CASE(real_swap_then_fallback),
	{}
};

static struct kunit_suite vblank_suite = {
	.name = "apple-dcp-vblank",
	.test_cases = vblank_cases,
};

kunit_test_suite(vblank_suite);
