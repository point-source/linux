// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Type-C assignment and shared-output accounting without a PHY or firmware. */

#include <kunit/device.h>
#include <kunit/test.h>
#include <kunit/static_stub.h>

#include "../afk.h"

static void check_lane_request(struct kunit *test, struct dptx_port *port,
			       u64 lanes, bool accept)
{
	__le64 data[4] = { [2] = cpu_to_le64(lanes) };
	__le64 reply[4] = {};
	u64 active = accept ? lanes : 0;
	int ret;

	reinit_completion(&port->linkcfg_completion);
	ret = dptxport_call(port->service, 0, DPTX_APCALL_SET_ACTIVE_LANE_COUNT,
			    data, sizeof(data), reply, sizeof(reply));
	KUNIT_ASSERT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, le64_to_cpu(reply[0]), !accept);
	KUNIT_EXPECT_EQ(test, le64_to_cpu(reply[2]), active);
	KUNIT_EXPECT_EQ(test, port->active_link.lanes, active);
	KUNIT_EXPECT_EQ(test, completion_done(&port->linkcfg_completion), !!active);
}

/* This suite supplies a prepared source; watch/provider lifetime is separate. */
static int typec_clock_prepare(struct apple_epic_service *service, u64 claim)
{
	return 0;
}

static int typec_clock_valid(struct apple_epic_service *service, u64 claim, u32 rate)
{
	return 0;
}

static bool typec_clock_current(struct apple_epic_service *service, u64 claim)
{
	struct apple_dcp *dcp = service->ep->dcp;

	lockdep_assert_held(&dcp->link_lock);
	return claim && claim == dcp->tunnel_cookie &&
	       dcp->tunnel_service == service && dcp->tunnel_port == service->cookie;
}

static void dcp_typec_lanes(struct kunit *test)
{
	struct apple_floating_dp floating = {};
	struct apple_fixed_dp fixed = {};
	struct apple_dcp_afkep *ep;
	struct dptx_port *port;
	struct apple_dcp *dcp;

	kunit_activate_static_stub(test, dptxep_tunnel_clock_prepare, typec_clock_prepare);
	kunit_activate_static_stub(test, dptxep_tunnel_clock_valid, typec_clock_valid);
	kunit_activate_static_stub(test, dptxep_tunnel_clock_current, typec_clock_current);

	dcp = kunit_kzalloc(test, sizeof(*dcp), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, dcp);
	dcp->dev = kunit_device_register(test, "typec");
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dcp->dev);
	spin_lock_init(&dcp->link_lock);
	ep = kunit_kzalloc(test, sizeof(*ep), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, ep);
	ep->dcp = dcp;
	port = &dcp->dptxport[0];
	port->service = &ep->services[0];
	port->service->ep = ep;
	port->service->cookie = port;
	init_completion(&port->linkcfg_completion);

	dcp->fixed_dp = &fixed;
	port->lane_count = 2;
	check_lane_request(test, port, 4, false);
	check_lane_request(test, port, 2, true);

	dcp->fixed_dp = NULL;
	dcp->floating_port = &floating;
	check_lane_request(test, port, 4, false);
	check_lane_request(test, port, 2, true);
	check_lane_request(test, port, 0, true);
	port->lane_count = 4;
	check_lane_request(test, port, 4, true);

	/* A wide cached assignment must not raise the tunnel limit. */
	dcp->floating_port = NULL;
	dcp->tunnel_cookie = 1;
	dcp->tunnel_service = port->service;
	dcp->tunnel_port = port;
	dcp->tunnel_limit.lanes = 2;
	check_lane_request(test, port, 4, false);
	check_lane_request(test, port, 2, true);
}

static void dcp_typec_shared_slot(struct kunit *test)
{
	struct apple_floating_dp port = {};
	struct platform_device *shared;
	struct apple_dcp *dcp, *other;
	struct apple_epic_service *service;
	unsigned int base;

	dcp = kunit_kzalloc(test, sizeof(*dcp), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, dcp);
	other = kunit_kzalloc(test, sizeof(*other), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, other);
	shared = kunit_kzalloc(test, sizeof(*shared), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, shared);
	service = kunit_kzalloc(test, sizeof(*service), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, service);
	platform_set_drvdata(shared, dcp);
	port.shared_engines = &shared;
	port.num_shared_engines = 1;

	/* Never add a test output to the live list or change another port. */
	guard(mutex)(&display_lifecycle_lock);
	base = floating_count_active_locked(&port);
	port.max_active_displays = base + 1;
	dcp->tunnel_pending = 1;
	KUNIT_EXPECT_FALSE(test, floating_dp_full_locked(&port, NULL));
	dcp->tunnel_service = service;
	KUNIT_EXPECT_TRUE(test, floating_dp_full_locked(&port, NULL));
	KUNIT_EXPECT_TRUE(test, floating_dp_full_locked(&port, dcp));
	KUNIT_EXPECT_FALSE(test, floating_dp_full_locked(&port, other));

	dcp->dptxport[0].connected = true;
	KUNIT_EXPECT_EQ(test, floating_count_active_locked(&port), base + 1);
	dcp->tunnel_service = NULL;
	KUNIT_EXPECT_TRUE(test, floating_dp_full_locked(&port, dcp));
	port.max_active_displays = 0;
	KUNIT_EXPECT_FALSE(test, floating_dp_full_locked(&port, dcp));
	dcp->dptxport[0].connected = false;
	KUNIT_EXPECT_EQ(test, floating_count_active_locked(&port), base);
}

static struct kunit_case typec_cases[] = {
	KUNIT_CASE(dcp_typec_lanes),
	KUNIT_CASE(dcp_typec_shared_slot),
	{}
};

static struct kunit_suite typec_suite = {
	.name = "apple-dcp-typec",
	.test_cases = typec_cases,
};

kunit_test_suite(typec_suite);
