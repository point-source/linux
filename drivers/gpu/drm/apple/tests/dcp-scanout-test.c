// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Included by iomfb.c to exercise scanout ownership without display hardware. */

#include <kunit/test.h>

struct scanout_test {
	struct apple_dcp dcp;
	struct drm_framebuffer fb[8];
};

static void scanout_fb_free(struct kref *ref)
{
	/* The fixture retains the initial reference throughout each test. */
	WARN_ON_ONCE(1);
}

static int scanout_init(struct kunit *test)
{
	struct scanout_test *ctx;
	int i;

	ctx = kunit_kzalloc(test, sizeof(*ctx), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, ctx);
	test->priv = ctx;
	spin_lock_init(&ctx->dcp.fb_lock);
	INIT_LIST_HEAD(&ctx->dcp.pending_swaps);
	INIT_LIST_HEAD(&ctx->dcp.retired_swaps);
	for (i = 0; i < ARRAY_SIZE(ctx->fb); i++) {
		ctx->fb[i].base.free_cb = scanout_fb_free;
		kref_init(&ctx->fb[i].base.refcount);
	}
	return 0;
}

static void scanout_exit(struct kunit *test)
{
	struct scanout_test *ctx = test->priv;
	int i;

	iomfb_destroy(&ctx->dcp);
	for (i = 0; i < ARRAY_SIZE(ctx->fb); i++)
		KUNIT_EXPECT_EQ(test, drm_framebuffer_read_refcount(&ctx->fb[i]), 1u);
}

static void scanout_stage(struct kunit *test, unsigned long mask, int image)
{
	struct scanout_test *ctx = test->priv;
	struct dcp_swap *frame;
	unsigned int i;

	frame = kzalloc_obj(*frame);
	KUNIT_ASSERT_NOT_NULL(test, frame);
	frame->mask = mask;
	for_each_set_bit(i, &mask, DCP_MAX_PLANES) {
		if (image < 0)
			continue;
		frame->fb[i] = &ctx->fb[image];
		drm_framebuffer_get(frame->fb[i]);
	}
	dcp_swap_stage(&ctx->dcp, frame);
}

static void scanout_submit(struct kunit *test, unsigned long mask, int image, u32 id)
{
	struct scanout_test *ctx = test->priv;

	scanout_stage(test, mask, image);
	dcp_host_on_swap_start(&ctx->dcp, id);
}

static void scanout_ack(struct kunit *test, bool failed)
{
	struct scanout_test *ctx = test->priv;

	dcp_swap_finish(&ctx->dcp, failed, false);
}

static void scanout_complete(struct kunit *test, u32 id)
{
	struct scanout_test *ctx = test->priv;

	dcp_swap_present(&ctx->dcp, id);
}

static void scanout_expect(struct kunit *test, int image, unsigned int count)
{
	struct scanout_test *ctx = test->priv;

	KUNIT_EXPECT_EQ(test, drm_framebuffer_read_refcount(&ctx->fb[image]), count);
}

static void scanout_first(struct kunit *test)
{
	scanout_submit(test, BIT(0), 0, 10);
	scanout_ack(test, false);
	scanout_complete(test, 10);
}

static void scanout_skipped_updates(struct kunit *test)
{
	scanout_first(test);
	for (int i = 0; i < 128; i++) {
		scanout_stage(test, BIT(0), 1 + i % 3);
		scanout_expect(test, 0, 2);
		for (int n = 1; n <= 3; n++)
			scanout_expect(test, n, n == 1 + i % 3 ? 2 : 1);
	}
}

static void scanout_rejected_primary(struct kunit *test)
{
	scanout_first(test);
	for (int i = 0; i < 8; i++) {
		scanout_submit(test, BIT(0), 1, 11 + i);
		scanout_ack(test, true);
		scanout_expect(test, 0, 2);
		scanout_expect(test, 1, 1);
	}
	scanout_submit(test, BIT(1), 2, 19);
	scanout_ack(test, false);
	scanout_complete(test, 19);
	scanout_submit(test, BIT(1), 3, 20);
	scanout_ack(test, false);
	scanout_complete(test, 20);
	scanout_expect(test, 0, 2);
}

static void scanout_late_completion(struct kunit *test)
{
	scanout_first(test);
	scanout_submit(test, BIT(0), 1, 11);
	scanout_ack(test, false);
	scanout_submit(test, BIT(0), 2, 12);
	scanout_ack(test, false);
	scanout_complete(test, 11);
	scanout_submit(test, BIT(1), 3, 13);
	scanout_ack(test, false);
	scanout_expect(test, 0, 1);
	scanout_expect(test, 1, 2);
	scanout_expect(test, 2, 2);
	scanout_complete(test, 12);
	scanout_complete(test, 13);
	scanout_submit(test, BIT(1), 4, 14);
	scanout_ack(test, false);
	scanout_expect(test, 1, 1);
}

static void scanout_unknown_completion(struct kunit *test)
{
	scanout_first(test);
	scanout_submit(test, BIT(0), 1, 11);
	scanout_ack(test, false);
	scanout_complete(test, 99);
	scanout_submit(test, BIT(1), 2, 12);
	scanout_ack(test, false);
	scanout_expect(test, 0, 2);
	scanout_complete(test, 11);
	scanout_complete(test, 12);
}

static void scanout_overtaken_layers(struct kunit *test)
{
	scanout_first(test);
	scanout_submit(test, BIT(0) | BIT(1), 1, 11);
	scanout_ack(test, false);
	scanout_submit(test, BIT(0), 2, 12);
	scanout_ack(test, false);
	scanout_complete(test, 12);
	scanout_submit(test, BIT(2), 3, 13);
	scanout_ack(test, false);
	scanout_expect(test, 0, 1);
	scanout_expect(test, 1, 3);
	scanout_complete(test, 11);
	scanout_complete(test, 13);
	scanout_submit(test, BIT(2), 4, 14);
	scanout_ack(test, false);
	scanout_expect(test, 1, 2);
	scanout_expect(test, 2, 2);
}

static void scanout_shared_buffer(struct kunit *test)
{
	scanout_submit(test, GENMASK(3, 0), 0, U32_MAX);
	scanout_ack(test, false);
	scanout_complete(test, U32_MAX);
	scanout_expect(test, 0, 5);
	scanout_submit(test, GENMASK(3, 0), -1, 0);
	scanout_ack(test, false);
	scanout_expect(test, 0, 5);
	scanout_complete(test, 0);
	scanout_submit(test, BIT(0), 1, 1);
	scanout_ack(test, false);
	scanout_expect(test, 0, 1);
}

static void scanout_callback_before_ack(struct kunit *test)
{
	scanout_submit(test, BIT(0), 0, 10);
	scanout_complete(test, 10);
	scanout_ack(test, false);
	scanout_expect(test, 0, 2);
	scanout_submit(test, BIT(0), 1, 11);
	scanout_complete(test, 11);
	scanout_ack(test, false);
	scanout_expect(test, 0, 1);
	scanout_expect(test, 1, 2);
}

static void scanout_clear_before_ack(struct kunit *test)
{
	struct scanout_test *ctx = test->priv;

	scanout_submit(test, BIT(0), 0, 10);
	scanout_complete(test, 10);
	dcp_swap_finish(&ctx->dcp, false, true);
	scanout_ack(test, true);
	scanout_expect(test, 0, 2);
}

static void scanout_complete_then_unbind(struct kunit *test)
{
	struct scanout_test *ctx = test->priv;

	scanout_first(test);
	scanout_submit(test, BIT(0), 1, 11);
	scanout_ack(test, false);
	scanout_complete(test, 11);
	scanout_submit(test, BIT(1), 2, 12);
	scanout_ack(test, false);
	scanout_stage(test, BIT(2), 3);
	iomfb_destroy(&ctx->dcp);
	for (int i = 0; i < 4; i++)
		scanout_expect(test, i, 1);
	KUNIT_EXPECT_TRUE(test, list_empty(&ctx->dcp.pending_swaps));
	KUNIT_EXPECT_TRUE(test, list_empty(&ctx->dcp.retired_swaps));
	KUNIT_EXPECT_NULL(test, ctx->dcp.staged);
}

static struct kunit_case scanout_cases[] = {
	KUNIT_CASE(scanout_skipped_updates),
	KUNIT_CASE(scanout_rejected_primary),
	KUNIT_CASE(scanout_late_completion),
	KUNIT_CASE(scanout_unknown_completion),
	KUNIT_CASE(scanout_overtaken_layers),
	KUNIT_CASE(scanout_shared_buffer),
	KUNIT_CASE(scanout_callback_before_ack),
	KUNIT_CASE(scanout_complete_then_unbind),
	KUNIT_CASE(scanout_clear_before_ack),
	{}
};

static struct kunit_suite scanout_suite = {
	.name = "apple-dcp-scanout",
	.init = scanout_init,
	.exit = scanout_exit,
	.test_cases = scanout_cases,
};

kunit_test_suite(scanout_suite);
