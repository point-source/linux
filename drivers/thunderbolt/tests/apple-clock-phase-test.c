// SPDX-License-Identifier: GPL-2.0-only
/* Included by apple.c: actual initial phase ordering, no hardware access. */
#include <kunit/test.h>

struct apple_clock_phase_fixture {
	struct apple_nhi anhi;
	struct apple_cio acio;
	bool deferred;
	int arm_error, ack_result, clock_error;
	unsigned int order[8], count, calls, physical;
};

static bool apple_clock_phase_is_deferred(void)
{
	struct apple_clock_phase_fixture *f = kunit_get_current_test()->priv;

	return f->deferred;
}

static int apple_clock_phase_arm(struct apple_nhi *anhi, u64 cookie)
{
	struct kunit *test = kunit_get_current_test();
	struct apple_clock_phase_fixture *f = test->priv;
	const struct apple_dp_limits limits = { .rate = 8100, .lanes = 4 };

	KUNIT_EXPECT_PTR_EQ(test, anhi, &f->anhi);
	lockdep_assert_held(&anhi->tb->lock);
	f->order[f->count++] = 1;
	if (f->arm_error)
		return f->arm_error;
	return apple_dp_source_begin(&anhi->dp_source, cookie, limits);
}

static int apple_clock_phase_ack(struct apple_nhi *anhi, u64 cookie)
{
	struct kunit *test = kunit_get_current_test();
	struct apple_clock_phase_fixture *f = test->priv;

	KUNIT_EXPECT_PTR_EQ(test, anhi, &f->anhi);
	KUNIT_EXPECT_EQ(test, cookie, (u64)7);
	lockdep_assert_held(&anhi->tb->lock);
	KUNIT_EXPECT_TRUE(test, anhi->dp_source.armed);
	KUNIT_EXPECT_FALSE(test, anhi->dp_source.consumed);
	f->order[f->count++] = 2;
	return f->ack_result;
}

static int apple_clock_phase_provider(struct tb_nhi *nhi, u8 port, u64 cookie)
{
	struct kunit *test = kunit_get_current_test();
	struct apple_clock_phase_fixture *f = test->priv;
	struct apple_dp_source *source = &f->anhi.dp_source;
	const struct apple_dp_limits limits = { .rate = 8100, .lanes = 4 };
	int ret;

	KUNIT_EXPECT_PTR_EQ(test, nhi, &f->anhi.nhi);
	KUNIT_EXPECT_EQ(test, port, (u8)APPLE_DP_IN0_PORT);
	KUNIT_EXPECT_EQ(test, cookie, (u64)7);
	lockdep_assert_held(&f->anhi.tb->lock);
	f->order[f->count++] = 3;
	f->calls++;
	if (source->consumed)
		return source->clock_ready ? 0 : -EALREADY;
	ret = apple_dp_source_clock(source, cookie, limits);
	if (ret)
		return ret;
	f->physical++;
	if (f->clock_error)
		return f->clock_error;
	source->clock_ready = true;
	return 0;
}

static int apple_clock_phase_init(struct kunit *test)
{
	struct apple_clock_phase_fixture *f = kunit_kzalloc(test, sizeof(*f), GFP_KERNEL);
	struct tb *tb = kunit_kzalloc(test, sizeof(*tb), GFP_KERNEL);

	KUNIT_ASSERT_NOT_NULL(test, f);
	KUNIT_ASSERT_NOT_NULL(test, tb);
	test->priv = f;
	mutex_init(&tb->lock);
	f->anhi.tb = tb;
	f->anhi.acio = &f->acio;
	f->anhi.dp_source.cookie = 7;
	f->ack_result = 1;
	kunit_activate_static_stub(test, apple_dp_clock_deferred, apple_clock_phase_is_deferred);
	kunit_activate_static_stub(test, apple_dp_arm, apple_clock_phase_arm);
	kunit_activate_static_stub(test, apple_dp_ack_initial_hpd, apple_clock_phase_ack);
	kunit_activate_static_stub(test, apple_dp_source_clock_configure,
				   apple_clock_phase_provider);
	return 0;
}

static int apple_clock_phase_prepare(struct apple_clock_phase_fixture *f)
{
	guard(mutex)(&f->anhi.tb->lock);
	return apple_dp_initial_prepare(&f->anhi.nhi, APPLE_DP_IN0_PORT, 7);
}

static int apple_clock_phase_callback(struct apple_clock_phase_fixture *f)
{
	guard(mutex)(&f->anhi.tb->lock);
	return apple_dp_source_clock_configure(&f->anhi.nhi, APPLE_DP_IN0_PORT, 7);
}

static void apple_clock_phase_early(struct kunit *test)
{
	struct apple_clock_phase_fixture *f = test->priv;
	const unsigned int expected[] = { 1, 2, 3 };

	KUNIT_EXPECT_EQ(test, apple_clock_phase_prepare(f), 0);
	KUNIT_EXPECT_EQ(test, f->count, 3);
	KUNIT_EXPECT_MEMEQ(test, f->order, expected, sizeof(expected));
	KUNIT_EXPECT_TRUE(test, f->anhi.dp_source.clock_ready);
	KUNIT_EXPECT_EQ(test, f->physical, 1);
	/* The later zero-lane callback ensures readiness without replay. */
	KUNIT_EXPECT_EQ(test, apple_clock_phase_callback(f), 0);
	KUNIT_EXPECT_EQ(test, f->calls, 2);
	KUNIT_EXPECT_EQ(test, f->physical, 1);
}

static void apple_clock_phase_deferred(struct kunit *test)
{
	struct apple_clock_phase_fixture *f = test->priv;
	const unsigned int expected[] = { 1, 2 };

	f->deferred = true;
	KUNIT_EXPECT_EQ(test, apple_clock_phase_prepare(f), 0);
	KUNIT_EXPECT_EQ(test, f->count, 2);
	KUNIT_EXPECT_MEMEQ(test, f->order, expected, sizeof(expected));
	KUNIT_EXPECT_TRUE(test, f->anhi.dp_source.armed);
	KUNIT_EXPECT_FALSE(test, f->anhi.dp_source.consumed);
	KUNIT_EXPECT_FALSE(test, f->anhi.dp_source.clock_ready);
	KUNIT_EXPECT_EQ(test, f->physical, 0);
	KUNIT_EXPECT_EQ(test, apple_clock_phase_callback(f), 0);
	KUNIT_EXPECT_TRUE(test, f->anhi.dp_source.clock_ready);
	KUNIT_EXPECT_EQ(test, apple_clock_phase_callback(f), 0);
	KUNIT_EXPECT_EQ(test, f->calls, 2);
	KUNIT_EXPECT_EQ(test, f->physical, 1);
}

static void apple_clock_phase_preparation_error(struct kunit *test)
{
	struct apple_clock_phase_fixture *f = test->priv;

	f->arm_error = -EHOSTDOWN;
	KUNIT_EXPECT_EQ(test, apple_clock_phase_prepare(f), -EHOSTDOWN);
	KUNIT_EXPECT_EQ(test, f->count, 1);
	KUNIT_EXPECT_EQ(test, f->calls, 0);
	KUNIT_EXPECT_FALSE(test, f->anhi.dp_source.armed);
	f->arm_error = 0;
	f->ack_result = -EIO;
	KUNIT_EXPECT_EQ(test, apple_clock_phase_prepare(f), -EIO);
	KUNIT_EXPECT_EQ(test, f->count, 3);
	KUNIT_EXPECT_EQ(test, f->order[1], 1);
	KUNIT_EXPECT_EQ(test, f->order[2], 2);
	KUNIT_EXPECT_EQ(test, f->physical, 0);
	KUNIT_EXPECT_TRUE(test, f->anhi.dp_source.consumed);
	KUNIT_EXPECT_FALSE(test, f->anhi.dp_source.clock_ready);
	KUNIT_EXPECT_EQ(test, apple_clock_phase_callback(f), -EALREADY);
	KUNIT_EXPECT_EQ(test, f->physical, 0);
}

static void apple_clock_phase_early_clock_error(struct kunit *test)
{
	struct apple_clock_phase_fixture *f = test->priv;

	f->clock_error = -EIO;
	KUNIT_EXPECT_EQ(test, apple_clock_phase_prepare(f), -EIO);
	KUNIT_EXPECT_EQ(test, f->physical, 1);
	KUNIT_EXPECT_TRUE(test, f->anhi.dp_source.consumed);
	KUNIT_EXPECT_FALSE(test, f->anhi.dp_source.clock_ready);
	f->clock_error = 0;
	KUNIT_EXPECT_EQ(test, apple_clock_phase_callback(f), -EALREADY);
	KUNIT_EXPECT_EQ(test, f->physical, 1);
}

static void apple_clock_phase_deferred_clock_error(struct kunit *test)
{
	struct apple_clock_phase_fixture *f = test->priv;

	f->deferred = true;
	f->clock_error = -EIO;
	KUNIT_EXPECT_EQ(test, apple_clock_phase_prepare(f), 0);
	KUNIT_EXPECT_EQ(test, f->physical, 0);
	KUNIT_EXPECT_EQ(test, apple_clock_phase_callback(f), -EIO);
	KUNIT_EXPECT_TRUE(test, f->anhi.dp_source.consumed);
	KUNIT_EXPECT_FALSE(test, f->anhi.dp_source.clock_ready);
	f->clock_error = 0;
	KUNIT_EXPECT_EQ(test, apple_clock_phase_callback(f), -EALREADY);
	KUNIT_EXPECT_EQ(test, f->physical, 1);
}

static struct kunit_case apple_clock_phase_cases[] = {
	KUNIT_CASE(apple_clock_phase_early),
	KUNIT_CASE(apple_clock_phase_deferred),
	KUNIT_CASE(apple_clock_phase_preparation_error),
	KUNIT_CASE(apple_clock_phase_early_clock_error),
	KUNIT_CASE(apple_clock_phase_deferred_clock_error),
	{}
};

static struct kunit_suite apple_clock_phase_suite = {
	.name = "apple-dp-clock-phase",
	.init = apple_clock_phase_init,
	.test_cases = apple_clock_phase_cases,
};

kunit_test_suite(apple_clock_phase_suite);
