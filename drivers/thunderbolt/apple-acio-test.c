// SPDX-License-Identifier: GPL-2.0
/*
 * Real ACIO switch callback error-contract tests. Assisted-By: LLM.
 * Included by apple.c. Start/stop/wait and drvdata lookup are device leaves;
 * cable decoding, validation, retry and return propagation remain production.
 */
#include <kunit/device.h>
#include <kunit/test.h>

struct apple_cio_test_ctx {
	struct apple_cio acio;
	int start_ret[2];
	int starts;
	int stops;
	int waits;
	int active;
};

static struct apple_cio *
apple_cio_test_data(struct typec_thunderbolt_switch_dev *sw)
{
	return &((struct apple_cio_test_ctx *)sw)->acio;
}

static int apple_cio_test_start(struct apple_cio *acio)
{
	struct apple_cio_test_ctx *ctx = container_of(acio, struct apple_cio_test_ctx, acio);
	int i = ctx->starts++;
	int ret = i < ARRAY_SIZE(ctx->start_ret) ? ctx->start_ret[i] : -E2BIG;

	lockdep_assert_held(&acio->lock);
	if (!ret)
		acio->current_cable_info = acio->target_cable_info;
	return ret;
}

static void apple_cio_test_stop(struct apple_cio *acio)
{
	struct apple_cio_test_ctx *ctx = container_of(acio, struct apple_cio_test_ctx, acio);

	lockdep_assert_held(&acio->lock);
	ctx->stops++;
	acio->current_cable_info = 0;
}

static int apple_cio_test_wait(struct apple_cio *acio)
{
	struct apple_cio_test_ctx *ctx = container_of(acio, struct apple_cio_test_ctx, acio);

	lockdep_assert_held(&acio->lock);
	ctx->waits++;
	return ctx->active;
}

static int apple_cio_test_init(struct kunit *test)
{
	struct apple_cio_test_ctx *ctx;

	ctx = kunit_kzalloc(test, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;
	ctx->acio.dev = kunit_device_register(test, "apple-cio-transition-test");
	if (IS_ERR(ctx->acio.dev))
		return PTR_ERR(ctx->acio.dev);
	mutex_init(&ctx->acio.lock);
	test->priv = ctx;
	kunit_activate_static_stub(test, apple_cio_switch_data, apple_cio_test_data);
	kunit_activate_static_stub(test, apple_cio_start, apple_cio_test_start);
	kunit_activate_static_stub(test, apple_cio_stop, apple_cio_test_stop);
	kunit_activate_static_stub(test, apple_cio_wait_powered_off, apple_cio_test_wait);
	return 0;
}

static int apple_cio_test_set(struct apple_cio_test_ctx *ctx,
			      const struct typec_thunderbolt_switch_data *data)
{
	return apple_cio_tbt_switch_set((struct typec_thunderbolt_switch_dev *)ctx, data);
}

static struct typec_thunderbolt_switch_data apple_cio_test_usb4(void)
{
	return (struct typec_thunderbolt_switch_data) {
		.state = TYPEC_THUNDERBOLT_SWITCH_USB4,
		.orientation = TYPEC_ORIENTATION_NORMAL,
	};
}

static void apple_cio_test_rejected_target(struct kunit *test)
{
	struct apple_cio_test_ctx *ctx = test->priv;
	struct typec_thunderbolt_switch_data data = apple_cio_test_usb4();

	KUNIT_ASSERT_EQ(test, apple_cio_test_set(ctx, &data), 0);
	KUNIT_ASSERT_NE(test, ctx->acio.current_cable_info, 0U);
	/* An active cable-key change without OFF must stop, never report applied. */
	data.orientation = TYPEC_ORIENTATION_REVERSE;
	KUNIT_EXPECT_EQ(test, apple_cio_test_set(ctx, &data), -EAGAIN);
	KUNIT_EXPECT_EQ(test, ctx->starts, 1);
	KUNIT_EXPECT_EQ(test, ctx->stops, 1);
	KUNIT_EXPECT_EQ(test, ctx->acio.current_cable_info, 0U);
	KUNIT_EXPECT_EQ(test, ctx->acio.target_cable_info, 0U);
	/* Recovery needs a later caller request, not a new retry inside the guard. */
	KUNIT_EXPECT_EQ(test, apple_cio_test_set(ctx, &data), 0);
	KUNIT_EXPECT_EQ(test, ctx->starts, 2);
}

static void apple_cio_test_duplicate_active(struct kunit *test)
{
	struct apple_cio_test_ctx *ctx = test->priv;
	struct typec_thunderbolt_switch_data data = apple_cio_test_usb4();

	KUNIT_ASSERT_EQ(test, apple_cio_test_set(ctx, &data), 0);
	KUNIT_EXPECT_EQ(test, apple_cio_test_set(ctx, &data), 0);
	KUNIT_EXPECT_EQ(test, ctx->starts, 1);
	KUNIT_EXPECT_EQ(test, ctx->stops, 0);
}

static void apple_cio_test_off(struct kunit *test)
{
	struct apple_cio_test_ctx *ctx = test->priv;
	struct typec_thunderbolt_switch_data data = apple_cio_test_usb4();

	KUNIT_ASSERT_EQ(test, apple_cio_test_set(ctx, &data), 0);
	data.state = TYPEC_THUNDERBOLT_SWITCH_OFF;
	KUNIT_EXPECT_EQ(test, apple_cio_test_set(ctx, &data), 0);
	KUNIT_EXPECT_EQ(test, ctx->stops, 1);
	KUNIT_EXPECT_EQ(test, ctx->acio.current_cable_info, 0U);
	KUNIT_EXPECT_EQ(test, apple_cio_test_set(ctx, &data), 0);
	KUNIT_EXPECT_EQ(test, ctx->stops, 1);
}

static void apple_cio_test_start_errno(struct kunit *test)
{
	struct apple_cio_test_ctx *ctx = test->priv;
	struct typec_thunderbolt_switch_data data = apple_cio_test_usb4();

	ctx->start_ret[0] = -EIO;
	KUNIT_EXPECT_EQ(test, apple_cio_test_set(ctx, &data), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->starts, 1);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	KUNIT_EXPECT_EQ(test, ctx->acio.current_cable_info, 0U);
}

static void apple_cio_test_retry_errno(struct kunit *test)
{
	struct apple_cio_test_ctx *ctx = test->priv;
	struct typec_thunderbolt_switch_data data = apple_cio_test_usb4();

	ctx->start_ret[0] = -ETIMEDOUT;
	ctx->start_ret[1] = -EIO;
	KUNIT_EXPECT_EQ(test, apple_cio_test_set(ctx, &data), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->starts, 2);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	KUNIT_EXPECT_EQ(test, ctx->acio.current_cable_info, 0U);
}

static void apple_cio_test_retry_bounded(struct kunit *test)
{
	struct apple_cio_test_ctx *ctx = test->priv;
	struct typec_thunderbolt_switch_data data = apple_cio_test_usb4();

	ctx->start_ret[0] = -ETIMEDOUT;
	ctx->start_ret[1] = -ETIMEDOUT;
	ctx->active = 1;
	KUNIT_EXPECT_EQ(test, apple_cio_test_set(ctx, &data), -ETIMEDOUT);
	KUNIT_EXPECT_EQ(test, ctx->starts, 2);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	KUNIT_EXPECT_EQ(test, ctx->stops, 0);
}

static void apple_cio_test_retry_success(struct kunit *test)
{
	struct apple_cio_test_ctx *ctx = test->priv;
	struct typec_thunderbolt_switch_data data = apple_cio_test_usb4();

	ctx->start_ret[0] = -ETIMEDOUT;
	KUNIT_EXPECT_EQ(test, apple_cio_test_set(ctx, &data), 0);
	KUNIT_EXPECT_EQ(test, ctx->starts, 2);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	KUNIT_EXPECT_NE(test, ctx->acio.current_cable_info, 0U);
}

static struct kunit_case apple_cio_transition_cases[] = {
	KUNIT_CASE(apple_cio_test_rejected_target),
	KUNIT_CASE(apple_cio_test_duplicate_active),
	KUNIT_CASE(apple_cio_test_off),
	KUNIT_CASE(apple_cio_test_start_errno),
	KUNIT_CASE(apple_cio_test_retry_errno),
	KUNIT_CASE(apple_cio_test_retry_bounded),
	KUNIT_CASE(apple_cio_test_retry_success),
	{}
};

static struct kunit_suite apple_cio_transition_suite = {
	.name = "apple-cio-transition",
	.init = apple_cio_test_init,
	.test_cases = apple_cio_transition_cases,
};

kunit_test_suite(apple_cio_transition_suite);
