// SPDX-License-Identifier: GPL-2.0-or-later
/* Pure Rust actual-wire-container fixtures; no host or physical device. */
#include <kunit/test.h>
#include "../dcp_rs_ffi.h"

static void producer_accepted_visible(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(0), 0);
}

static void producer_noop_preserves_initialization(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(1), 0);
}

static void producer_failed_submit_preserves_initialization(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(2), 0);
}

static void producer_already_initialized_retained(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(3), 0);
}

static void producer_color_only_initialization(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(4), 0);
}

static void producer_background_only_initialization(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(5), 0);
}

static void producer_encoded_visible_count(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(6), 0);
}

static void producer_clear_before_copy(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(7), 0);
}

static void producer_clear_after_copy(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(8), 0);
}

static void producer_diagnostic_sequence_independent(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(9), 0);
}

static void producer_actual_response_bounds(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, dcp_rs_flush_init_test(10), 0);
}

static struct kunit_case producer_cases[] = {
	KUNIT_CASE(producer_accepted_visible),
	KUNIT_CASE(producer_noop_preserves_initialization),
	KUNIT_CASE(producer_failed_submit_preserves_initialization),
	KUNIT_CASE(producer_already_initialized_retained),
	KUNIT_CASE(producer_color_only_initialization),
	KUNIT_CASE(producer_background_only_initialization),
	KUNIT_CASE(producer_encoded_visible_count),
	KUNIT_CASE(producer_clear_before_copy),
	KUNIT_CASE(producer_clear_after_copy),
	KUNIT_CASE(producer_diagnostic_sequence_independent),
	KUNIT_CASE(producer_actual_response_bounds),
	{}
};

static struct kunit_suite producer_suite = {
	.name = "apple-dcp-producer",
	.test_cases = producer_cases,
};
kunit_test_suite(producer_suite);
