// SPDX-License-Identifier: GPL-2.0
/*
 * KUnit tests
 *
 * Copyright (C) 2020, Intel Corporation
 * Author: Mika Westerberg <mika.westerberg@linux.intel.com>
 */

#include <kunit/test.h>
#include <kunit/static_stub.h>
#include <linux/idr.h>
#include <linux/pm_runtime.h>

#include "apple-dp-source.h"
#include "nhi.h"
#include "tb.h"
#include "tunnel.h"

static int __ida_init(struct kunit_resource *res, void *context)
{
	struct ida *ida = context;

	ida_init(ida);
	res->data = ida;
	return 0;
}

static void __ida_destroy(struct kunit_resource *res)
{
	struct ida *ida = res->data;

	ida_destroy(ida);
}

static void kunit_ida_init(struct kunit *test, struct ida *ida)
{
	kunit_alloc_resource(test, __ida_init, __ida_destroy, GFP_KERNEL, ida);
}

static void tb_test_device_release(struct device *dev)
{
	/* The memory is owned by KUnit, nothing to do here */
}

static void tb_test_device_put(void *data)
{
	put_device(data);
}

static struct tb_switch *alloc_switch(struct kunit *test, u64 route,
				      u8 upstream_port, u8 max_port_number)
{
	struct tb_switch *sw;
	size_t size;
	int i;

	sw = kunit_kzalloc(test, sizeof(*sw), GFP_KERNEL);
	if (!sw)
		return NULL;

	/*
	 * HopID allocations take a reference to their routers and those devices
	 * have to be initialized for that to work.
	 */
	sw->dev.release = tb_test_device_release;
	device_initialize(&sw->dev);
	if (kunit_add_action_or_reset(test, tb_test_device_put, &sw->dev))
		return NULL;

	sw->config.upstream_port_number = upstream_port;
	sw->config.depth = tb_route_length(route);
	sw->config.route_hi = upper_32_bits(route);
	sw->config.route_lo = lower_32_bits(route);
	sw->config.enabled = 0;
	sw->config.max_port_number = max_port_number;

	size = (sw->config.max_port_number + 1) * sizeof(*sw->ports);
	sw->ports = kunit_kzalloc(test, size, GFP_KERNEL);
	if (!sw->ports)
		return NULL;

	for (i = 0; i <= sw->config.max_port_number; i++) {
		sw->ports[i].sw = sw;
		sw->ports[i].port = i;
		sw->ports[i].config.port_number = i;
		if (i) {
			kunit_ida_init(test, &sw->ports[i].in_hopids);
			kunit_ida_init(test, &sw->ports[i].out_hopids);
		}
	}

	return sw;
}

static struct tb_switch *alloc_host(struct kunit *test)
{
	struct tb_switch *sw;

	sw = alloc_switch(test, 0, 7, 13);
	if (!sw)
		return NULL;

	sw->config.vendor_id = 0x8086;
	sw->config.device_id = 0x9a1b;

	sw->ports[0].config.type = TB_TYPE_PORT;
	sw->ports[0].config.max_in_hop_id = 7;
	sw->ports[0].config.max_out_hop_id = 7;

	sw->ports[1].config.type = TB_TYPE_PORT;
	sw->ports[1].config.max_in_hop_id = 19;
	sw->ports[1].config.max_out_hop_id = 19;
	sw->ports[1].total_credits = 60;
	sw->ports[1].ctl_credits = 2;
	sw->ports[1].dual_link_port = &sw->ports[2];

	sw->ports[2].config.type = TB_TYPE_PORT;
	sw->ports[2].config.max_in_hop_id = 19;
	sw->ports[2].config.max_out_hop_id = 19;
	sw->ports[2].total_credits = 60;
	sw->ports[2].ctl_credits = 2;
	sw->ports[2].dual_link_port = &sw->ports[1];
	sw->ports[2].link_nr = 1;

	sw->ports[3].config.type = TB_TYPE_PORT;
	sw->ports[3].config.max_in_hop_id = 19;
	sw->ports[3].config.max_out_hop_id = 19;
	sw->ports[3].total_credits = 60;
	sw->ports[3].ctl_credits = 2;
	sw->ports[3].dual_link_port = &sw->ports[4];

	sw->ports[4].config.type = TB_TYPE_PORT;
	sw->ports[4].config.max_in_hop_id = 19;
	sw->ports[4].config.max_out_hop_id = 19;
	sw->ports[4].total_credits = 60;
	sw->ports[4].ctl_credits = 2;
	sw->ports[4].dual_link_port = &sw->ports[3];
	sw->ports[4].link_nr = 1;

	sw->ports[5].config.type = TB_TYPE_DP_HDMI_IN;
	sw->ports[5].config.max_in_hop_id = 9;
	sw->ports[5].config.max_out_hop_id = 9;
	sw->ports[5].cap_adap = -1;

	sw->ports[6].config.type = TB_TYPE_DP_HDMI_IN;
	sw->ports[6].config.max_in_hop_id = 9;
	sw->ports[6].config.max_out_hop_id = 9;
	sw->ports[6].cap_adap = -1;

	sw->ports[7].config.type = TB_TYPE_NHI;
	sw->ports[7].config.max_in_hop_id = 11;
	sw->ports[7].config.max_out_hop_id = 11;
	sw->ports[7].config.nfc_credits = 0x41800000;

	sw->ports[8].config.type = TB_TYPE_PCIE_DOWN;
	sw->ports[8].config.max_in_hop_id = 8;
	sw->ports[8].config.max_out_hop_id = 8;

	sw->ports[9].config.type = TB_TYPE_PCIE_DOWN;
	sw->ports[9].config.max_in_hop_id = 8;
	sw->ports[9].config.max_out_hop_id = 8;

	sw->ports[10].disabled = true;
	sw->ports[11].disabled = true;

	sw->ports[12].config.type = TB_TYPE_USB3_DOWN;
	sw->ports[12].config.max_in_hop_id = 8;
	sw->ports[12].config.max_out_hop_id = 8;

	sw->ports[13].config.type = TB_TYPE_USB3_DOWN;
	sw->ports[13].config.max_in_hop_id = 8;
	sw->ports[13].config.max_out_hop_id = 8;

	return sw;
}

static struct tb_switch *alloc_host_usb4(struct kunit *test)
{
	struct tb_switch *sw;

	sw = alloc_host(test);
	if (!sw)
		return NULL;

	sw->generation = 4;
	sw->credit_allocation = true;
	sw->max_usb3_credits = 32;
	sw->min_dp_aux_credits = 1;
	sw->min_dp_main_credits = 0;
	sw->max_pcie_credits = 64;
	sw->max_dma_credits = 14;

	return sw;
}

static struct tb_switch *alloc_host_br(struct kunit *test)
{
	struct tb_switch *sw;

	sw = alloc_host_usb4(test);
	if (!sw)
		return NULL;

	sw->ports[10].config.type = TB_TYPE_DP_HDMI_IN;
	sw->ports[10].config.max_in_hop_id = 9;
	sw->ports[10].config.max_out_hop_id = 9;
	sw->ports[10].cap_adap = -1;
	sw->ports[10].disabled = false;

	return sw;
}

static struct tb_switch *alloc_dev_default(struct kunit *test,
					   struct tb_switch *parent,
					   u64 route, bool bonded)
{
	struct tb_port *port, *upstream_port;
	struct tb_switch *sw;

	sw = alloc_switch(test, route, 1, 19);
	if (!sw)
		return NULL;

	sw->config.vendor_id = 0x8086;
	sw->config.device_id = 0x15ef;

	sw->ports[0].config.type = TB_TYPE_PORT;
	sw->ports[0].config.max_in_hop_id = 8;
	sw->ports[0].config.max_out_hop_id = 8;

	sw->ports[1].config.type = TB_TYPE_PORT;
	sw->ports[1].config.max_in_hop_id = 19;
	sw->ports[1].config.max_out_hop_id = 19;
	sw->ports[1].total_credits = 60;
	sw->ports[1].ctl_credits = 2;
	sw->ports[1].dual_link_port = &sw->ports[2];

	sw->ports[2].config.type = TB_TYPE_PORT;
	sw->ports[2].config.max_in_hop_id = 19;
	sw->ports[2].config.max_out_hop_id = 19;
	sw->ports[2].total_credits = 60;
	sw->ports[2].ctl_credits = 2;
	sw->ports[2].dual_link_port = &sw->ports[1];
	sw->ports[2].link_nr = 1;

	sw->ports[3].config.type = TB_TYPE_PORT;
	sw->ports[3].config.max_in_hop_id = 19;
	sw->ports[3].config.max_out_hop_id = 19;
	sw->ports[3].total_credits = 60;
	sw->ports[3].ctl_credits = 2;
	sw->ports[3].dual_link_port = &sw->ports[4];

	sw->ports[4].config.type = TB_TYPE_PORT;
	sw->ports[4].config.max_in_hop_id = 19;
	sw->ports[4].config.max_out_hop_id = 19;
	sw->ports[4].total_credits = 60;
	sw->ports[4].ctl_credits = 2;
	sw->ports[4].dual_link_port = &sw->ports[3];
	sw->ports[4].link_nr = 1;

	sw->ports[5].config.type = TB_TYPE_PORT;
	sw->ports[5].config.max_in_hop_id = 19;
	sw->ports[5].config.max_out_hop_id = 19;
	sw->ports[5].total_credits = 60;
	sw->ports[5].ctl_credits = 2;
	sw->ports[5].dual_link_port = &sw->ports[6];

	sw->ports[6].config.type = TB_TYPE_PORT;
	sw->ports[6].config.max_in_hop_id = 19;
	sw->ports[6].config.max_out_hop_id = 19;
	sw->ports[6].total_credits = 60;
	sw->ports[6].ctl_credits = 2;
	sw->ports[6].dual_link_port = &sw->ports[5];
	sw->ports[6].link_nr = 1;

	sw->ports[7].config.type = TB_TYPE_PORT;
	sw->ports[7].config.max_in_hop_id = 19;
	sw->ports[7].config.max_out_hop_id = 19;
	sw->ports[7].total_credits = 60;
	sw->ports[7].ctl_credits = 2;
	sw->ports[7].dual_link_port = &sw->ports[8];

	sw->ports[8].config.type = TB_TYPE_PORT;
	sw->ports[8].config.max_in_hop_id = 19;
	sw->ports[8].config.max_out_hop_id = 19;
	sw->ports[8].total_credits = 60;
	sw->ports[8].ctl_credits = 2;
	sw->ports[8].dual_link_port = &sw->ports[7];
	sw->ports[8].link_nr = 1;

	sw->ports[9].config.type = TB_TYPE_PCIE_UP;
	sw->ports[9].config.max_in_hop_id = 8;
	sw->ports[9].config.max_out_hop_id = 8;

	sw->ports[10].config.type = TB_TYPE_PCIE_DOWN;
	sw->ports[10].config.max_in_hop_id = 8;
	sw->ports[10].config.max_out_hop_id = 8;

	sw->ports[11].config.type = TB_TYPE_PCIE_DOWN;
	sw->ports[11].config.max_in_hop_id = 8;
	sw->ports[11].config.max_out_hop_id = 8;

	sw->ports[12].config.type = TB_TYPE_PCIE_DOWN;
	sw->ports[12].config.max_in_hop_id = 8;
	sw->ports[12].config.max_out_hop_id = 8;

	sw->ports[13].config.type = TB_TYPE_DP_HDMI_OUT;
	sw->ports[13].config.max_in_hop_id = 9;
	sw->ports[13].config.max_out_hop_id = 9;
	sw->ports[13].cap_adap = -1;

	sw->ports[14].config.type = TB_TYPE_DP_HDMI_OUT;
	sw->ports[14].config.max_in_hop_id = 9;
	sw->ports[14].config.max_out_hop_id = 9;
	sw->ports[14].cap_adap = -1;

	sw->ports[15].disabled = true;

	sw->ports[16].config.type = TB_TYPE_USB3_UP;
	sw->ports[16].config.max_in_hop_id = 8;
	sw->ports[16].config.max_out_hop_id = 8;

	sw->ports[17].config.type = TB_TYPE_USB3_DOWN;
	sw->ports[17].config.max_in_hop_id = 8;
	sw->ports[17].config.max_out_hop_id = 8;

	sw->ports[18].config.type = TB_TYPE_USB3_DOWN;
	sw->ports[18].config.max_in_hop_id = 8;
	sw->ports[18].config.max_out_hop_id = 8;

	sw->ports[19].config.type = TB_TYPE_USB3_DOWN;
	sw->ports[19].config.max_in_hop_id = 8;
	sw->ports[19].config.max_out_hop_id = 8;

	if (!parent)
		return sw;

	/* Link them */
	upstream_port = tb_upstream_port(sw);
	port = tb_port_at(route, parent);
	port->remote = upstream_port;
	upstream_port->remote = port;
	if (port->dual_link_port && upstream_port->dual_link_port) {
		port->dual_link_port->remote = upstream_port->dual_link_port;
		upstream_port->dual_link_port->remote = port->dual_link_port;

		if (bonded) {
			/* Bonding is used */
			port->bonded = true;
			port->total_credits *= 2;
			port->dual_link_port->bonded = true;
			port->dual_link_port->total_credits = 0;
			upstream_port->bonded = true;
			upstream_port->total_credits *= 2;
			upstream_port->dual_link_port->bonded = true;
			upstream_port->dual_link_port->total_credits = 0;
		}
	}

	return sw;
}

static struct tb_switch *alloc_dev_with_dpin(struct kunit *test,
					     struct tb_switch *parent,
					     u64 route, bool bonded)
{
	struct tb_switch *sw;

	sw = alloc_dev_default(test, parent, route, bonded);
	if (!sw)
		return NULL;

	sw->ports[13].config.type = TB_TYPE_DP_HDMI_IN;
	sw->ports[13].config.max_in_hop_id = 9;
	sw->ports[13].config.max_out_hop_id = 9;

	sw->ports[14].config.type = TB_TYPE_DP_HDMI_IN;
	sw->ports[14].config.max_in_hop_id = 9;
	sw->ports[14].config.max_out_hop_id = 9;

	return sw;
}

static struct tb_switch *alloc_dev_without_dp(struct kunit *test,
					      struct tb_switch *parent,
					      u64 route, bool bonded)
{
	struct tb_switch *sw;
	int i;

	sw = alloc_dev_default(test, parent, route, bonded);
	if (!sw)
		return NULL;
	/*
	 * Device with:
	 * 2x USB4 Adapters (adapters 1,2 and 3,4),
	 * 1x PCIe Upstream (adapter 9),
	 * 1x PCIe Downstream (adapter 10),
	 * 1x USB3 Upstream (adapter 16),
	 * 1x USB3 Downstream (adapter 17)
	 */
	for (i = 5; i <= 8; i++)
		sw->ports[i].disabled = true;

	for (i = 11; i <= 14; i++)
		sw->ports[i].disabled = true;

	sw->ports[13].cap_adap = 0;
	sw->ports[14].cap_adap = 0;

	for (i = 18; i <= 19; i++)
		sw->ports[i].disabled = true;

	sw->generation = 4;
	sw->credit_allocation = true;
	sw->max_usb3_credits = 109;
	sw->min_dp_aux_credits = 0;
	sw->min_dp_main_credits = 0;
	sw->max_pcie_credits = 30;
	sw->max_dma_credits = 1;

	return sw;
}

static struct tb_switch *alloc_dev_usb4(struct kunit *test,
					struct tb_switch *parent,
					u64 route, bool bonded)
{
	struct tb_switch *sw;

	sw = alloc_dev_default(test, parent, route, bonded);
	if (!sw)
		return NULL;

	sw->generation = 4;
	sw->credit_allocation = true;
	sw->max_usb3_credits = 14;
	sw->min_dp_aux_credits = 1;
	sw->min_dp_main_credits = 18;
	sw->max_pcie_credits = 32;
	sw->max_dma_credits = 14;

	return sw;
}

static void tb_test_path_basic(struct kunit *test)
{
	struct tb_port *src_port, *dst_port, *p;
	struct tb_switch *host;

	host = alloc_host(test);

	src_port = &host->ports[5];
	dst_port = src_port;

	p = tb_next_port_on_path(src_port, dst_port, NULL);
	KUNIT_EXPECT_PTR_EQ(test, p, dst_port);

	p = tb_next_port_on_path(src_port, dst_port, p);
	KUNIT_EXPECT_TRUE(test, !p);
}

static void tb_test_path_not_connected_walk(struct kunit *test)
{
	struct tb_port *src_port, *dst_port, *p;
	struct tb_switch *host, *dev;

	host = alloc_host(test);
	/* No connection between host and dev */
	dev = alloc_dev_default(test, NULL, 3, true);

	src_port = &host->ports[12];
	dst_port = &dev->ports[16];

	p = tb_next_port_on_path(src_port, dst_port, NULL);
	KUNIT_EXPECT_PTR_EQ(test, p, src_port);

	p = tb_next_port_on_path(src_port, dst_port, p);
	KUNIT_EXPECT_PTR_EQ(test, p, &host->ports[3]);

	p = tb_next_port_on_path(src_port, dst_port, p);
	KUNIT_EXPECT_TRUE(test, !p);

	/* Other direction */

	p = tb_next_port_on_path(dst_port, src_port, NULL);
	KUNIT_EXPECT_PTR_EQ(test, p, dst_port);

	p = tb_next_port_on_path(dst_port, src_port, p);
	KUNIT_EXPECT_PTR_EQ(test, p, &dev->ports[1]);

	p = tb_next_port_on_path(dst_port, src_port, p);
	KUNIT_EXPECT_TRUE(test, !p);
}

struct port_expectation {
	u64 route;
	u8 port;
	enum tb_port_type type;
};

static void tb_test_path_single_hop_walk(struct kunit *test)
{
	/*
	 * Walks from Host PCIe downstream port to Device #1 PCIe
	 * upstream port.
	 *
	 *   [Host]
	 *   1 |
	 *   1 |
	 *  [Device]
	 */
	static const struct port_expectation test_data[] = {
		{ .route = 0x0, .port = 8, .type = TB_TYPE_PCIE_DOWN },
		{ .route = 0x0, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x1, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x1, .port = 9, .type = TB_TYPE_PCIE_UP },
	};
	struct tb_port *src_port, *dst_port, *p;
	struct tb_switch *host, *dev;
	int i;

	host = alloc_host(test);
	dev = alloc_dev_default(test, host, 1, true);

	src_port = &host->ports[8];
	dst_port = &dev->ports[9];

	/* Walk both directions */

	i = 0;
	tb_for_each_port_on_path(src_port, dst_port, p) {
		KUNIT_EXPECT_TRUE(test, i < ARRAY_SIZE(test_data));
		KUNIT_EXPECT_EQ(test, tb_route(p->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, p->port, test_data[i].port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)p->config.type,
				test_data[i].type);
		i++;
	}

	KUNIT_EXPECT_EQ(test, i, ARRAY_SIZE(test_data));

	i = ARRAY_SIZE(test_data) - 1;
	tb_for_each_port_on_path(dst_port, src_port, p) {
		KUNIT_EXPECT_TRUE(test, i < ARRAY_SIZE(test_data));
		KUNIT_EXPECT_EQ(test, tb_route(p->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, p->port, test_data[i].port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)p->config.type,
				test_data[i].type);
		i--;
	}

	KUNIT_EXPECT_EQ(test, i, -1);
}

static void tb_test_path_daisy_chain_walk(struct kunit *test)
{
	/*
	 * Walks from Host DP IN to Device #2 DP OUT.
	 *
	 *           [Host]
	 *            1 |
	 *            1 |
	 *         [Device #1]
	 *       3 /
	 *      1 /
	 * [Device #2]
	 */
	static const struct port_expectation test_data[] = {
		{ .route = 0x0, .port = 5, .type = TB_TYPE_DP_HDMI_IN },
		{ .route = 0x0, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x1, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x1, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x301, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x301, .port = 13, .type = TB_TYPE_DP_HDMI_OUT },
	};
	struct tb_port *src_port, *dst_port, *p;
	struct tb_switch *host, *dev1, *dev2;
	int i;

	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	dev2 = alloc_dev_default(test, dev1, 0x301, true);

	src_port = &host->ports[5];
	dst_port = &dev2->ports[13];

	/* Walk both directions */

	i = 0;
	tb_for_each_port_on_path(src_port, dst_port, p) {
		KUNIT_EXPECT_TRUE(test, i < ARRAY_SIZE(test_data));
		KUNIT_EXPECT_EQ(test, tb_route(p->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, p->port, test_data[i].port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)p->config.type,
				test_data[i].type);
		i++;
	}

	KUNIT_EXPECT_EQ(test, i, ARRAY_SIZE(test_data));

	i = ARRAY_SIZE(test_data) - 1;
	tb_for_each_port_on_path(dst_port, src_port, p) {
		KUNIT_EXPECT_TRUE(test, i < ARRAY_SIZE(test_data));
		KUNIT_EXPECT_EQ(test, tb_route(p->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, p->port, test_data[i].port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)p->config.type,
				test_data[i].type);
		i--;
	}

	KUNIT_EXPECT_EQ(test, i, -1);
}

static void tb_test_path_simple_tree_walk(struct kunit *test)
{
	/*
	 * Walks from Host DP IN to Device #3 DP OUT.
	 *
	 *           [Host]
	 *            1 |
	 *            1 |
	 *         [Device #1]
	 *       3 /   | 5  \ 7
	 *      1 /    |     \ 1
	 * [Device #2] |    [Device #4]
	 *             | 1
	 *         [Device #3]
	 */
	static const struct port_expectation test_data[] = {
		{ .route = 0x0, .port = 5, .type = TB_TYPE_DP_HDMI_IN },
		{ .route = 0x0, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x1, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x1, .port = 5, .type = TB_TYPE_PORT },
		{ .route = 0x501, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x501, .port = 13, .type = TB_TYPE_DP_HDMI_OUT },
	};
	struct tb_port *src_port, *dst_port, *p;
	struct tb_switch *host, *dev1, *dev3;
	int i;

	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	alloc_dev_default(test, dev1, 0x301, true);
	dev3 = alloc_dev_default(test, dev1, 0x501, true);
	alloc_dev_default(test, dev1, 0x701, true);

	src_port = &host->ports[5];
	dst_port = &dev3->ports[13];

	/* Walk both directions */

	i = 0;
	tb_for_each_port_on_path(src_port, dst_port, p) {
		KUNIT_EXPECT_TRUE(test, i < ARRAY_SIZE(test_data));
		KUNIT_EXPECT_EQ(test, tb_route(p->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, p->port, test_data[i].port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)p->config.type,
				test_data[i].type);
		i++;
	}

	KUNIT_EXPECT_EQ(test, i, ARRAY_SIZE(test_data));

	i = ARRAY_SIZE(test_data) - 1;
	tb_for_each_port_on_path(dst_port, src_port, p) {
		KUNIT_EXPECT_TRUE(test, i < ARRAY_SIZE(test_data));
		KUNIT_EXPECT_EQ(test, tb_route(p->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, p->port, test_data[i].port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)p->config.type,
				test_data[i].type);
		i--;
	}

	KUNIT_EXPECT_EQ(test, i, -1);
}

static void tb_test_path_complex_tree_walk(struct kunit *test)
{
	/*
	 * Walks from Device #3 DP IN to Device #9 DP OUT.
	 *
	 *           [Host]
	 *            1 |
	 *            1 |
	 *         [Device #1]
	 *       3 /   | 5  \ 7
	 *      1 /    |     \ 1
	 * [Device #2] |    [Device #5]
	 *    5 |      | 1         \ 7
	 *    1 |  [Device #4]      \ 1
	 * [Device #3]             [Device #6]
	 *                       3 /
	 *                      1 /
	 *                    [Device #7]
	 *                  3 /      | 5
	 *                 1 /       |
	 *               [Device #8] | 1
	 *                       [Device #9]
	 */
	static const struct port_expectation test_data[] = {
		{ .route = 0x50301, .port = 13, .type = TB_TYPE_DP_HDMI_IN },
		{ .route = 0x50301, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x301, .port = 5, .type = TB_TYPE_PORT },
		{ .route = 0x301, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x1, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x1, .port = 7, .type = TB_TYPE_PORT },
		{ .route = 0x701, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x701, .port = 7, .type = TB_TYPE_PORT },
		{ .route = 0x70701, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x70701, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x3070701, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x3070701, .port = 5, .type = TB_TYPE_PORT },
		{ .route = 0x503070701, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x503070701, .port = 14, .type = TB_TYPE_DP_HDMI_OUT },
	};
	struct tb_switch *host, *dev1, *dev2, *dev3, *dev5, *dev6, *dev7, *dev9;
	struct tb_port *src_port, *dst_port, *p;
	int i;

	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	dev2 = alloc_dev_default(test, dev1, 0x301, true);
	dev3 = alloc_dev_with_dpin(test, dev2, 0x50301, true);
	alloc_dev_default(test, dev1, 0x501, true);
	dev5 = alloc_dev_default(test, dev1, 0x701, true);
	dev6 = alloc_dev_default(test, dev5, 0x70701, true);
	dev7 = alloc_dev_default(test, dev6, 0x3070701, true);
	alloc_dev_default(test, dev7, 0x303070701, true);
	dev9 = alloc_dev_default(test, dev7, 0x503070701, true);

	src_port = &dev3->ports[13];
	dst_port = &dev9->ports[14];

	/* Walk both directions */

	i = 0;
	tb_for_each_port_on_path(src_port, dst_port, p) {
		KUNIT_EXPECT_TRUE(test, i < ARRAY_SIZE(test_data));
		KUNIT_EXPECT_EQ(test, tb_route(p->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, p->port, test_data[i].port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)p->config.type,
				test_data[i].type);
		i++;
	}

	KUNIT_EXPECT_EQ(test, i, ARRAY_SIZE(test_data));

	i = ARRAY_SIZE(test_data) - 1;
	tb_for_each_port_on_path(dst_port, src_port, p) {
		KUNIT_EXPECT_TRUE(test, i < ARRAY_SIZE(test_data));
		KUNIT_EXPECT_EQ(test, tb_route(p->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, p->port, test_data[i].port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)p->config.type,
				test_data[i].type);
		i--;
	}

	KUNIT_EXPECT_EQ(test, i, -1);
}

static void tb_test_path_max_length_walk(struct kunit *test)
{
	struct tb_switch *host, *dev1, *dev2, *dev3, *dev4, *dev5, *dev6;
	struct tb_switch *dev7, *dev8, *dev9, *dev10, *dev11, *dev12;
	struct tb_port *src_port, *dst_port, *p;
	int i;

	/*
	 * Walks from Device #6 DP IN to Device #12 DP OUT.
	 *
	 *          [Host]
	 *         1 /  \ 3
	 *        1 /    \ 1
	 * [Device #1]   [Device #7]
	 *     3 |           | 3
	 *     1 |           | 1
	 * [Device #2]   [Device #8]
	 *     3 |           | 3
	 *     1 |           | 1
	 * [Device #3]   [Device #9]
	 *     3 |           | 3
	 *     1 |           | 1
	 * [Device #4]   [Device #10]
	 *     3 |           | 3
	 *     1 |           | 1
	 * [Device #5]   [Device #11]
	 *     3 |           | 3
	 *     1 |           | 1
	 * [Device #6]   [Device #12]
	 */
	static const struct port_expectation test_data[] = {
		{ .route = 0x30303030301, .port = 13, .type = TB_TYPE_DP_HDMI_IN },
		{ .route = 0x30303030301, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x303030301, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x303030301, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x3030301, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x3030301, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x30301, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x30301, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x301, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x301, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x1, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x1, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x0, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x0, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x3, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x3, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x303, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x303, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x30303, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x30303, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x3030303, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x3030303, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x303030303, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x303030303, .port = 3, .type = TB_TYPE_PORT },
		{ .route = 0x30303030303, .port = 1, .type = TB_TYPE_PORT },
		{ .route = 0x30303030303, .port = 13, .type = TB_TYPE_DP_HDMI_OUT },
	};

	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	dev2 = alloc_dev_default(test, dev1, 0x301, true);
	dev3 = alloc_dev_default(test, dev2, 0x30301, true);
	dev4 = alloc_dev_default(test, dev3, 0x3030301, true);
	dev5 = alloc_dev_default(test, dev4, 0x303030301, true);
	dev6 = alloc_dev_with_dpin(test, dev5, 0x30303030301, true);
	dev7 = alloc_dev_default(test, host, 0x3, true);
	dev8 = alloc_dev_default(test, dev7, 0x303, true);
	dev9 = alloc_dev_default(test, dev8, 0x30303, true);
	dev10 = alloc_dev_default(test, dev9, 0x3030303, true);
	dev11 = alloc_dev_default(test, dev10, 0x303030303, true);
	dev12 = alloc_dev_default(test, dev11, 0x30303030303, true);

	src_port = &dev6->ports[13];
	dst_port = &dev12->ports[13];

	/* Walk both directions */

	i = 0;
	tb_for_each_port_on_path(src_port, dst_port, p) {
		KUNIT_EXPECT_TRUE(test, i < ARRAY_SIZE(test_data));
		KUNIT_EXPECT_EQ(test, tb_route(p->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, p->port, test_data[i].port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)p->config.type,
				test_data[i].type);
		i++;
	}

	KUNIT_EXPECT_EQ(test, i, ARRAY_SIZE(test_data));

	i = ARRAY_SIZE(test_data) - 1;
	tb_for_each_port_on_path(dst_port, src_port, p) {
		KUNIT_EXPECT_TRUE(test, i < ARRAY_SIZE(test_data));
		KUNIT_EXPECT_EQ(test, tb_route(p->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, p->port, test_data[i].port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)p->config.type,
				test_data[i].type);
		i--;
	}

	KUNIT_EXPECT_EQ(test, i, -1);
}

static void tb_test_path_not_connected(struct kunit *test)
{
	struct tb_switch *host, *dev1, *dev2;
	struct tb_port *down, *up;
	struct tb_path *path;

	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x3, false);
	/* Not connected to anything */
	dev2 = alloc_dev_default(test, NULL, 0x303, false);

	down = &dev1->ports[10];
	up = &dev2->ports[9];

	path = tb_path_alloc(NULL, down, 8, up, 8, 0, "PCIe Down");
	KUNIT_ASSERT_NULL(test, path);
	path = tb_path_alloc(NULL, down, 8, up, 8, 1, "PCIe Down");
	KUNIT_ASSERT_NULL(test, path);
}

struct hop_expectation {
	u64 route;
	u8 in_port;
	enum tb_port_type in_type;
	u8 out_port;
	enum tb_port_type out_type;
};

static void tb_test_path_not_bonded_lane0(struct kunit *test)
{
	/*
	 * PCIe path from host to device using lane 0.
	 *
	 *   [Host]
	 *   3 |: 4
	 *   1 |: 2
	 *  [Device]
	 */
	static const struct hop_expectation test_data[] = {
		{
			.route = 0x0,
			.in_port = 9,
			.in_type = TB_TYPE_PCIE_DOWN,
			.out_port = 3,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x3,
			.in_port = 1,
			.in_type = TB_TYPE_PORT,
			.out_port = 9,
			.out_type = TB_TYPE_PCIE_UP,
		},
	};
	struct tb_switch *host, *dev;
	struct tb_port *down, *up;
	struct tb_path *path;
	int i;

	host = alloc_host(test);
	dev = alloc_dev_default(test, host, 0x3, false);

	down = &host->ports[9];
	up = &dev->ports[9];

	path = tb_path_alloc(NULL, down, 8, up, 8, 0, "PCIe Down");
	KUNIT_ASSERT_NOT_NULL(test, path);
	KUNIT_ASSERT_EQ(test, path->path_length, ARRAY_SIZE(test_data));
	for (i = 0; i < ARRAY_SIZE(test_data); i++) {
		const struct tb_port *in_port, *out_port;

		in_port = path->hops[i].in_port;
		out_port = path->hops[i].out_port;

		KUNIT_EXPECT_EQ(test, tb_route(in_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, in_port->port, test_data[i].in_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)in_port->config.type,
				test_data[i].in_type);
		KUNIT_EXPECT_EQ(test, tb_route(out_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, out_port->port, test_data[i].out_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)out_port->config.type,
				test_data[i].out_type);
	}
	tb_path_free(path);
}

static void tb_test_path_not_bonded_lane1(struct kunit *test)
{
	/*
	 * DP Video path from host to device using lane 1. Paths like
	 * these are only used with Thunderbolt 1 devices where lane
	 * bonding is not possible. USB4 specifically does not allow
	 * paths like this (you either use lane 0 where lane 1 is
	 * disabled or both lanes are bonded).
	 *
	 *   [Host]
	 *   1 :| 2
	 *   1 :| 2
	 *  [Device]
	 */
	static const struct hop_expectation test_data[] = {
		{
			.route = 0x0,
			.in_port = 5,
			.in_type = TB_TYPE_DP_HDMI_IN,
			.out_port = 2,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x1,
			.in_port = 2,
			.in_type = TB_TYPE_PORT,
			.out_port = 13,
			.out_type = TB_TYPE_DP_HDMI_OUT,
		},
	};
	struct tb_switch *host, *dev;
	struct tb_port *in, *out;
	struct tb_path *path;
	int i;

	host = alloc_host(test);
	dev = alloc_dev_default(test, host, 0x1, false);

	in = &host->ports[5];
	out = &dev->ports[13];

	path = tb_path_alloc(NULL, in, 9, out, 9, 1, "Video");
	KUNIT_ASSERT_NOT_NULL(test, path);
	KUNIT_ASSERT_EQ(test, path->path_length, ARRAY_SIZE(test_data));
	for (i = 0; i < ARRAY_SIZE(test_data); i++) {
		const struct tb_port *in_port, *out_port;

		in_port = path->hops[i].in_port;
		out_port = path->hops[i].out_port;

		KUNIT_EXPECT_EQ(test, tb_route(in_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, in_port->port, test_data[i].in_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)in_port->config.type,
				test_data[i].in_type);
		KUNIT_EXPECT_EQ(test, tb_route(out_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, out_port->port, test_data[i].out_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)out_port->config.type,
				test_data[i].out_type);
	}
	tb_path_free(path);
}

static void tb_test_path_not_bonded_lane1_chain(struct kunit *test)
{
	/*
	 * DP Video path from host to device 3 using lane 1.
	 *
	 *    [Host]
	 *    1 :| 2
	 *    1 :| 2
	 *  [Device #1]
	 *    7 :| 8
	 *    1 :| 2
	 *  [Device #2]
	 *    5 :| 6
	 *    1 :| 2
	 *  [Device #3]
	 */
	static const struct hop_expectation test_data[] = {
		{
			.route = 0x0,
			.in_port = 5,
			.in_type = TB_TYPE_DP_HDMI_IN,
			.out_port = 2,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x1,
			.in_port = 2,
			.in_type = TB_TYPE_PORT,
			.out_port = 8,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x701,
			.in_port = 2,
			.in_type = TB_TYPE_PORT,
			.out_port = 6,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x50701,
			.in_port = 2,
			.in_type = TB_TYPE_PORT,
			.out_port = 13,
			.out_type = TB_TYPE_DP_HDMI_OUT,
		},
	};
	struct tb_switch *host, *dev1, *dev2, *dev3;
	struct tb_port *in, *out;
	struct tb_path *path;
	int i;

	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, false);
	dev2 = alloc_dev_default(test, dev1, 0x701, false);
	dev3 = alloc_dev_default(test, dev2, 0x50701, false);

	in = &host->ports[5];
	out = &dev3->ports[13];

	path = tb_path_alloc(NULL, in, 9, out, 9, 1, "Video");
	KUNIT_ASSERT_NOT_NULL(test, path);
	KUNIT_ASSERT_EQ(test, path->path_length, ARRAY_SIZE(test_data));
	for (i = 0; i < ARRAY_SIZE(test_data); i++) {
		const struct tb_port *in_port, *out_port;

		in_port = path->hops[i].in_port;
		out_port = path->hops[i].out_port;

		KUNIT_EXPECT_EQ(test, tb_route(in_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, in_port->port, test_data[i].in_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)in_port->config.type,
				test_data[i].in_type);
		KUNIT_EXPECT_EQ(test, tb_route(out_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, out_port->port, test_data[i].out_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)out_port->config.type,
				test_data[i].out_type);
	}
	tb_path_free(path);
}

static void tb_test_path_not_bonded_lane1_chain_reverse(struct kunit *test)
{
	/*
	 * DP Video path from device 3 to host using lane 1.
	 *
	 *    [Host]
	 *    1 :| 2
	 *    1 :| 2
	 *  [Device #1]
	 *    7 :| 8
	 *    1 :| 2
	 *  [Device #2]
	 *    5 :| 6
	 *    1 :| 2
	 *  [Device #3]
	 */
	static const struct hop_expectation test_data[] = {
		{
			.route = 0x50701,
			.in_port = 13,
			.in_type = TB_TYPE_DP_HDMI_IN,
			.out_port = 2,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x701,
			.in_port = 6,
			.in_type = TB_TYPE_PORT,
			.out_port = 2,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x1,
			.in_port = 8,
			.in_type = TB_TYPE_PORT,
			.out_port = 2,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x0,
			.in_port = 2,
			.in_type = TB_TYPE_PORT,
			.out_port = 5,
			.out_type = TB_TYPE_DP_HDMI_IN,
		},
	};
	struct tb_switch *host, *dev1, *dev2, *dev3;
	struct tb_port *in, *out;
	struct tb_path *path;
	int i;

	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, false);
	dev2 = alloc_dev_default(test, dev1, 0x701, false);
	dev3 = alloc_dev_with_dpin(test, dev2, 0x50701, false);

	in = &dev3->ports[13];
	out = &host->ports[5];

	path = tb_path_alloc(NULL, in, 9, out, 9, 1, "Video");
	KUNIT_ASSERT_NOT_NULL(test, path);
	KUNIT_ASSERT_EQ(test, path->path_length, ARRAY_SIZE(test_data));
	for (i = 0; i < ARRAY_SIZE(test_data); i++) {
		const struct tb_port *in_port, *out_port;

		in_port = path->hops[i].in_port;
		out_port = path->hops[i].out_port;

		KUNIT_EXPECT_EQ(test, tb_route(in_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, in_port->port, test_data[i].in_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)in_port->config.type,
				test_data[i].in_type);
		KUNIT_EXPECT_EQ(test, tb_route(out_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, out_port->port, test_data[i].out_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)out_port->config.type,
				test_data[i].out_type);
	}
	tb_path_free(path);
}

static void tb_test_path_mixed_chain(struct kunit *test)
{
	/*
	 * DP Video path from host to device 4 where first and last link
	 * is bonded.
	 *
	 *    [Host]
	 *    1 |
	 *    1 |
	 *  [Device #1]
	 *    7 :| 8
	 *    1 :| 2
	 *  [Device #2]
	 *    5 :| 6
	 *    1 :| 2
	 *  [Device #3]
	 *    3 |
	 *    1 |
	 *  [Device #4]
	 */
	static const struct hop_expectation test_data[] = {
		{
			.route = 0x0,
			.in_port = 5,
			.in_type = TB_TYPE_DP_HDMI_IN,
			.out_port = 1,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x1,
			.in_port = 1,
			.in_type = TB_TYPE_PORT,
			.out_port = 8,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x701,
			.in_port = 2,
			.in_type = TB_TYPE_PORT,
			.out_port = 6,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x50701,
			.in_port = 2,
			.in_type = TB_TYPE_PORT,
			.out_port = 3,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x3050701,
			.in_port = 1,
			.in_type = TB_TYPE_PORT,
			.out_port = 13,
			.out_type = TB_TYPE_DP_HDMI_OUT,
		},
	};
	struct tb_switch *host, *dev1, *dev2, *dev3, *dev4;
	struct tb_port *in, *out;
	struct tb_path *path;
	int i;

	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	dev2 = alloc_dev_default(test, dev1, 0x701, false);
	dev3 = alloc_dev_default(test, dev2, 0x50701, false);
	dev4 = alloc_dev_default(test, dev3, 0x3050701, true);

	in = &host->ports[5];
	out = &dev4->ports[13];

	path = tb_path_alloc(NULL, in, 9, out, 9, 1, "Video");
	KUNIT_ASSERT_NOT_NULL(test, path);
	KUNIT_ASSERT_EQ(test, path->path_length, ARRAY_SIZE(test_data));
	for (i = 0; i < ARRAY_SIZE(test_data); i++) {
		const struct tb_port *in_port, *out_port;

		in_port = path->hops[i].in_port;
		out_port = path->hops[i].out_port;

		KUNIT_EXPECT_EQ(test, tb_route(in_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, in_port->port, test_data[i].in_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)in_port->config.type,
				test_data[i].in_type);
		KUNIT_EXPECT_EQ(test, tb_route(out_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, out_port->port, test_data[i].out_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)out_port->config.type,
				test_data[i].out_type);
	}
	tb_path_free(path);
}

static void tb_test_path_mixed_chain_reverse(struct kunit *test)
{
	/*
	 * DP Video path from device 4 to host where first and last link
	 * is bonded.
	 *
	 *    [Host]
	 *    1 |
	 *    1 |
	 *  [Device #1]
	 *    7 :| 8
	 *    1 :| 2
	 *  [Device #2]
	 *    5 :| 6
	 *    1 :| 2
	 *  [Device #3]
	 *    3 |
	 *    1 |
	 *  [Device #4]
	 */
	static const struct hop_expectation test_data[] = {
		{
			.route = 0x3050701,
			.in_port = 13,
			.in_type = TB_TYPE_DP_HDMI_OUT,
			.out_port = 1,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x50701,
			.in_port = 3,
			.in_type = TB_TYPE_PORT,
			.out_port = 2,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x701,
			.in_port = 6,
			.in_type = TB_TYPE_PORT,
			.out_port = 2,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x1,
			.in_port = 8,
			.in_type = TB_TYPE_PORT,
			.out_port = 1,
			.out_type = TB_TYPE_PORT,
		},
		{
			.route = 0x0,
			.in_port = 1,
			.in_type = TB_TYPE_PORT,
			.out_port = 5,
			.out_type = TB_TYPE_DP_HDMI_IN,
		},
	};
	struct tb_switch *host, *dev1, *dev2, *dev3, *dev4;
	struct tb_port *in, *out;
	struct tb_path *path;
	int i;

	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	dev2 = alloc_dev_default(test, dev1, 0x701, false);
	dev3 = alloc_dev_default(test, dev2, 0x50701, false);
	dev4 = alloc_dev_default(test, dev3, 0x3050701, true);

	in = &dev4->ports[13];
	out = &host->ports[5];

	path = tb_path_alloc(NULL, in, 9, out, 9, 1, "Video");
	KUNIT_ASSERT_NOT_NULL(test, path);
	KUNIT_ASSERT_EQ(test, path->path_length, ARRAY_SIZE(test_data));
	for (i = 0; i < ARRAY_SIZE(test_data); i++) {
		const struct tb_port *in_port, *out_port;

		in_port = path->hops[i].in_port;
		out_port = path->hops[i].out_port;

		KUNIT_EXPECT_EQ(test, tb_route(in_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, in_port->port, test_data[i].in_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)in_port->config.type,
				test_data[i].in_type);
		KUNIT_EXPECT_EQ(test, tb_route(out_port->sw), test_data[i].route);
		KUNIT_EXPECT_EQ(test, out_port->port, test_data[i].out_port);
		KUNIT_EXPECT_EQ(test, (enum tb_port_type)out_port->config.type,
				test_data[i].out_type);
	}
	tb_path_free(path);
}

static void tb_test_tunnel_pcie(struct kunit *test)
{
	struct tb_switch *host, *dev1, *dev2;
	struct tb_tunnel *tunnel1, *tunnel2;
	struct tb_port *down, *up;

	/*
	 * Create PCIe tunnel between host and two devices.
	 *
	 *   [Host]
	 *    1 |
	 *    1 |
	 *  [Device #1]
	 *    5 |
	 *    1 |
	 *  [Device #2]
	 */
	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	dev2 = alloc_dev_default(test, dev1, 0x501, true);

	down = &host->ports[8];
	up = &dev1->ports[9];
	tunnel1 = tb_tunnel_alloc_pci(NULL, up, down);
	KUNIT_ASSERT_NOT_NULL(test, tunnel1);
	KUNIT_EXPECT_EQ(test, tunnel1->type, TB_TUNNEL_PCI);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->src_port, down);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->dst_port, up);
	KUNIT_ASSERT_EQ(test, tunnel1->npaths, 2);
	KUNIT_ASSERT_EQ(test, tunnel1->paths[0]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->paths[0]->hops[0].in_port, down);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->paths[0]->hops[1].out_port, up);
	KUNIT_ASSERT_EQ(test, tunnel1->paths[1]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->paths[1]->hops[0].in_port, up);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->paths[1]->hops[1].out_port, down);

	down = &dev1->ports[10];
	up = &dev2->ports[9];
	tunnel2 = tb_tunnel_alloc_pci(NULL, up, down);
	KUNIT_ASSERT_NOT_NULL(test, tunnel2);
	KUNIT_EXPECT_EQ(test, tunnel2->type, TB_TUNNEL_PCI);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->src_port, down);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->dst_port, up);
	KUNIT_ASSERT_EQ(test, tunnel2->npaths, 2);
	KUNIT_ASSERT_EQ(test, tunnel2->paths[0]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->paths[0]->hops[0].in_port, down);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->paths[0]->hops[1].out_port, up);
	KUNIT_ASSERT_EQ(test, tunnel2->paths[1]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->paths[1]->hops[0].in_port, up);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->paths[1]->hops[1].out_port, down);

	tb_tunnel_put(tunnel2);
	tb_tunnel_put(tunnel1);
}

static void tb_test_dp_tunnel_active(struct tb_tunnel *tunnel)
{
}

#define TB_TEST_TMU_CAP 0x40
#define TB_TEST_PHY_CAP 0x80
#define TB_TEST_USB4_CAP 0xc0
#define TB_TEST_TMU_MAX_NODES 8
#define TB_TEST_TMU_WORDS 256
#define TB_TEST_CLX (TB_CL0S | TB_CL1)
#define TB_TEST_CLX_BITS (LANE_ADP_CS_1_CL0S_ENABLE | LANE_ADP_CS_1_CL1_ENABLE)

struct tb_test_tmu_node {
	struct tb_switch *sw;
	u32 router[TB_TEST_TMU_WORDS];
	u32 port[14][TB_TEST_TMU_WORDS];
	bool nonparticipant;
};

enum tb_test_tmu_fault {
	TB_TEST_TMU_OK,
	TB_TEST_TMU_MARK,
	TB_TEST_TMU_CLX_OFF,
	TB_TEST_TMU_QUIESCE,
	TB_TEST_TMU_FILTER,
	TB_TEST_TMU_RESTART,
	TB_TEST_TMU_CLX_ON,
	TB_TEST_TMU_RELEASE,
	TB_TEST_TMU_UNPLUG,
	TB_TEST_TMU_ROOT_RATE_OFF,
};

struct tb_test_tmu {
	struct tb *tb;
	struct tb_nhi nhi;
	struct tb_switch *root;
	struct tb_port *in;
	struct tb_port *out;
	struct list_head *tunnels;
	struct tb_test_tmu_node *nodes[TB_TEST_TMU_MAX_NODES];
	unsigned int count;
	unsigned int writes;
	unsigned int attempts;
	unsigned int waits;
	unsigned int early_clears;
	unsigned int unmarked_writes;
	unsigned int last_mark_depth;
	unsigned int last_release_depth;
	bool programming;
	bool settled;
	bool fault_fired;
	bool post_timeout;
	bool legacy_compat;
	bool fail_read;
	unsigned int read_fail_after;
	u32 read_fail_offset;
	enum tb_test_tmu_fault fault;
	struct tb_switch *fail;
};

static struct tb_test_tmu_node *tb_test_tmu_node(struct tb_test_tmu *ctx,
					       u64 route)
{
	unsigned int i;

	for (i = 0; i < ctx->count; i++) {
		if (tb_route(ctx->nodes[i]->sw) == route)
			return ctx->nodes[i];
	}
	return NULL;
}

static u32 *tb_test_tmu_regs(struct tb_test_tmu_node *node, u32 port,
			    enum tb_cfg_space space)
{
	if (space == TB_CFG_SWITCH && !port)
		return node->router;
	if (space == TB_CFG_PORT && port < ARRAY_SIZE(node->port))
		return node->port[port];
	return NULL;
}

static int tb_test_tmu_read(struct tb_ctl *ctl, void *buffer, u64 route,
			    u32 port, enum tb_cfg_space space, u32 offset,
			    u32 length)
{
	struct kunit *test = kunit_get_current_test();
	struct tb_test_tmu *ctx = test->priv;
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, route);
	u32 *regs;

	if (!node || offset + length > TB_TEST_TMU_WORDS)
		return -EINVAL;
	regs = tb_test_tmu_regs(node, port, space);
	if (!regs)
		return -EINVAL;
	if (ctx->fail_read && node->sw == ctx->fail && space == TB_CFG_SWITCH &&
	    offset == (ctx->read_fail_offset ?: TB_TEST_TMU_CAP + TMU_RTR_CS_0)) {
		if (ctx->read_fail_after) {
			ctx->read_fail_after--;
		} else {
			ctx->fail_read = false;
			return -EIO;
		}
	}
	if (!ctx->post_timeout && space == TB_CFG_SWITCH &&
	    offset == TB_TEST_TMU_CAP + TMU_RTR_CS_24 && length == 2) {
		regs[offset] = 0;
		regs[offset + 1] = 0;
	}
	memcpy(buffer, regs + offset, length * sizeof(*regs));
	return 0;
}

static bool tb_test_tmu_fault_matches(struct tb_test_tmu *ctx,
				     struct tb_test_tmu_node *node, u32 port,
				     enum tb_cfg_space space, u32 offset,
				     u32 old, u32 val)
{
	bool sw = space == TB_CFG_SWITCH;

	if (ctx->fault_fired || node->sw != ctx->fail)
		return false;
	switch (ctx->fault) {
	case TB_TEST_TMU_MARK:
		return sw && offset == TB_TEST_TMU_CAP + TMU_RTR_CS_0 &&
		       !(old & TMU_RTR_CS_0_TD) && (val & TMU_RTR_CS_0_TD);
	case TB_TEST_TMU_CLX_OFF:
		return !sw && port == 1 && offset == TB_TEST_PHY_CAP + LANE_ADP_CS_1 &&
		       (old & TB_TEST_CLX_BITS) && !(val & TB_TEST_CLX_BITS);
	case TB_TEST_TMU_QUIESCE:
		return !sw && port == 1 && offset == TB_TEST_TMU_CAP + TMU_ADP_CS_6 &&
		       (val & TMU_ADP_CS_6_DTS);
	case TB_TEST_TMU_FILTER:
	case TB_TEST_TMU_UNPLUG:
		return sw && offset == TB_TEST_TMU_CAP + TMU_RTR_CS_15;
	case TB_TEST_TMU_RESTART:
		return !sw && port == 1 && offset == TB_TEST_TMU_CAP + TMU_ADP_CS_6 &&
		       (old & TMU_ADP_CS_6_DTS) && !(val & TMU_ADP_CS_6_DTS);
	case TB_TEST_TMU_CLX_ON:
		return !sw && port == 1 && offset == TB_TEST_PHY_CAP + LANE_ADP_CS_1 &&
		       !(old & TB_TEST_CLX_BITS) && (val & TB_TEST_CLX_BITS);
	case TB_TEST_TMU_RELEASE:
		return sw && offset == TB_TEST_TMU_CAP + TMU_RTR_CS_0 &&
		       (old & TMU_RTR_CS_0_TD) && !(val & TMU_RTR_CS_0_TD);
	case TB_TEST_TMU_ROOT_RATE_OFF:
		return sw && !tb_route(node->sw) && !port &&
		       offset == TB_TEST_TMU_CAP + TMU_RTR_CS_3 &&
		       !(val & TMU_RTR_CS_3_TS_PACKET_INTERVAL_MASK);
	default:
		return false;
	}
}

static int tb_test_tmu_write(struct tb_ctl *ctl, const void *buffer, u64 route,
			     u32 port, enum tb_cfg_space space, u32 offset,
			     u32 length)
{
	struct kunit *test = kunit_get_current_test();
	struct tb_test_tmu *ctx = test->priv;
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, route);
	bool td_only = false;
	unsigned int i;
	u32 *regs, old, val;

	if (!node || !length || offset + length > TB_TEST_TMU_WORDS)
		return -EINVAL;
	regs = tb_test_tmu_regs(node, port, space);
	if (!regs)
		return -EINVAL;
	old = regs[offset];
	val = *(const u32 *)buffer;
	if (node->router[TB_TEST_TMU_CAP] & TMU_RTR_CS_0_TSNS) {
		/* Model read-only non-TSP registers which acknowledge writes. */
		ctx->writes++;
		KUNIT_FAIL(test, "write to non-TSP router %llx", route);
		return 0;
	}
	KUNIT_EXPECT_FALSE(test, node->nonparticipant);
	for (i = 0; i < ctx->count; i++) {
		struct tb_switch *sw = ctx->nodes[i]->sw;
		struct tb_port *down;

		if (!ctx->nodes[i]->nonparticipant)
			continue;
		down = tb_switch_downstream_port(sw);
		KUNIT_EXPECT_FALSE(test, space == TB_CFG_PORT &&
				   node->sw == down->sw && port == down->port);
	}
	ctx->writes++;
	if (space == TB_CFG_SWITCH && offset == TB_TEST_TMU_CAP + TMU_RTR_CS_15)
		ctx->attempts++;
	if (!ctx->legacy_compat && space == TB_CFG_SWITCH &&
	    offset == TB_TEST_TMU_CAP + TMU_RTR_CS_0) {
		td_only = !((old ^ val) & ~TMU_RTR_CS_0_TD);
		if (!(old & TMU_RTR_CS_0_TD) && (val & TMU_RTR_CS_0_TD)) {
			unsigned int depth = tb_switch_depth(node->sw);

			KUNIT_EXPECT_LE(test, depth, ctx->last_mark_depth);
			ctx->last_mark_depth = depth;
		}
		if ((old & TMU_RTR_CS_0_TD) && !(val & TMU_RTR_CS_0_TD)) {
			unsigned int depth = tb_switch_depth(node->sw);

			KUNIT_EXPECT_LE(test, depth, ctx->last_release_depth);
			ctx->last_release_depth = depth;
			if (!ctx->settled)
				ctx->early_clears++;
		}
	}
	if (!ctx->legacy_compat && !ctx->programming && !td_only && space == TB_CFG_SWITCH &&
	    (offset == TB_TEST_TMU_CAP + TMU_RTR_CS_0 ||
	     offset == TB_TEST_TMU_CAP + TMU_RTR_CS_3 ||
	     offset == TB_TEST_TMU_CAP + TMU_RTR_CS_15)) {
		for (i = 0; i < ctx->count; i++) {
			struct tb_test_tmu_node *other = ctx->nodes[i];
			struct tb_port *down;
			struct tb_test_tmu_node *parent;

			if (other->nonparticipant || !tb_route(other->sw) ||
			    other->sw->is_unplugged)
				continue;
			down = tb_switch_downstream_port(other->sw);
			parent = tb_test_tmu_node(ctx, tb_route(down->sw));
			KUNIT_EXPECT_TRUE(test, !!(other->port[1][TB_TEST_TMU_CAP +
					 TMU_ADP_CS_6] & TMU_ADP_CS_6_DTS));
			KUNIT_EXPECT_TRUE(test, !!(parent->port[down->port][TB_TEST_TMU_CAP +
					 TMU_ADP_CS_6] & TMU_ADP_CS_6_DTS));
		}
		ctx->programming = true;
	}
	if (!ctx->legacy_compat && !td_only) {
		for (i = 0; i < ctx->count; i++) {
			struct tb_test_tmu_node *other = ctx->nodes[i];

			if (!other->nonparticipant && !other->sw->is_unplugged &&
			    !(other->router[TB_TEST_TMU_CAP] & TMU_RTR_CS_0_TD))
				ctx->unmarked_writes++;
		}
	}
	if (tb_test_tmu_fault_matches(ctx, node, port, space, offset, old, val)) {
		ctx->fault_fired = true;
		if (ctx->fault == TB_TEST_TMU_UNPLUG)
			node->sw->is_unplugged = true;
		return -EIO;
	}
	memcpy(regs + offset, buffer, length * sizeof(*regs));
	return 0;
}

static void tb_test_tmu_wait(struct tb *tb)
{
	struct kunit *test = kunit_get_current_test();
	struct tb_test_tmu *ctx = test->priv;
	unsigned int i;

	KUNIT_EXPECT_PTR_EQ(test, tb, ctx->tb);
	for (i = 0; i < ctx->count; i++) {
		struct tb_test_tmu_node *node = ctx->nodes[i];
		struct tb_switch *sw = node->sw;

		if (sw->is_unplugged)
			continue;
		KUNIT_EXPECT_GT(test, atomic_read(&sw->dev.power.usage_count), 0);
		if (node->nonparticipant) {
			KUNIT_EXPECT_FALSE(test, sw->tmu.disruption_held);
			KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_OFF);
			continue;
		}
		if (ctx->legacy_compat) {
			KUNIT_EXPECT_FALSE(test, sw->tmu.disruption_held);
			continue;
		}
		KUNIT_EXPECT_TRUE(test, sw->tmu.disruption_held);
		KUNIT_EXPECT_TRUE(test, !!(node->router[TB_TEST_TMU_CAP] & TMU_RTR_CS_0_TD));
		KUNIT_EXPECT_EQ(test, sw->clx, 0);
		if (tb_route(sw)) {
			struct tb_port *down = tb_switch_downstream_port(sw);
			struct tb_test_tmu_node *parent = tb_test_tmu_node(ctx, tb_route(down->sw));

			KUNIT_EXPECT_EQ(test, node->port[1][TB_TEST_TMU_CAP + TMU_ADP_CS_6] &
					TMU_ADP_CS_6_DTS, 0);
			KUNIT_EXPECT_EQ(test, parent->port[down->port][TB_TEST_TMU_CAP +
					TMU_ADP_CS_6] & TMU_ADP_CS_6_DTS, 0);
			KUNIT_EXPECT_EQ(test, node->port[1][TB_TEST_PHY_CAP + LANE_ADP_CS_1] &
					TB_TEST_CLX_BITS, 0);
		}
	}
	ctx->waits++;
	ctx->settled = true;
}

static void tb_test_tmu_device_del(void *data)
{
	device_del(data);
}

static void tb_test_tmu_pm_disable(void *data)
{
	pm_runtime_disable(data);
}

static void tb_test_tmu_add(struct kunit *test, struct tb_test_tmu *ctx,
			    struct tb_switch *sw, const char *name)
{
	struct tb_test_tmu_node *node = kunit_kzalloc(test, sizeof(*node), GFP_KERNEL);
	struct tb_port *port;

	KUNIT_ASSERT_NOT_NULL(test, node);
	KUNIT_ASSERT_LT(test, ctx->count, TB_TEST_TMU_MAX_NODES);
	node->sw = sw;
	ctx->nodes[ctx->count++] = node;
	sw->tmu.cap = TB_TEST_TMU_CAP;
	sw->tmu.has_ucap = true;
	sw->tmu.mode = TB_SWITCH_TMU_MODE_LOWRES;
	sw->tmu.mode_request = TB_SWITCH_TMU_MODE_LOWRES;
	sw->config.vendor_id = 0;
	sw->config.device_id = 0;
	sw->config.thunderbolt_version = FIELD_PREP(USB4_VERSION_MAJOR_MASK, 1);
	node->router[TB_TEST_TMU_CAP] = TMU_RTR_CS_0_UCAP |
		FIELD_PREP(TMU_RTR_CS_0_FREQ_WIND_MASK, 30);
	node->router[TB_TEST_TMU_CAP + TMU_RTR_CS_3] =
		1000 << TMU_RTR_CS_3_TS_PACKET_INTERVAL_SHIFT;
	node->router[TB_TEST_TMU_CAP + TMU_RTR_CS_15] =
		FIELD_PREP(TMU_RTR_CS_15_FREQ_AVG_MASK, 4) |
		FIELD_PREP(TMU_RTR_CS_15_DELAY_AVG_MASK, 4) |
		FIELD_PREP(TMU_RTR_CS_15_OFFSET_AVG_MASK, 4) |
		FIELD_PREP(TMU_RTR_CS_15_ERROR_AVG_MASK, 4);
	tb_switch_for_each_port(sw, port) {
		port->cap_tmu = TB_TEST_TMU_CAP;
		port->cap_phy = TB_TEST_PHY_CAP;
		port->cap_usb4 = TB_TEST_USB4_CAP;
		port->bonded = true;
		node->port[port->port][TB_TEST_USB4_CAP + PORT_CS_18] = PORT_CS_18_CPS;
		node->port[port->port][TB_TEST_PHY_CAP] =
			LANE_ADP_CS_0_CL0S_SUPPORT | LANE_ADP_CS_0_CL1_SUPPORT;
		node->port[port->port][TB_TEST_TMU_CAP + TMU_ADP_CS_3] = TMU_ADP_CS_3_UDM;
	}
	sw->dev.type = &tb_switch_type;
	KUNIT_ASSERT_EQ(test, dev_set_name(&sw->dev, "%s", name), 0);
	KUNIT_ASSERT_EQ(test, device_add(&sw->dev), 0);
	KUNIT_ASSERT_EQ(test, kunit_add_action_or_reset(test, tb_test_tmu_device_del, &sw->dev), 0);
	pm_runtime_no_callbacks(&sw->dev);
	KUNIT_ASSERT_EQ(test, pm_runtime_set_active(&sw->dev), 0);
	if (sw->rpm) {
		pm_runtime_enable(&sw->dev);
		KUNIT_ASSERT_EQ(test, kunit_add_action_or_reset(test,
					 tb_test_tmu_pm_disable, &sw->dev), 0);
	}
}

static struct tb_test_tmu *tb_test_tmu_init(struct kunit *test)
{
	static const struct tb_cm_ops cm_ops;
	struct tb_test_tmu *ctx = kunit_kzalloc(test, sizeof(*ctx), GFP_KERNEL);

	KUNIT_ASSERT_NOT_NULL(test, ctx);
	ctx->root = alloc_host_usb4(test);
	KUNIT_ASSERT_NOT_NULL(test, ctx->root);
	ctx->tb = tb_test_alloc_domain(test, ctx->root, &ctx->tunnels);
	KUNIT_ASSERT_NOT_NULL(test, ctx->tb);
	ctx->tb->dev.init_name = "tb-tmu-test";
	ctx->tb->cm_ops = &cm_ops;
	ctx->nhi.dev = &ctx->root->dev;
	ctx->tb->nhi = &ctx->nhi;
	ctx->root->tb = ctx->tb;
	ctx->in = &ctx->root->ports[5];
	ctx->out = &ctx->root->ports[6];
	ctx->root->rpm = true;
	ctx->last_mark_depth = UINT_MAX;
	ctx->last_release_depth = UINT_MAX;
	test->priv = ctx;
	tb_test_tmu_add(test, ctx, ctx->root, "tb-tmu-root");
	kunit_activate_static_stub(test, tb_cfg_read, tb_test_tmu_read);
	kunit_activate_static_stub(test, tb_cfg_write, tb_test_tmu_write);
	kunit_activate_static_stub(test, tb_dp_tmu_wait, tb_test_tmu_wait);
	return ctx;
}

/* Exercise the real root disable path through the cfg read/write stubs. */
static void tb_test_tmu_disable_root_success(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_test_tmu_node *node = ctx->nodes[0];
	u32 offset = TB_TEST_TMU_CAP + TMU_RTR_CS_3;
	u32 before;

	ctx->legacy_compat = true; /* Direct disable is not a held DP update. */
	node->router[offset] |= 0x5a5a;
	before = node->router[offset];
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_disable(ctx->root), 0);
	KUNIT_EXPECT_EQ(test, ctx->root->tmu.mode, TB_SWITCH_TMU_MODE_OFF);
	KUNIT_EXPECT_EQ(test, ctx->root->tmu.mode_request, TB_SWITCH_TMU_MODE_LOWRES);
	KUNIT_EXPECT_EQ(test, ctx->writes, 1);
	KUNIT_EXPECT_EQ(test, node->router[offset],
		       before & ~TMU_RTR_CS_3_TS_PACKET_INTERVAL_MASK);
}

static void tb_test_tmu_disable_root_read_error(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_test_tmu_node *node = ctx->nodes[0];
	u32 offset = TB_TEST_TMU_CAP + TMU_RTR_CS_3;
	u32 before = node->router[offset];

	ctx->legacy_compat = true;
	ctx->fail = ctx->root;
	ctx->fail_read = true;
	ctx->read_fail_offset = offset;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_disable(ctx->root), -EIO);
	KUNIT_EXPECT_FALSE(test, ctx->fail_read);
	KUNIT_EXPECT_EQ(test, ctx->root->tmu.mode, TB_SWITCH_TMU_MODE_LOWRES);
	KUNIT_EXPECT_EQ(test, ctx->root->tmu.mode_request, TB_SWITCH_TMU_MODE_LOWRES);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, node->router[offset], before);
}

static void tb_test_tmu_disable_root_write_error(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_test_tmu_node *node = ctx->nodes[0];
	u32 offset = TB_TEST_TMU_CAP + TMU_RTR_CS_3;
	u32 before = node->router[offset];

	ctx->legacy_compat = true;
	ctx->fail = ctx->root;
	ctx->fault = TB_TEST_TMU_ROOT_RATE_OFF;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_disable(ctx->root), -EIO);
	KUNIT_EXPECT_TRUE(test, ctx->fault_fired);
	KUNIT_EXPECT_EQ(test, ctx->root->tmu.mode, TB_SWITCH_TMU_MODE_LOWRES);
	KUNIT_EXPECT_EQ(test, ctx->root->tmu.mode_request, TB_SWITCH_TMU_MODE_LOWRES);
	KUNIT_EXPECT_EQ(test, ctx->writes, 1);
	KUNIT_EXPECT_EQ(test, node->router[offset], before);

	/* The injected failure is one-shot: a later successful call can disable. */
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_disable(ctx->root), 0);
	KUNIT_EXPECT_EQ(test, ctx->root->tmu.mode, TB_SWITCH_TMU_MODE_OFF);
	KUNIT_EXPECT_EQ(test, ctx->writes, 2);
	KUNIT_EXPECT_EQ(test, node->router[offset],
		       before & ~TMU_RTR_CS_3_TS_PACKET_INTERVAL_MASK);
}

static void tb_test_tmu_disable_root_already_off(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_test_tmu_node *node = ctx->nodes[0];
	u32 offset = TB_TEST_TMU_CAP + TMU_RTR_CS_3;
	u32 before = node->router[offset];

	ctx->legacy_compat = true;
	ctx->root->tmu.mode = TB_SWITCH_TMU_MODE_OFF;
	ctx->fail = ctx->root;
	ctx->fail_read = true;
	ctx->read_fail_offset = offset;
	ctx->fault = TB_TEST_TMU_ROOT_RATE_OFF;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_disable(ctx->root), 0);
	KUNIT_EXPECT_EQ(test, ctx->root->tmu.mode, TB_SWITCH_TMU_MODE_OFF);
	KUNIT_EXPECT_TRUE(test, ctx->fail_read);
	KUNIT_EXPECT_FALSE(test, ctx->fault_fired);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, node->router[offset], before);
}

static void tb_test_tmu_clx(struct tb_test_tmu *ctx, struct tb_switch *sw,
			    unsigned int clx)
{
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, tb_route(sw));
	struct tb_port *down = tb_switch_downstream_port(sw);
	struct tb_test_tmu_node *parent = tb_test_tmu_node(ctx, tb_route(down->sw));
	u32 bits = clx ? TB_TEST_CLX_BITS : 0;

	sw->clx = clx;
	node->port[1][TB_TEST_PHY_CAP + LANE_ADP_CS_1] = bits;
	parent->port[down->port][TB_TEST_PHY_CAP + LANE_ADP_CS_1] = bits;
}

static struct tb_switch *tb_test_tmu_child_parent(struct kunit *test,
						 struct tb_test_tmu *ctx,
						 struct tb_switch *parent,
						 u64 route, bool rpm)
{
	struct tb_switch *sw = alloc_switch(test, route, 1, 13);
	char name[32];

	KUNIT_ASSERT_NOT_NULL(test, sw);
	sw->tb = ctx->tb;
	sw->rpm = rpm;
	sw->dev.parent = &parent->dev;
	snprintf(name, sizeof(name), "tb-tmu-%llx", route);
	tb_test_tmu_add(test, ctx, sw, name);
	tb_upstream_port(sw)->config.type = TB_TYPE_PORT;
	tb_upstream_port(sw)->remote = tb_switch_downstream_port(sw);
	tb_switch_downstream_port(sw)->config.type = TB_TYPE_PORT;
	tb_switch_downstream_port(sw)->remote = tb_upstream_port(sw);
	if (ctx->out->sw == ctx->root) {
		ctx->out = &sw->ports[13];
		ctx->out->config.type = TB_TYPE_DP_HDMI_OUT;
	}
	tb_test_tmu_clx(ctx, sw, TB_TEST_CLX);
	return sw;
}

static struct tb_switch *tb_test_tmu_child_pm(struct kunit *test,
					    struct tb_test_tmu *ctx, u64 route,
					    bool rpm)
{
	return tb_test_tmu_child_parent(test, ctx, ctx->root, route, rpm);
}

static struct tb_switch *tb_test_tmu_child(struct kunit *test,
					 struct tb_test_tmu *ctx, u64 route)
{
	return tb_test_tmu_child_pm(test, ctx, route, true);
}

static int tb_test_tmu_prepare(struct tb_test_tmu *ctx)
{
	int ret;

	mutex_lock(&ctx->tb->lock);
	ret = tb_test_prepare_dp_tmu(ctx->tb, ctx->in, ctx->out);
	mutex_unlock(&ctx->tb->lock);
	return ret;
}

static void tb_test_tmu_balanced(struct kunit *test, struct tb_test_tmu *ctx)
{
	unsigned int i;

	for (i = 0; i < ctx->count; i++) {
		KUNIT_EXPECT_EQ(test, atomic_read(&ctx->nodes[i]->sw->dev.power.usage_count), 0);
		KUNIT_EXPECT_PTR_EQ(test, ctx->nodes[i]->sw->tmu.update_mutated, NULL);
	}
	KUNIT_EXPECT_EQ(test, ctx->early_clears, 0);
	KUNIT_EXPECT_EQ(test, ctx->unmarked_writes, 0);
}

static void tb_test_dp_tmu_prepare(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	unsigned int writes;

	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	KUNIT_EXPECT_EQ(test, sw->clx, TB_TEST_CLX);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	KUNIT_EXPECT_FALSE(test, sw->tmu.disruption_held);
	writes = ctx->writes;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, ctx->writes, writes);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_bidir(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	tb_test_tmu_clx(ctx, sw, 0);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_BI);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_existing(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_tunnel existing = { .type = TB_TUNNEL_DP };

	list_add_tail(&existing.list, ctx->tunnels);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_LOWRES);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	list_del(&existing.list);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_failed(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *first = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *second = tb_test_tmu_child(test, ctx, 3);
	unsigned int writes;
	u32 rate;

	ctx->fault = TB_TEST_TMU_FILTER;
	ctx->fail = second;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_TRUE(test, ctx->fault_fired);
	KUNIT_EXPECT_EQ(test, first->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	KUNIT_EXPECT_EQ(test, second->tmu.mode, TB_SWITCH_TMU_MODE_LOWRES);
	rate = ctx->nodes[0]->router[TB_TEST_TMU_CAP + TMU_RTR_CS_3];
	KUNIT_EXPECT_EQ(test, FIELD_GET(TMU_RTR_CS_3_TS_PACKET_INTERVAL_MASK, rate), 1000);
	KUNIT_EXPECT_TRUE(test, first->tmu.disruption_held);
	KUNIT_EXPECT_TRUE(test, second->tmu.disruption_held);
	KUNIT_EXPECT_TRUE(test, ctx->root->tmu.disruption_held);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	writes = ctx->writes;
	second->tmu.mode = second->tmu.mode_request;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, writes);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_incomplete(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	sw->tmu.mode = TB_SWITCH_TMU_MODE_OFF;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_suspended(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	pm_runtime_disable(&sw->dev);
	KUNIT_ASSERT_EQ(test, pm_runtime_set_suspended(&sw->dev), 0);
	pm_runtime_enable(&sw->dev);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_always_on(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);

	tb_test_tmu_child_pm(test, ctx, 1, false);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_unplugged(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *gone = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *live = tb_test_tmu_child(test, ctx, 3);

	gone->is_unplugged = true;
	ctx->out = &live->ports[13];
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, gone->tmu.mode, TB_SWITCH_TMU_MODE_LOWRES);
	KUNIT_EXPECT_EQ(test, live->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_tree(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *first = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *deep = tb_test_tmu_child_parent(test, ctx, first, 0x301, true);

	tb_test_tmu_child(test, ctx, 3);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, deep->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_noop(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	sw->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_UNI;
	sw->tmu.mode_request = sw->tmu.mode;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	tb_test_tmu_balanced(test, ctx);
}

static const enum tb_test_tmu_fault tb_test_tmu_faults[] = {
	TB_TEST_TMU_MARK, TB_TEST_TMU_CLX_OFF, TB_TEST_TMU_QUIESCE,
	TB_TEST_TMU_RESTART, TB_TEST_TMU_CLX_ON, TB_TEST_TMU_RELEASE,
	TB_TEST_TMU_UNPLUG,
};

static void tb_test_tmu_fault_desc(const enum tb_test_tmu_fault *fault, char *desc)
{
	snprintf(desc, KUNIT_PARAM_DESC_SIZE, "fault-%u", *fault);
}

KUNIT_ARRAY_PARAM(tb_test_tmu_fault, tb_test_tmu_faults, tb_test_tmu_fault_desc);

static void tb_test_dp_tmu_prepare_fault(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	unsigned int writes;

	ctx->fault = *(enum tb_test_tmu_fault *)test->param_value;
	ctx->fail = ctx->fault == TB_TEST_TMU_MARK ||
		    ctx->fault == TB_TEST_TMU_RELEASE ? ctx->root : sw;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_TRUE(test, ctx->fault_fired);
	writes = ctx->writes;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, writes);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_nested_hold(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, 1);

	mutex_lock(&ctx->tb->lock);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_begin_update(sw), 0);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_begin_update(ctx->root), 0);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_post_time(sw), 0);
	KUNIT_EXPECT_TRUE(test, !!(node->router[TB_TEST_TMU_CAP] & TMU_RTR_CS_0_TD));
	sw->tmu.mode = TB_SWITCH_TMU_MODE_OFF;
	sw->tmu.mode_request = TB_SWITCH_TMU_MODE_HIFI_BI;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_start_bi(sw), 0);
	KUNIT_EXPECT_TRUE(test, !!(node->router[TB_TEST_TMU_CAP] & TMU_RTR_CS_0_TD));
	ctx->settled = true;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_complete_update(sw), 0);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_complete_update(ctx->root), 0);
	mutex_unlock(&ctx->tb->lock);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_post_timeout_held(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, 1);

	mutex_lock(&ctx->tb->lock);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_begin_update(sw), 0);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_begin_update(ctx->root), 0);
	ctx->post_timeout = true;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_post_time(sw), -ETIMEDOUT);
	KUNIT_EXPECT_TRUE(test, sw->tmu.disruption_held);
	KUNIT_EXPECT_TRUE(test, !!(node->router[TB_TEST_TMU_CAP] & TMU_RTR_CS_0_TD));
	mutex_unlock(&ctx->tb->lock);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_unowned_disruption(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);

	tb_test_tmu_child(test, ctx, 1);
	ctx->nodes[0]->router[TB_TEST_TMU_CAP] |= TMU_RTR_CS_0_TD;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EBUSY);
	KUNIT_EXPECT_FALSE(test, ctx->root->tmu.disruption_held);
	KUNIT_EXPECT_TRUE(test, !!(ctx->nodes[0]->router[TB_TEST_TMU_CAP] & TMU_RTR_CS_0_TD));
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_enhanced(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw;
	struct tb_test_tmu_node *node;
	struct tb_port *down;
	u32 interval;

	tb_test_tmu_child(test, ctx, 1);
	sw = tb_test_tmu_child(test, ctx, 3);
	ctx->root->config.thunderbolt_version = FIELD_PREP(USB4_VERSION_MAJOR_MASK, 2);
	sw->config.thunderbolt_version = ctx->root->config.thunderbolt_version;
	sw->tmu.mode = TB_SWITCH_TMU_MODE_MEDRES_ENHANCED_UNI;
	sw->tmu.mode_request = sw->tmu.mode;
	node = tb_test_tmu_node(ctx, 3);
	down = tb_switch_downstream_port(sw);
	interval = FIELD_PREP(TMU_ADP_CS_9_ADP_TS_INTERVAL_MASK, 16);
	node->port[1][TB_TEST_TMU_CAP + TMU_ADP_CS_8] = TMU_ADP_CS_8_EUDM;
	node->port[1][TB_TEST_TMU_CAP + TMU_ADP_CS_9] = interval;
	ctx->nodes[0]->port[down->port][TB_TEST_TMU_CAP + TMU_ADP_CS_8] = TMU_ADP_CS_8_EUDM;
	ctx->nodes[0]->port[down->port][TB_TEST_TMU_CAP + TMU_ADP_CS_9] = interval;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_MEDRES_ENHANCED_UNI);
	KUNIT_EXPECT_EQ(test, node->port[1][TB_TEST_TMU_CAP + TMU_ADP_CS_9], interval);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_pm_error(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	sw->dev.power.runtime_error = -EIO;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EINVAL);
	sw->dev.power.runtime_error = 0;
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_prepare_missing_host(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);

	tb_test_tmu_child(test, ctx, 1);
	ctx->root->is_unplugged = true;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -ENODEV);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	ctx->root->is_unplugged = false;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	tb_test_tmu_balanced(test, ctx);
}

enum tb_test_tmu_scope {
	TB_TEST_TMU_LEGACY,
	TB_TEST_TMU_NO_CAP,
	TB_TEST_TMU_TSNS,
	TB_TEST_TMU_IDE,
	TB_TEST_TMU_V2_ORDINARY,
	TB_TEST_TMU_NO_ADAPTER_CAP,
	TB_TEST_TMU_XDOMAIN,
};

static const enum tb_test_tmu_scope tb_test_tmu_scope_cases[] = {
	TB_TEST_TMU_LEGACY, TB_TEST_TMU_NO_CAP, TB_TEST_TMU_TSNS,
	TB_TEST_TMU_IDE, TB_TEST_TMU_V2_ORDINARY, TB_TEST_TMU_NO_ADAPTER_CAP,
	TB_TEST_TMU_XDOMAIN,
};

static void tb_test_tmu_scope_desc(const enum tb_test_tmu_scope *param,
				   char *desc)
{
	snprintf(desc, KUNIT_PARAM_DESC_SIZE, "scope-%u", *param);
}

KUNIT_ARRAY_PARAM(tb_test_tmu_scope, tb_test_tmu_scope_cases,
		  tb_test_tmu_scope_desc);

static void tb_test_dp_tmu_prepare_scope(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	enum tb_test_tmu_scope param = *(enum tb_test_tmu_scope *)test->param_value;
	struct tb_xdomain *xd;

	switch (param) {
	case TB_TEST_TMU_LEGACY:
		ctx->legacy_compat = true;
		sw->config.thunderbolt_version = 0;
		break;
	case TB_TEST_TMU_NO_CAP:
		sw->tmu.cap = 0;
		break;
	case TB_TEST_TMU_TSNS:
		ctx->nodes[0]->router[TB_TEST_TMU_CAP] |= TMU_RTR_CS_0_TSNS;
		break;
	case TB_TEST_TMU_IDE:
		ctx->nodes[0]->router[TB_TEST_TMU_CAP] |= TMU_RTR_CS_0_IDE;
		break;
	case TB_TEST_TMU_V2_ORDINARY:
		sw->config.thunderbolt_version = FIELD_PREP(USB4_VERSION_MAJOR_MASK, 2);
		ctx->root->config.thunderbolt_version = sw->config.thunderbolt_version;
		break;
	case TB_TEST_TMU_NO_ADAPTER_CAP:
		sw->ports[1].cap_tmu = 0;
		break;
	case TB_TEST_TMU_XDOMAIN:
		ctx->legacy_compat = true;
		xd = kunit_kzalloc(test, sizeof(*xd), GFP_KERNEL);
		KUNIT_ASSERT_NOT_NULL(test, xd);
		ctx->root->ports[3].xdomain = xd;
		break;
	}
	if (param == TB_TEST_TMU_NO_CAP || param == TB_TEST_TMU_V2_ORDINARY ||
	    param == TB_TEST_TMU_NO_ADAPTER_CAP) {
		struct tb_switch *legacy = tb_test_tmu_child(test, ctx, 3);

		legacy->config.thunderbolt_version = 0;
		legacy->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_BI;
		legacy->tmu.mode_request = legacy->tmu.mode;
	}
	if (param == TB_TEST_TMU_LEGACY || param == TB_TEST_TMU_XDOMAIN) {
		KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
		KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
		KUNIT_EXPECT_EQ(test, ctx->waits, 1);
		KUNIT_EXPECT_EQ(test, ctx->attempts, 1);
	} else {
		KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EOPNOTSUPP);
		KUNIT_EXPECT_EQ(test, ctx->waits, 0);
		KUNIT_EXPECT_EQ(test, ctx->attempts, 0);
	}
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_legacy_sibling(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *legacy = tb_test_tmu_child(test, ctx, 3);

	ctx->legacy_compat = true;
	legacy->config.thunderbolt_version = 0;
	legacy->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_BI;
	legacy->tmu.mode_request = legacy->tmu.mode;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	KUNIT_EXPECT_EQ(test, legacy->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_BI);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_legacy_no_cap_sibling(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *legacy = tb_test_tmu_child(test, ctx, 3);

	ctx->legacy_compat = true;
	legacy->config.thunderbolt_version = 0;
	legacy->tmu.cap = 0;
	legacy->tmu.mode = TB_SWITCH_TMU_MODE_OFF;
	legacy->tmu.mode_request = legacy->tmu.mode;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	KUNIT_EXPECT_EQ(test, legacy->tmu.mode, TB_SWITCH_TMU_MODE_OFF);
	KUNIT_EXPECT_EQ(test, ctx->attempts, 1);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_legacy_held_sibling(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *legacy = tb_test_tmu_child(test, ctx, 3);

	ctx->legacy_compat = true;
	legacy->config.thunderbolt_version = 0;
	legacy->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_BI;
	legacy->tmu.mode_request = legacy->tmu.mode;
	legacy->tmu.disruption_held = true;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EBUSY);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	KUNIT_EXPECT_TRUE(test, legacy->tmu.disruption_held);
	legacy->tmu.disruption_held = false;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_legacy_held_noop(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *legacy = tb_test_tmu_child(test, ctx, 1);

	legacy->config.thunderbolt_version = 0;
	legacy->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_BI;
	legacy->tmu.mode_request = legacy->tmu.mode;
	legacy->tmu.disruption_held = true;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EBUSY);
	KUNIT_EXPECT_TRUE(test, legacy->tmu.disruption_held);
	legacy->tmu.disruption_held = false;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_legacy_deep_cache(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *first = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *deep = tb_test_tmu_child_parent(test, ctx, first, 0x301, true);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 3);

	ctx->legacy_compat = true;
	first->config.thunderbolt_version = 0;
	first->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_BI;
	first->tmu.mode_request = first->tmu.mode;
	deep->config.thunderbolt_version = 0;
	deep->tmu.mode = TB_SWITCH_TMU_MODE_OFF;
	/* Compatibility deliberately retains 410b's first-depth-only policy. */
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, deep->tmu.mode, TB_SWITCH_TMU_MODE_OFF);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_legacy_noop(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	sw->config.thunderbolt_version = 0;
	sw->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_BI;
	sw->tmu.mode_request = sw->tmu.mode;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_read_retry(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	ctx->fail = sw;
	ctx->fail_read = true;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_FALSE(test, sw->tmu.disruption_held);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_begin_read_retry(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	ctx->fail = sw;
	ctx->fail_read = true;
	ctx->read_fail_after = 1;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_FALSE(test, sw->tmu.disruption_held);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_plan_retry(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	sw->ports[1].cap_tmu = 0;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	sw->ports[1].cap_tmu = TB_TEST_TMU_CAP;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_legacy_read_retry(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	ctx->legacy_compat = true;
	sw->config.thunderbolt_version = 0;
	ctx->fail = sw;
	ctx->fail_read = true;
	ctx->read_fail_offset = TB_TIME_VSEC_3_CS_26;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode_request, TB_SWITCH_TMU_MODE_LOWRES);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_first_write_latched(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);

	ctx->fault = TB_TEST_TMU_MARK;
	ctx->fail = sw;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, 1);
	KUNIT_EXPECT_TRUE(test, sw->tmu.disruption_held);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, 1);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_legacy_partial_write(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	unsigned int writes;

	ctx->legacy_compat = true;
	sw->config.thunderbolt_version = 0;
	ctx->fault = TB_TEST_TMU_FILTER;
	ctx->fail = sw;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_TRUE(test, ctx->fault_fired);
	writes = ctx->writes;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, writes);
	tb_test_tmu_balanced(test, ctx);
}

static struct tb_switch *tb_test_tmu_nonparticipant_leaf(struct kunit *test,
							 struct tb_test_tmu *ctx,
							 struct tb_switch *parent)
{
	struct tb_switch *sw = tb_test_tmu_child_parent(test, ctx, parent, 0x301, true);
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, tb_route(sw));
	struct tb_port *down = tb_switch_downstream_port(sw);
	struct tb_test_tmu_node *peer = tb_test_tmu_node(ctx, tb_route(parent));

	sw->tmu.mode = TB_SWITCH_TMU_MODE_OFF;
	sw->tmu.mode_request = TB_SWITCH_TMU_MODE_OFF;
	node->router[TB_TEST_TMU_CAP] |= TMU_RTR_CS_0_TSNS;
	node->router[TB_TEST_TMU_CAP + TMU_RTR_CS_3] = 0;
	node->nonparticipant = true;
	peer->port[down->port][TB_TEST_TMU_CAP + TMU_ADP_CS_6] = TMU_ADP_CS_6_DTS;
	return sw;
}

static void tb_test_dp_tmu_nonparticipant_common(struct kunit *test, bool usb3_up)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *parent = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *sw = tb_test_tmu_nonparticipant_leaf(test, ctx, parent);
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, tb_route(sw));
	struct tb_test_tmu_node *peer = tb_test_tmu_node(ctx, tb_route(parent));
	struct tb_port *down = tb_switch_downstream_port(sw);
	struct tb_test_tmu_node *before;
	u32 *peer_before;

	if (usb3_up)
		sw->ports[12].config.type = TB_TYPE_USB3_UP;
	before = kunit_kmalloc(test, sizeof(*before), GFP_KERNEL);
	peer_before = kunit_kmalloc(test, sizeof(peer->port[0]), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, before);
	KUNIT_ASSERT_NOT_NULL(test, peer_before);
	memcpy(before, node, sizeof(*before));
	memcpy(peer_before, peer->port[down->port], sizeof(peer->port[0]));
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, parent->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_OFF);
	KUNIT_EXPECT_EQ(test, sw->clx, TB_TEST_CLX);
	KUNIT_EXPECT_MEMEQ(test, node, before, sizeof(*before));
	KUNIT_EXPECT_MEMEQ(test, peer->port[down->port], peer_before, sizeof(peer->port[0]));
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_nonparticipant(struct kunit *test)
{
	tb_test_dp_tmu_nonparticipant_common(test, false);
}

static void tb_test_dp_tmu_nonparticipant_usb3_up(struct kunit *test)
{
	tb_test_dp_tmu_nonparticipant_common(test, true);
}

/* Supply real capability headers and let TMU initialization discover them. */
static void tb_test_tmu_startup_regs(struct tb_test_tmu *ctx,
				     struct tb_switch *sw, bool non_tsp,
				     unsigned int version)
{
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, tb_route(sw));
	struct tb_port *port;

	sw->config.enabled = 1;
	sw->config.first_cap_offset = TB_TEST_TMU_CAP;
	sw->config.thunderbolt_version = FIELD_PREP(USB4_VERSION_MAJOR_MASK, version);
	memset(&sw->tmu, 0, sizeof(sw->tmu));
	if (non_tsp) {
		memset(node->router, 0, sizeof(node->router));
		memset(node->port, 0, sizeof(node->port));
		node->router[TB_TEST_TMU_CAP] = TMU_RTR_CS_0_TSNS |
			FIELD_PREP(TMU_RTR_CS_0_FREQ_WIND_MASK, 800);
	}
	node->router[TB_TEST_TMU_CAP] |= TB_SWITCH_CAP_TMU << 8;
	tb_switch_for_each_port(sw, port) {
		port->config.first_cap_offset = TB_TEST_TMU_CAP;
		port->cap_tmu = 0;
		node->port[port->port][TB_TEST_TMU_CAP] = TB_PORT_CAP_TIME1 << 8;
		if (non_tsp)
			port->config.type = TB_TYPE_INACTIVE;
	}
	if (non_tsp) {
		tb_upstream_port(sw)->config.type = TB_TYPE_PORT;
		sw->ports[12].config.type = TB_TYPE_USB3_UP;
	}
}

static void tb_test_tmu_startup_off(struct kunit *test, struct tb_switch *sw)
{
	KUNIT_EXPECT_TRUE(test, sw->tmu.unsupported);
	KUNIT_EXPECT_EQ(test, sw->tmu.cap, TB_TEST_TMU_CAP);
	KUNIT_EXPECT_EQ(test, tb_upstream_port(sw)->cap_tmu, TB_TEST_TMU_CAP);
	KUNIT_EXPECT_FALSE(test, sw->tmu.has_ucap);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_OFF);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode_request, TB_SWITCH_TMU_MODE_OFF);
	KUNIT_EXPECT_FALSE(test, tb_switch_tmu_is_enabled(sw));
}

static const unsigned int tb_test_tmu_startup_versions[] = { 1, 2 };

static void tb_test_tmu_startup_desc(const unsigned int *version, char *desc)
{
	snprintf(desc, KUNIT_PARAM_DESC_SIZE, "USB4_v%u", *version);
}

KUNIT_ARRAY_PARAM(tb_test_tmu_startup, tb_test_tmu_startup_versions,
		  tb_test_tmu_startup_desc);

static void tb_test_tmu_non_tsp_startup(struct kunit *test)
{
	unsigned int version = *(unsigned int *)test->param_value;
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child_pm(test, ctx, 1, version == 1);
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, 1);
	struct tb_test_tmu_node *parent = ctx->nodes[0];
	struct tb_test_tmu_node *before, *parent_before;
	struct tb_port *down = tb_switch_downstream_port(sw);

	ctx->legacy_compat = true; /* Startup does not own a DP transaction. */
	tb_test_tmu_startup_regs(ctx, ctx->root, false, version);
	tb_test_tmu_startup_regs(ctx, sw, true, version);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(ctx->root), 0);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(sw), 0);
	KUNIT_ASSERT_EQ(test, ctx->writes, 0);
	tb_test_tmu_startup_off(test, sw);
	before = kunit_kmalloc(test, sizeof(*before), GFP_KERNEL);
	parent_before = kunit_kmalloc(test, sizeof(*parent_before), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, before);
	KUNIT_ASSERT_NOT_NULL(test, parent_before);
	memcpy(before, node, sizeof(*before));
	memcpy(parent_before, parent, sizeof(*parent_before));
	parent_before->port[down->port][TB_TEST_TMU_CAP + TMU_ADP_CS_6] |=
		TMU_ADP_CS_6_DTS;

	KUNIT_EXPECT_EQ(test, tb_test_enable_tmu(sw, true), 0);
	KUNIT_EXPECT_EQ(test, ctx->writes, 1);
	KUNIT_EXPECT_MEMEQ(test, node, before, sizeof(*before));
	KUNIT_EXPECT_MEMEQ(test, parent, parent_before, sizeof(*parent));
	tb_test_tmu_startup_off(test, sw);

	/* Reinspect after resume and restore the parent port if hardware reset. */
	parent->port[down->port][TB_TEST_TMU_CAP + TMU_ADP_CS_6] &= ~TMU_ADP_CS_6_DTS;
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(sw), 0);
	KUNIT_EXPECT_EQ(test, tb_test_enable_tmu(sw, false), 0);
	KUNIT_EXPECT_EQ(test, ctx->writes, 2);
	KUNIT_EXPECT_MEMEQ(test, node, before, sizeof(*before));
	KUNIT_EXPECT_MEMEQ(test, parent, parent_before, sizeof(*parent));

	/* Suspend/removal must also avoid read-only child registers. */
	sw->is_unplugged = true;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_disable(sw), 0);
	KUNIT_EXPECT_EQ(test, ctx->writes, 3);
	KUNIT_EXPECT_MEMEQ(test, node, before, sizeof(*before));
	KUNIT_EXPECT_MEMEQ(test, parent, parent_before, sizeof(*parent));
}

static void tb_test_tmu_non_tsp_startup_error(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_port *down = tb_switch_downstream_port(sw);
	struct tb_test_tmu_node *parent = ctx->nodes[0];

	ctx->legacy_compat = true;
	tb_test_tmu_startup_regs(ctx, ctx->root, false, 2);
	tb_test_tmu_startup_regs(ctx, sw, true, 2);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(ctx->root), 0);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(sw), 0);
	ctx->fail = ctx->root;
	ctx->fault = TB_TEST_TMU_QUIESCE;
	KUNIT_EXPECT_EQ(test, tb_test_enable_tmu(sw, true), -EIO);
	KUNIT_EXPECT_TRUE(test, ctx->fault_fired);
	KUNIT_EXPECT_EQ(test, parent->port[down->port][TB_TEST_TMU_CAP + TMU_ADP_CS_6] &
			TMU_ADP_CS_6_DTS, 0);
	tb_test_tmu_startup_off(test, sw);
	KUNIT_EXPECT_EQ(test, tb_test_enable_tmu(sw, true), 0);
	KUNIT_EXPECT_EQ(test, ctx->writes, 2);

	down->cap_tmu = 0;
	KUNIT_EXPECT_EQ(test, tb_test_enable_tmu(sw, false), -ENODEV);
	KUNIT_EXPECT_EQ(test, ctx->writes, 2);
	down->cap_tmu = TB_TEST_TMU_CAP;
	ctx->root->is_unplugged = true;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_disable(sw), -ENODEV);
	KUNIT_EXPECT_EQ(test, ctx->writes, 2);
}

static void tb_test_tmu_non_tsp_init_error(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	unsigned int mode;

	ctx->legacy_compat = true;
	tb_test_tmu_startup_regs(ctx, sw, true, 2);
	ctx->fail = sw;
	ctx->fail_read = true;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_init(sw), -EIO);
	KUNIT_EXPECT_FALSE(test, sw->tmu.unsupported);
	KUNIT_EXPECT_EQ(test, sw->tmu.cap, 0);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(sw), 0);

	/* A failed capability reread must not lose positive TSNS protection. */
	ctx->fail_read = true;
	ctx->read_fail_after = 1;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_init(sw), -EIO);
	tb_test_tmu_startup_off(test, sw);
	for (mode = TB_SWITCH_TMU_MODE_LOWRES;
	     mode <= TB_SWITCH_TMU_MODE_MEDRES_ENHANCED_UNI; mode++)
		KUNIT_EXPECT_EQ(test, tb_switch_tmu_configure(sw, mode), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_configure(sw, TB_SWITCH_TMU_MODE_OFF), 0);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_enable(sw), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_start_bi(sw), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_post_time(sw), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	sw->is_unplugged = true;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_init(sw), -ENODEV);
	tb_test_tmu_startup_off(test, sw);
}

static void tb_test_tmu_non_tsp_legacy_parent(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_port *down = tb_switch_downstream_port(sw);

	ctx->legacy_compat = true;
	tb_test_tmu_startup_regs(ctx, ctx->root, false, 0);
	tb_test_tmu_startup_regs(ctx, sw, true, 2);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(ctx->root), 0);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(sw), 0);
	KUNIT_EXPECT_EQ(test, tb_test_enable_tmu(sw, true), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_disable(sw), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	tb_test_tmu_startup_off(test, sw);

	ctx->root->config.thunderbolt_version = FIELD_PREP(USB4_VERSION_MAJOR_MASK, 1);
	down->cap_usb4 = 0;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_disable(sw), -EOPNOTSUPP);
	down->cap_usb4 = TB_TEST_USB4_CAP;
	down->config.type = TB_TYPE_PCIE_DOWN;
	KUNIT_EXPECT_EQ(test, tb_switch_tmu_disable(sw), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
}

static void tb_test_tmu_non_tsp_enumeration_admission(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *parent = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *sw = tb_test_tmu_child_parent(test, ctx, parent, 0x301, true);
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, tb_route(sw));

	ctx->legacy_compat = true;
	tb_test_tmu_startup_regs(ctx, ctx->root, false, 1);
	tb_test_tmu_startup_regs(ctx, parent, false, 1);
	tb_test_tmu_startup_regs(ctx, sw, true, 1);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(ctx->root), 0);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(parent), 0);
	pm_runtime_disable(&sw->dev);
	KUNIT_ASSERT_EQ(test, pm_runtime_set_suspended(&sw->dev), 0);
	pm_runtime_enable(&sw->dev);
	KUNIT_ASSERT_GE(test, pm_runtime_resume_and_get(&sw->dev), 0);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(sw), 0);
	KUNIT_ASSERT_EQ(test, tb_test_enable_tmu(sw, true), 0);
	pm_runtime_put(&sw->dev);
	tb_test_tmu_startup_off(test, sw);
	KUNIT_ASSERT_EQ(test, ctx->writes, 1);

	/* This exclusion now consumes state produced by real initialization. */
	node->nonparticipant = true;
	ctx->legacy_compat = false;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, parent->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	tb_test_tmu_startup_off(test, sw);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_tmu_supported_startup(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	unsigned int version = *(unsigned int *)test->param_value;

	ctx->legacy_compat = true;
	tb_test_tmu_startup_regs(ctx, ctx->root, false, version);
	tb_test_tmu_startup_regs(ctx, sw, false, version);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(ctx->root), 0);
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(sw), 0);
	KUNIT_EXPECT_FALSE(test, sw->tmu.unsupported);
	KUNIT_EXPECT_EQ(test, tb_test_enable_tmu(sw, true), 0);
	KUNIT_EXPECT_TRUE(test, tb_switch_tmu_is_enabled(sw));
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, version == 2 ?
		TB_SWITCH_TMU_MODE_MEDRES_ENHANCED_UNI : TB_SWITCH_TMU_MODE_LOWRES);
}

static void tb_test_tmu_legacy_startup(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, 1);

	ctx->legacy_compat = true;
	tb_test_tmu_startup_regs(ctx, sw, false, 0);
	/* TSNS has no meaning for a pre-USB4 router. */
	node->router[TB_TEST_TMU_CAP] |= TMU_RTR_CS_0_TSNS;
	KUNIT_ASSERT_EQ(test, tb_switch_tmu_init(sw), 0);
	KUNIT_EXPECT_FALSE(test, sw->tmu.unsupported);
	KUNIT_EXPECT_EQ(test, tb_test_enable_tmu(sw, true), 0);
	KUNIT_EXPECT_TRUE(test, tb_switch_tmu_is_enabled(sw));
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_LOWRES);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
}

enum tb_test_tmu_nonparticipant_case {
	TB_TEST_TMU_SELECTED_TSNS,
	TB_TEST_TMU_PEER_ENABLED,
	TB_TEST_TMU_SUPPORTED_OFF,
	TB_TEST_TMU_NONLEAF_TSNS,
	TB_TEST_TMU_PCIE_TSNS,
	TB_TEST_TMU_USB3_DOWN_TSNS,
	TB_TEST_TMU_PEER_UNCONNECTED,
	TB_TEST_TMU_HELD_TSNS,
};

static const enum tb_test_tmu_nonparticipant_case tb_test_tmu_nonparticipant_cases[] = {
	TB_TEST_TMU_SELECTED_TSNS, TB_TEST_TMU_PEER_ENABLED, TB_TEST_TMU_SUPPORTED_OFF,
	TB_TEST_TMU_NONLEAF_TSNS, TB_TEST_TMU_PCIE_TSNS, TB_TEST_TMU_USB3_DOWN_TSNS,
	TB_TEST_TMU_PEER_UNCONNECTED, TB_TEST_TMU_HELD_TSNS,
};

static void tb_test_tmu_nonparticipant_desc(const enum tb_test_tmu_nonparticipant_case *param,
					    char *desc)
{
	snprintf(desc, KUNIT_PARAM_DESC_SIZE, "nonparticipant-%u", *param);
}

KUNIT_ARRAY_PARAM(tb_test_tmu_nonparticipant, tb_test_tmu_nonparticipant_cases,
		  tb_test_tmu_nonparticipant_desc);

static void tb_test_dp_tmu_nonparticipant_scope(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *parent = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *sw = tb_test_tmu_nonparticipant_leaf(test, ctx, parent);
	struct tb_test_tmu_node *node = tb_test_tmu_node(ctx, tb_route(sw));
	struct tb_test_tmu_node *peer = tb_test_tmu_node(ctx, tb_route(parent));
	struct tb_port *down = tb_switch_downstream_port(sw);
	enum tb_test_tmu_nonparticipant_case param =
		*(enum tb_test_tmu_nonparticipant_case *)test->param_value;
	int ret = -EOPNOTSUPP;

	switch (param) {
	case TB_TEST_TMU_SELECTED_TSNS:
		ctx->out = &sw->ports[13];
		break;
	case TB_TEST_TMU_PEER_ENABLED:
		peer->port[down->port][TB_TEST_TMU_CAP + TMU_ADP_CS_6] = 0;
		ret = -EIO;
		break;
	case TB_TEST_TMU_SUPPORTED_OFF:
		node->router[TB_TEST_TMU_CAP] &= ~TMU_RTR_CS_0_TSNS;
		ret = -EIO;
		break;
	case TB_TEST_TMU_NONLEAF_TSNS:
		sw->ports[3].config.type = TB_TYPE_PORT;
		break;
	case TB_TEST_TMU_PCIE_TSNS:
		sw->ports[9].config.type = TB_TYPE_PCIE_UP;
		break;
	case TB_TEST_TMU_USB3_DOWN_TSNS:
		sw->ports[12].config.type = TB_TYPE_USB3_DOWN;
		break;
	case TB_TEST_TMU_PEER_UNCONNECTED:
		down->remote = NULL;
		ret = -ENOTCONN;
		break;
	case TB_TEST_TMU_HELD_TSNS:
		sw->tmu.disruption_held = true;
		ret = -EBUSY;
		break;
	}
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), ret);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	if (param == TB_TEST_TMU_PEER_ENABLED) {
		peer->port[down->port][TB_TEST_TMU_CAP + TMU_ADP_CS_6] = TMU_ADP_CS_6_DTS;
		KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	}
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_nonparticipant_read_retry(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *parent = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *sw = tb_test_tmu_nonparticipant_leaf(test, ctx, parent);

	ctx->fail = sw;
	ctx->fail_read = true;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	tb_test_tmu_balanced(test, ctx);
}

static struct tb_port *tb_test_tmu_xdomain(struct kunit *test, struct tb_test_tmu *ctx)
{
	struct tb_xdomain *xd = kunit_kzalloc(test, sizeof(*xd), GFP_KERNEL);
	struct tb_port *port = &ctx->root->ports[3];

	KUNIT_ASSERT_NOT_NULL(test, xd);
	port->xdomain = xd;
	ctx->legacy_compat = true;
	return port;
}

static void tb_test_dp_tmu_xdomain_inactive(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_port *port = tb_test_tmu_xdomain(test, ctx);
	u32 *before = kunit_kmalloc(test, sizeof(ctx->nodes[0]->port[0]), GFP_KERNEL);

	KUNIT_ASSERT_NOT_NULL(test, before);
	memcpy(before, ctx->nodes[0]->port[port->port], sizeof(ctx->nodes[0]->port[0]));
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, sw->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	KUNIT_EXPECT_MEMEQ(test, ctx->nodes[0]->port[port->port], before,
			   sizeof(ctx->nodes[0]->port[0]));
	tb_test_tmu_balanced(test, ctx);
}

enum tb_test_tmu_xdomain_case {
	TB_TEST_TMU_XDOMAIN_IDE,
	TB_TEST_TMU_XDOMAIN_TD,
	TB_TEST_TMU_XDOMAIN_IDTR,
	TB_TEST_TMU_XDOMAIN_IDTI,
	TB_TEST_TMU_XDOMAIN_UNKNOWN,
};

static const enum tb_test_tmu_xdomain_case tb_test_tmu_xdomain_cases[] = {
	TB_TEST_TMU_XDOMAIN_IDE, TB_TEST_TMU_XDOMAIN_TD, TB_TEST_TMU_XDOMAIN_IDTR,
	TB_TEST_TMU_XDOMAIN_IDTI, TB_TEST_TMU_XDOMAIN_UNKNOWN,
};

static void tb_test_tmu_xdomain_desc(const enum tb_test_tmu_xdomain_case *param, char *desc)
{
	snprintf(desc, KUNIT_PARAM_DESC_SIZE, "xdomain-%u", *param);
}

KUNIT_ARRAY_PARAM(tb_test_tmu_xdomain, tb_test_tmu_xdomain_cases, tb_test_tmu_xdomain_desc);

static void tb_test_dp_tmu_xdomain_scope(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_port *port;
	enum tb_test_tmu_xdomain_case param = *(enum tb_test_tmu_xdomain_case *)test->param_value;
	int ret = -EOPNOTSUPP;

	tb_test_tmu_child(test, ctx, 1);
	port = tb_test_tmu_xdomain(test, ctx);
	switch (param) {
	case TB_TEST_TMU_XDOMAIN_IDE:
		ctx->nodes[0]->router[TB_TEST_TMU_CAP] |= TMU_RTR_CS_0_IDE;
		break;
	case TB_TEST_TMU_XDOMAIN_TD:
		ctx->nodes[0]->router[TB_TEST_TMU_CAP] |= TMU_RTR_CS_0_TD;
		ret = -EBUSY;
		break;
	case TB_TEST_TMU_XDOMAIN_IDTR:
		ctx->nodes[0]->port[port->port][TB_TEST_TMU_CAP + TMU_ADP_CS_3] |=
			TMU_ADP_CS_3_IDTR;
		break;
	case TB_TEST_TMU_XDOMAIN_IDTI:
		ctx->nodes[0]->port[port->port][TB_TEST_TMU_CAP + TMU_ADP_CS_3] |=
			TMU_ADP_CS_3_IDTI;
		break;
	case TB_TEST_TMU_XDOMAIN_UNKNOWN:
		port->cap_tmu = 0;
		break;
	}
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), ret);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_xdomain_partial_write(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	unsigned int writes;

	tb_test_tmu_xdomain(test, ctx);
	ctx->fault = TB_TEST_TMU_FILTER;
	ctx->fail = sw;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_TRUE(test, ctx->fault_fired);
	writes = ctx->writes;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, writes);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_required_failed_compat(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *first = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *deep = tb_test_tmu_child_parent(test, ctx, first, 0x301, true);
	struct tb_switch *legacy = tb_test_tmu_child(test, ctx, 3);

	legacy->config.thunderbolt_version = 0;
	legacy->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_BI;
	legacy->tmu.mode_request = legacy->tmu.mode;
	deep->tmu.mode = TB_SWITCH_TMU_MODE_OFF;
	ctx->out = &deep->ports[13];
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_required_read_compat(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *legacy = tb_test_tmu_child(test, ctx, 3);

	ctx->legacy_compat = true;
	legacy->config.thunderbolt_version = 0;
	legacy->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_BI;
	legacy->tmu.mode_request = legacy->tmu.mode;
	ctx->fail = sw;
	ctx->fail_read = true;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EIO);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_deep_lowres_compat(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *first = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *deep = tb_test_tmu_child_parent(test, ctx, first, 0x301, true);
	struct tb_switch *legacy = tb_test_tmu_child(test, ctx, 3);

	legacy->config.thunderbolt_version = 0;
	ctx->out = &deep->ports[13];
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_path_incomplete(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	struct tb_port *down = tb_switch_downstream_port(sw);

	down->remote = NULL;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), -ENOTCONN);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	down->remote = tb_upstream_port(sw);
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_tmu_affected_hifi_sibling(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *first = tb_test_tmu_child(test, ctx, 1);
	struct tb_switch *sibling = tb_test_tmu_child(test, ctx, 3);

	sibling->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_UNI;
	sibling->tmu.mode_request = sibling->tmu.mode;
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), 0);
	KUNIT_EXPECT_EQ(test, first->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	KUNIT_EXPECT_EQ(test, sibling->tmu.mode, TB_SWITCH_TMU_MODE_HIFI_UNI);
	KUNIT_EXPECT_EQ(test, ctx->waits, 1);
	tb_test_tmu_balanced(test, ctx);
}

enum tb_test_tmu_required_cap_case {
	TB_TEST_TMU_REQUIRED_CHILD_NO_CAP,
	TB_TEST_TMU_REQUIRED_ROOT_NO_CAP,
	TB_TEST_TMU_REQUIRED_LEGACY_NO_CAP,
	TB_TEST_TMU_UNRELATED_NO_CAP,
};

static const enum tb_test_tmu_required_cap_case tb_test_tmu_required_cap_cases[] = {
	TB_TEST_TMU_REQUIRED_CHILD_NO_CAP, TB_TEST_TMU_REQUIRED_ROOT_NO_CAP,
	TB_TEST_TMU_REQUIRED_LEGACY_NO_CAP, TB_TEST_TMU_UNRELATED_NO_CAP,
};

static void tb_test_tmu_required_cap_desc(const enum tb_test_tmu_required_cap_case *param,
					  char *desc)
{
	snprintf(desc, KUNIT_PARAM_DESC_SIZE, "required-cap-%u", *param);
}

KUNIT_ARRAY_PARAM(tb_test_tmu_required_cap, tb_test_tmu_required_cap_cases,
		  tb_test_tmu_required_cap_desc);

static void tb_test_dp_tmu_required_cap_noop(struct kunit *test)
{
	struct tb_test_tmu *ctx = tb_test_tmu_init(test);
	struct tb_switch *sw = tb_test_tmu_child(test, ctx, 1);
	enum tb_test_tmu_required_cap_case param =
		*(enum tb_test_tmu_required_cap_case *)test->param_value;
	int ret = -EOPNOTSUPP;

	ctx->root->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_BI;
	ctx->root->tmu.mode_request = ctx->root->tmu.mode;
	sw->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_UNI;
	sw->tmu.mode_request = sw->tmu.mode;
	switch (param) {
	case TB_TEST_TMU_REQUIRED_CHILD_NO_CAP:
		sw->tmu.cap = 0;
		sw->tmu.mode = TB_SWITCH_TMU_MODE_OFF;
		sw->tmu.mode_request = sw->tmu.mode;
		break;
	case TB_TEST_TMU_REQUIRED_ROOT_NO_CAP:
		ctx->root->tmu.cap = 0;
		break;
	case TB_TEST_TMU_REQUIRED_LEGACY_NO_CAP:
		sw->config.thunderbolt_version = 0;
		sw->tmu.cap = 0;
		sw->tmu.mode = TB_SWITCH_TMU_MODE_OFF;
		sw->tmu.mode_request = sw->tmu.mode;
		ret = 0;
		break;
	case TB_TEST_TMU_UNRELATED_NO_CAP: {
		struct tb_switch *peer = tb_test_tmu_child(test, ctx, 3);

		peer->tmu.cap = 0;
		peer->tmu.mode = TB_SWITCH_TMU_MODE_HIFI_UNI;
		peer->tmu.mode_request = peer->tmu.mode;
		ret = 0;
		break;
	}
	}
	KUNIT_EXPECT_EQ(test, tb_test_tmu_prepare(ctx), ret);
	KUNIT_EXPECT_EQ(test, ctx->writes, 0);
	KUNIT_EXPECT_EQ(test, ctx->waits, 0);
	tb_test_tmu_balanced(test, ctx);
}

static void tb_test_dp_bandwidth_available(struct kunit *test)
{
	struct tb_switch *host, *dock, *dev;
	struct tb_port *in, *out;

	host = alloc_host(test);
	KUNIT_ASSERT_NOT_NULL(test, host);
	dock = alloc_dev_default(test, host, 0x1, true);
	KUNIT_ASSERT_NOT_NULL(test, dock);
	dev = alloc_dev_with_dpin(test, dock, 0x701, true);
	KUNIT_ASSERT_NOT_NULL(test, dev);

	host->generation = 3;
	dock->generation = 3;
	dev->generation = 3;
	in = &host->ports[5];
	out = &dock->ports[13];
	KUNIT_EXPECT_FALSE(test, tb_dp_bandwidth_available(in, out, 36000, 0));
	KUNIT_EXPECT_TRUE(test, tb_dp_bandwidth_available(in, out, 0, 1296));

	in = &dev->ports[13];
	KUNIT_EXPECT_FALSE(test, tb_dp_bandwidth_available(in, out, 0, 36000));
	KUNIT_EXPECT_TRUE(test, tb_dp_bandwidth_available(in, out, 1296, 0));

	/* Legacy paths do not exchange capabilities. */
	dock->generation = 1;
	KUNIT_EXPECT_TRUE(test, tb_dp_bandwidth_available(in, out, 0, 0));
}

static void tb_test_dp_granularity(struct kunit *test)
{
	struct tb_switch *host, *dock, *dev;
	struct tb_port *in, *out;

	host = alloc_host_usb4(test);
	KUNIT_ASSERT_NOT_NULL(test, host);
	dock = alloc_dev_usb4(test, host, 0x1, true);
	KUNIT_ASSERT_NOT_NULL(test, dock);
	dev = alloc_dev_usb4(test, dock, 0x301, true);
	KUNIT_ASSERT_NOT_NULL(test, dev);
	in = &host->ports[5];
	out = &dev->ports[14];

	/* A busy Gen 4 path can later report more than 255 quarter units. */
	dock->link_speed = 40;
	dev->link_speed = 40;
	KUNIT_EXPECT_EQ(test, tb_dp_granularity(in, out, 25920), 500);
	KUNIT_EXPECT_EQ(test, tb_dp_granularity(in, out, 108000), 500);

	/* A Gen 3 hop limits the estimate in either position. */
	dock->link_speed = 20;
	KUNIT_EXPECT_EQ(test, tb_dp_granularity(in, out, 36000), 250);
	dock->link_speed = 40;
	dev->link_speed = 20;
	KUNIT_EXPECT_EQ(test, tb_dp_granularity(in, out, 36000), 250);

	/* Requested bandwidth rounds up even when the estimate rounds down. */
	KUNIT_EXPECT_EQ(test, tb_dp_granularity(in, out, 63750), 250);
	KUNIT_EXPECT_EQ(test, tb_dp_granularity(in, out, 63751), 500);
	KUNIT_EXPECT_EQ(test, tb_dp_granularity(in, out, 77575), 500);
	KUNIT_EXPECT_EQ(test, tb_dp_granularity(in, out, 127501), 1000);
}

static void tb_test_tunnel_dp(struct kunit *test)
{
	struct tb_switch *host, *dev;
	struct tb_port *in, *out;
	struct tb_tunnel *tunnel;

	/*
	 * Create DP tunnel between Host and Device
	 *
	 *   [Host]
	 *   1 |
	 *   1 |
	 *  [Device]
	 */
	host = alloc_host(test);
	dev = alloc_dev_default(test, host, 0x3, true);

	in = &host->ports[5];
	out = &dev->ports[13];

	tunnel = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0,
				    tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->type, TB_TUNNEL_DP);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->src_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->dst_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, 3);
	KUNIT_ASSERT_EQ(test, tunnel->paths[0]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].in_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[1].out_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->paths[1]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[0].in_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[1].out_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->paths[2]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[2]->hops[0].in_port, out);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[2]->hops[1].out_port, in);
	tb_tunnel_put(tunnel);
}

static void tb_test_tunnel_dp_chain(struct kunit *test)
{
	struct tb_switch *host, *dev1, *dev4;
	struct tb_port *in, *out;
	struct tb_tunnel *tunnel;

	/*
	 * Create DP tunnel from Host DP IN to Device #4 DP OUT.
	 *
	 *           [Host]
	 *            1 |
	 *            1 |
	 *         [Device #1]
	 *       3 /   | 5  \ 7
	 *      1 /    |     \ 1
	 * [Device #2] |    [Device #4]
	 *             | 1
	 *         [Device #3]
	 */
	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	alloc_dev_default(test, dev1, 0x301, true);
	alloc_dev_default(test, dev1, 0x501, true);
	dev4 = alloc_dev_default(test, dev1, 0x701, true);

	in = &host->ports[5];
	out = &dev4->ports[14];

	tunnel = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0,
				    tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->type, TB_TUNNEL_DP);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->src_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->dst_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, 3);
	KUNIT_ASSERT_EQ(test, tunnel->paths[0]->path_length, 3);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].in_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[2].out_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->paths[1]->path_length, 3);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[0].in_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[2].out_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->paths[2]->path_length, 3);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[2]->hops[0].in_port, out);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[2]->hops[2].out_port, in);
	tb_tunnel_put(tunnel);
}

static void tb_test_tunnel_dp_tree(struct kunit *test)
{
	struct tb_switch *host, *dev1, *dev2, *dev3, *dev5;
	struct tb_port *in, *out;
	struct tb_tunnel *tunnel;

	/*
	 * Create DP tunnel from Device #2 DP IN to Device #5 DP OUT.
	 *
	 *          [Host]
	 *           3 |
	 *           1 |
	 *         [Device #1]
	 *       3 /   | 5  \ 7
	 *      1 /    |     \ 1
	 * [Device #2] |    [Device #4]
	 *             | 1
	 *         [Device #3]
	 *             | 5
	 *             | 1
	 *         [Device #5]
	 */
	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x3, true);
	dev2 = alloc_dev_with_dpin(test, dev1, 0x303, true);
	dev3 = alloc_dev_default(test, dev1, 0x503, true);
	alloc_dev_default(test, dev1, 0x703, true);
	dev5 = alloc_dev_default(test, dev3, 0x50503, true);

	in = &dev2->ports[13];
	out = &dev5->ports[13];

	tunnel = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0,
				    tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->type, TB_TUNNEL_DP);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->src_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->dst_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, 3);
	KUNIT_ASSERT_EQ(test, tunnel->paths[0]->path_length, 4);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].in_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[3].out_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->paths[1]->path_length, 4);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[0].in_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[3].out_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->paths[2]->path_length, 4);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[2]->hops[0].in_port, out);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[2]->hops[3].out_port, in);
	tb_tunnel_put(tunnel);
}

static void tb_test_tunnel_dp_max_length(struct kunit *test)
{
	struct tb_switch *host, *dev1, *dev2, *dev3, *dev4, *dev5, *dev6;
	struct tb_switch *dev7, *dev8, *dev9, *dev10, *dev11, *dev12;
	struct tb_port *in, *out;
	struct tb_tunnel *tunnel;

	/*
	 * Creates DP tunnel from Device #6 to Device #12.
	 *
	 *          [Host]
	 *         1 /  \ 3
	 *        1 /    \ 1
	 * [Device #1]   [Device #7]
	 *     3 |           | 3
	 *     1 |           | 1
	 * [Device #2]   [Device #8]
	 *     3 |           | 3
	 *     1 |           | 1
	 * [Device #3]   [Device #9]
	 *     3 |           | 3
	 *     1 |           | 1
	 * [Device #4]   [Device #10]
	 *     3 |           | 3
	 *     1 |           | 1
	 * [Device #5]   [Device #11]
	 *     3 |           | 3
	 *     1 |           | 1
	 * [Device #6]   [Device #12]
	 */
	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	dev2 = alloc_dev_default(test, dev1, 0x301, true);
	dev3 = alloc_dev_default(test, dev2, 0x30301, true);
	dev4 = alloc_dev_default(test, dev3, 0x3030301, true);
	dev5 = alloc_dev_default(test, dev4, 0x303030301, true);
	dev6 = alloc_dev_with_dpin(test, dev5, 0x30303030301, true);
	dev7 = alloc_dev_default(test, host, 0x3, true);
	dev8 = alloc_dev_default(test, dev7, 0x303, true);
	dev9 = alloc_dev_default(test, dev8, 0x30303, true);
	dev10 = alloc_dev_default(test, dev9, 0x3030303, true);
	dev11 = alloc_dev_default(test, dev10, 0x303030303, true);
	dev12 = alloc_dev_default(test, dev11, 0x30303030303, true);

	in = &dev6->ports[13];
	out = &dev12->ports[13];

	tunnel = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0,
				    tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->type, TB_TUNNEL_DP);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->src_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->dst_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, 3);
	KUNIT_ASSERT_EQ(test, tunnel->paths[0]->path_length, 13);
	/* First hop */
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].in_port, in);
	/* Middle */
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[6].in_port,
			    &host->ports[1]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[6].out_port,
			    &host->ports[3]);
	/* Last */
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[12].out_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->paths[1]->path_length, 13);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[0].in_port, in);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[6].in_port,
			    &host->ports[1]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[6].out_port,
			    &host->ports[3]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[12].out_port, out);
	KUNIT_ASSERT_EQ(test, tunnel->paths[2]->path_length, 13);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[2]->hops[0].in_port, out);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[2]->hops[6].in_port,
			    &host->ports[3]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[2]->hops[6].out_port,
			    &host->ports[1]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[2]->hops[12].out_port, in);
	tb_tunnel_put(tunnel);
}

static void tb_test_tunnel_3dp(struct kunit *test)
{
	struct tb_switch *host, *dev1, *dev2, *dev3, *dev4, *dev5;
	struct tb_port *in1, *in2, *in3, *out1, *out2, *out3;
	struct tb_tunnel *tunnel1, *tunnel2, *tunnel3;

	/*
	 * Create 3 DP tunnels from Host to Devices #2, #5 and #4.
	 *
	 *          [Host]
	 *           3 |
	 *           1 |
	 *         [Device #1]
	 *       3 /   | 5  \ 7
	 *      1 /    |     \ 1
	 * [Device #2] |    [Device #4]
	 *             | 1
	 *         [Device #3]
	 *             | 5
	 *             | 1
	 *         [Device #5]
	 */
	host = alloc_host_br(test);
	dev1 = alloc_dev_default(test, host, 0x3, true);
	dev2 = alloc_dev_default(test, dev1, 0x303, true);
	dev3 = alloc_dev_default(test, dev1, 0x503, true);
	dev4 = alloc_dev_default(test, dev1, 0x703, true);
	dev5 = alloc_dev_default(test, dev3, 0x50503, true);

	in1 = &host->ports[5];
	in2 = &host->ports[6];
	in3 = &host->ports[10];

	out1 = &dev2->ports[13];
	out2 = &dev5->ports[13];
	out3 = &dev4->ports[14];

	tunnel1 = tb_tunnel_alloc_dp(NULL, in1, out1, 1, 0, 0,
				     tb_test_dp_tunnel_active);
	KUNIT_ASSERT_TRUE(test, tunnel1 != NULL);
	KUNIT_EXPECT_EQ(test, tunnel1->type, TB_TUNNEL_DP);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->src_port, in1);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->dst_port, out1);
	KUNIT_ASSERT_EQ(test, tunnel1->npaths, 3);
	KUNIT_ASSERT_EQ(test, tunnel1->paths[0]->path_length, 3);

	tunnel2 = tb_tunnel_alloc_dp(NULL, in2, out2, 1, 0, 0,
				     tb_test_dp_tunnel_active);
	KUNIT_ASSERT_TRUE(test, tunnel2 != NULL);
	KUNIT_EXPECT_EQ(test, tunnel2->type, TB_TUNNEL_DP);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->src_port, in2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->dst_port, out2);
	KUNIT_ASSERT_EQ(test, tunnel2->npaths, 3);
	KUNIT_ASSERT_EQ(test, tunnel2->paths[0]->path_length, 4);

	tunnel3 = tb_tunnel_alloc_dp(NULL, in3, out3, 1, 0, 0,
				     tb_test_dp_tunnel_active);
	KUNIT_ASSERT_TRUE(test, tunnel3 != NULL);
	KUNIT_EXPECT_EQ(test, tunnel3->type, TB_TUNNEL_DP);
	KUNIT_EXPECT_PTR_EQ(test, tunnel3->src_port, in3);
	KUNIT_EXPECT_PTR_EQ(test, tunnel3->dst_port, out3);
	KUNIT_ASSERT_EQ(test, tunnel3->npaths, 3);
	KUNIT_ASSERT_EQ(test, tunnel3->paths[0]->path_length, 3);

	tb_tunnel_put(tunnel3);
	tb_tunnel_put(tunnel2);
	tb_tunnel_put(tunnel1);
}

static void tb_test_dp_tunnel_output(struct kunit *test)
{
	struct tb_switch *host, *dock, *display;
	struct tb_port *in, *outputs[2];
	struct list_head *tunnels;
	struct tb *tb;
	int i, j;

	host = alloc_host(test);
	dock = alloc_dev_default(test, host, 0x1, true);
	display = alloc_dev_default(test, dock, 0x701, true);
	tb = tb_test_alloc_domain(test, host, &tunnels);
	KUNIT_ASSERT_NOT_NULL(test, tb);

	in = &host->ports[5];
	outputs[0] = &dock->ports[13];
	outputs[1] = &display->ports[14];

	/* Reuse the same input for a direct and then a chained output. */
	for (i = 0; i < ARRAY_SIZE(outputs); i++) {
		struct tb_port *out = outputs[i];
		struct tb_tunnel *tunnel;

		tunnel = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0,
					    tb_test_dp_tunnel_active);
		KUNIT_ASSERT_NOT_NULL(test, tunnel);

		mutex_lock(&tb->lock);
		list_add_tail(&tunnel->list, tunnels);
		KUNIT_EXPECT_NULL(test, tb_dp_tunnel_output(tb, in));

		/* The PHY can be prepared while waiting for DPRX. */
		tunnel->state = TB_TUNNEL_ACTIVATING;
		for (j = 0; j < tunnel->npaths; j++) {
			KUNIT_EXPECT_NULL(test, tb_dp_tunnel_output(tb, in));
			tunnel->paths[j]->activated = true;
		}
		KUNIT_EXPECT_PTR_EQ(test, tb_dp_tunnel_output(tb, in), out);

		tunnel->state = TB_TUNNEL_ACTIVE;
		KUNIT_EXPECT_PTR_EQ(test, tb_dp_tunnel_output(tb, in), out);
		KUNIT_EXPECT_NULL(test, tb_dp_tunnel_output(tb, &host->ports[6]));
		KUNIT_EXPECT_NULL(test, tb_dp_tunnel_output(tb, out));

		tb->root_switch = dock;
		KUNIT_EXPECT_NULL(test, tb_dp_tunnel_output(tb, in));
		tb->root_switch = host;
		dock->is_unplugged = true;
		KUNIT_EXPECT_NULL(test, tb_dp_tunnel_output(tb, in));
		dock->is_unplugged = false;
		list_del_init(&tunnel->list);
		KUNIT_EXPECT_NULL(test, tb_dp_tunnel_output(tb, in));
		mutex_unlock(&tb->lock);

		tunnel->state = TB_TUNNEL_INACTIVE;
		for (j = 0; j < tunnel->npaths; j++)
			tunnel->paths[j]->activated = false;
		tb_tunnel_put(tunnel);
	}
}

struct tb_test_dp_source {
	struct tb_tunnel *tunnel;
	struct tb_nhi nhi;
	struct apple_dp_source state;
	struct work_struct loss;
	unsigned int losses;
	struct work_struct irq;
	struct completion irq_entered;
	struct completion irq_release;
	u64 irq_cookie;
	unsigned int irq_acks;
	unsigned int irqs;
	bool irq_gate;
	struct work_struct reply;
	unsigned int prepares;
	unsigned int checks;
	unsigned int clocks;
	int clock_error;
	bool clock_gate;
	struct work_struct clock_work;
	/* New clock-lookup race tests retain the requested ID across retirement. */
	struct kunit *clock_test;
	u64 clock_cookie;
	u64 lookup_cookie;
	unsigned int lookup_calls;
	struct completion lookup_entered;
	struct completion lookup_release;
	struct work_struct unwatch_work;
	struct completion clock_entered;
	struct completion clock_release;
	struct completion unwatch_entered;
	struct completion unwatch_done;
	int clock_result;
	int check_error;
	int prepare_error;
	u64 reply_cookie;
	int result;
	unsigned int starts;
	unsigned int stops;
	u8 port;
};

static void tb_test_dp_source_notify(struct tb_nhi *nhi, u8 port, u64 cookie, bool active)
{
	struct tb_test_dp_source *source = container_of(nhi, typeof(*source), nhi);

	apple_dp_source_change(&source->state, cookie, active);
	source->port = port;
	if (active)
		source->starts++;
	else
		source->stops++;
}

static void tb_test_dp_source_loss(struct work_struct *work)
{
	struct tb_test_dp_source *source = container_of(work, typeof(*source), loss);

	source->losses++;
}

static void tb_test_dp_irq_ack(void *data)
{
	struct tb_test_dp_source *source = data;

	source->irq_acks++;
}

static void tb_test_dp_source_irq_work(struct work_struct *work)
{
	struct tb_test_dp_source *source = container_of(work, typeof(*source), irq);

	if (source->irq_gate) {
		complete(&source->irq_entered);
		wait_for_completion_timeout(&source->irq_release, 2 * HZ);
	}
	if (tb_dp_source_is_current(source->irq_cookie, &source->loss))
		source->irqs++;
}

static void tb_test_dp_source_reply(struct work_struct *work)
{
	struct tb_test_dp_source *source = container_of(work, typeof(*source), reply);
	struct tb_dp_source_route route;

	source->result = tb_dp_source_prepare(source->reply_cookie, &source->loss, NULL, &route);
}

static int tb_test_dp_source_prepare(struct tb_nhi *nhi, u8 port, u64 cookie,
				     struct tb_dp_source_route *route)
{
	struct tb_test_dp_source *source = container_of(nhi, typeof(*source), nhi);
	const struct apple_dp_limits limits = { .rate = 8100, .lanes = 4 };
	int ret;

	source->prepares++;
	if (port != source->port)
		return -EINVAL;
	ret = apple_dp_source_begin(&source->state, cookie, limits);
	if (ret || source->prepare_error)
		return ret ?: source->prepare_error;
	ret = nhi->ops->dp_clock ? 0 : apple_dp_source_clock(&source->state, cookie, limits);
	if (!ret) {
		route->connector = NULL;
		route->input = 1;
		route->max_rate = source->state.limits.rate;
		route->max_lanes = source->state.limits.lanes;
	}
	return ret;
}

static int tb_test_dp_source_validate(struct tb_nhi *nhi, u8 port, u64 cookie)
{
	struct tb_test_dp_source *source = container_of(nhi, typeof(*source), nhi);

	if (port != source->port || cookie != source->state.cookie)
		return -ESTALE;
	source->checks++;
	return source->check_error;
}

static int tb_test_dp_source_clock(struct tb_nhi *nhi, u8 port, u64 cookie)
{
	struct tb_test_dp_source *source = container_of(nhi, typeof(*source), nhi);
	const struct apple_dp_limits limits = { .rate = 8100, .lanes = 4 };
	int ret;

	if (port != source->port || cookie != source->state.cookie)
		return -ESTALE;
	if (source->state.consumed)
		return source->state.clock_ready ? 0 : -EALREADY;
	ret = apple_dp_source_clock(&source->state, cookie, limits);
	if (ret)
		return ret;
	source->clocks++;
	if (source->clock_gate) {
		complete(&source->clock_entered);
		if (!wait_for_completion_timeout(&source->clock_release, 2 * HZ))
			return -ETIMEDOUT;
	}
	if (source->clock_error)
		return source->clock_error;
	source->state.clock_ready = true;
	return 0;
}

static void tb_test_dp_clock_work(struct work_struct *work)
{
	struct tb_test_dp_source *source = container_of(work, typeof(*source), clock_work);

	if (source->clock_test)
		current->kunit_test = source->clock_test;
	source->clock_result = tb_dp_source_clock(source->clock_cookie ?: source->state.cookie,
						  &source->loss);
	if (source->clock_test)
		current->kunit_test = NULL;
}

static void tb_test_dp_clock_unwatch_work(struct work_struct *work)
{
	struct tb_test_dp_source *source = container_of(work, typeof(*source), unwatch_work);

	complete(&source->unwatch_entered);
	tb_dp_source_unwatch(source->state.cookie, &source->loss, NULL);
	complete(&source->unwatch_done);
}

static const struct tb_nhi_ops tb_test_dp_source_ops = {
	.dp_source = tb_test_dp_source_notify,
	.dp_prepare = tb_test_dp_source_prepare,
	.dp_validate = tb_test_dp_source_validate,
};

KUNIT_DEFINE_ACTION_WRAPPER(tb_test_tunnel_put, tb_tunnel_put, struct tb_tunnel *)

static struct tb_test_dp_source *
tb_test_alloc_dp_source(struct kunit *test, struct list_head **tunnels)
{
	struct tb_test_dp_source *source;
	struct tb_switch *host, *dock;
	struct tb *tb;

	host = alloc_host(test);
	KUNIT_ASSERT_NOT_NULL(test, host);
	dock = alloc_dev_default(test, host, 0x1, true);
	KUNIT_ASSERT_NOT_NULL(test, dock);
	tb = tb_test_alloc_domain(test, host, tunnels);
	KUNIT_ASSERT_NOT_NULL(test, tb);
	source = kunit_kzalloc(test, sizeof(*source), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, source);
	tb->dev.release = tb_test_device_release;
	device_initialize(&tb->dev);
	KUNIT_ASSERT_EQ(test, kunit_add_action_or_reset(test, tb_test_device_put, &tb->dev), 0);
	tb->nhi = &source->nhi;
	INIT_WORK(&source->loss, tb_test_dp_source_loss);
	INIT_WORK(&source->irq, tb_test_dp_source_irq_work);
	init_completion(&source->irq_entered);
	init_completion(&source->irq_release);
	INIT_WORK(&source->reply, tb_test_dp_source_reply);

	source->tunnel = tb_tunnel_alloc_dp(tb, &host->ports[5], &dock->ports[13], 1, 0, 0,
					    tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, source->tunnel);
	KUNIT_ASSERT_EQ(test, kunit_add_action_or_reset(test, tb_test_tunnel_put,
						      source->tunnel), 0);
	return source;
}

static void tb_test_dp_activate(struct tb_tunnel *tunnel, struct list_head *tunnels)
{
	int i;

	lockdep_assert_held(&tunnel->tb->lock);
	list_add_tail(&tunnel->list, tunnels);
	tunnel->state = TB_TUNNEL_ACTIVATING;
	tunnel->dprx_started = true;
	for (i = 0; i < tunnel->npaths; i++)
		tunnel->paths[i]->activated = true;
}

static noinline_for_stack void
tb_test_dp_begin(struct kunit *test, struct tb_test_dp_source *source, struct list_head *tunnels)
{
	struct tb_dp_source_route route = {};
	struct tb_tunnel *tunnel = source->tunnel;
	struct tb_port *in = tunnel->src_port;
	struct tb *tb = tunnel->tb;
	u64 first;

	mutex_lock(&tb->lock);
	tb_test_dp_activate(tunnel, tunnels);

	/* No host source, incomplete paths, or a discovered active tunnel. */
	tb_dp_source_start(tunnel);
	tb->nhi->ops = &tb_test_dp_source_ops;
	tunnel->paths[0]->activated = false;
	tb_dp_source_start(tunnel);
	tunnel->paths[0]->activated = true;
	tunnel->state = TB_TUNNEL_ACTIVE;
	tb_dp_source_start(tunnel);
	KUNIT_EXPECT_EQ(test, source->starts, 0);

	/* Signal preparation once, while the receiver is still waiting. */
	tunnel->state = TB_TUNNEL_ACTIVATING;
	tb_dp_source_start(tunnel);
	tb_dp_source_start(tunnel);
	first = source->state.cookie;
	KUNIT_EXPECT_NE(test, first, 0);
	KUNIT_EXPECT_EQ(test, source->port, in->port);
	KUNIT_EXPECT_EQ(test, source->starts, 1);

	mutex_unlock(&tb->lock);

	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(0, &source->loss, NULL, &route), -EINVAL);
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, NULL, NULL, &route), -EINVAL);
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, NULL), -EINVAL);
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(0, &source->loss), -EINVAL);
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(first, NULL), -EINVAL);
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(first, &source->loss), -ESTALE);
	KUNIT_EXPECT_FALSE(test, tb_dp_source_is_current(first, &source->loss));
	tunnel->paths[0]->activated = false;
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, &route), -ENOLINK);
	tunnel->paths[0]->activated = true;
	tunnel->dprx_canceled = true;
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, &route), -ENOLINK);
	tunnel->dprx_canceled = false;
	tunnel->state = TB_TUNNEL_ACTIVE;
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, &route), -ENOLINK);
	tunnel->state = TB_TUNNEL_ACTIVATING;
	KUNIT_EXPECT_EQ(test, source->prepares, 0);
}

static noinline_for_stack void
tb_test_dp_replace(struct kunit *test, struct tb_test_dp_source *source)
{
	struct tb_dp_source_route route = {};
	struct tb_tunnel *tunnel = source->tunnel;
	struct tb_tunnel old = {};
	struct tb_port *in = tunnel->src_port;
	struct tb *tb = tunnel->tb;
	u64 first = source->state.cookie;

	/* Replacing the tunnel must invalidate even a pending reply. */
	mutex_lock(&tb->lock);
	source->reply_cookie = first;
	schedule_work(&source->reply);
	tb_dp_source_stop(tunnel, NULL);
	tb_dp_source_stop(tunnel, NULL);
	KUNIT_EXPECT_EQ(test, source->state.cookie, 0);
	KUNIT_EXPECT_EQ(test, source->stops, 1);
	tb_dp_source_start(tunnel);
	KUNIT_EXPECT_NE(test, source->state.cookie, first);
	KUNIT_EXPECT_NE(test, source->state.cookie, 0);
	KUNIT_EXPECT_EQ(test, source->starts, 2);

	/* A late stop for the same input must preserve the new activation. */
	old.tb = tb;
	old.src_port = in;
	old.dp_source_id = first;
	INIT_LIST_HEAD(&old.dp_source_node);
	tb_dp_source_stop(&old, in);
	KUNIT_EXPECT_EQ(test, old.dp_source_id, 0);
	KUNIT_EXPECT_EQ(test, source->state.cookie, tunnel->dp_source_id);
	mutex_unlock(&tb->lock);
	flush_work(&source->reply);
	KUNIT_EXPECT_EQ(test, source->result, -ESTALE);
	KUNIT_EXPECT_EQ(test, source->prepares, 0);
	KUNIT_EXPECT_FALSE(test, source->state.armed);

	/* The hook may have failed after touching hardware. Never replay. */
	first = source->state.cookie;
	source->prepare_error = -EIO;
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, &route), -EIO);
	KUNIT_EXPECT_EQ(test, route.input, 0);
	KUNIT_EXPECT_EQ(test, route.max_rate, 0);
	KUNIT_EXPECT_EQ(test, route.max_lanes, 0);
	source->prepare_error = 0;
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, &route), -EALREADY);
	KUNIT_EXPECT_FALSE(test, tb_dp_source_is_current(first, &source->loss));
	KUNIT_EXPECT_EQ(test, source->prepares, 1);
	mutex_lock(&tb->lock);
	tb_dp_source_stop(tunnel, tunnel->dst_port);
	tb_dp_source_start(tunnel);
	mutex_unlock(&tb->lock);
	flush_work(&source->loss);
	KUNIT_EXPECT_EQ(test, source->losses, 0);
}

static noinline_for_stack void
tb_test_dp_unwatch(struct kunit *test, struct tb_test_dp_source *source)
{
	struct tb_dp_source_route route = {};
	struct tb_tunnel *tunnel = source->tunnel;
	struct tb *tb = tunnel->tb;
	u64 first;

	/* Unsubscribe cannot re-enable preparation on a live source. */
	first = source->state.cookie;
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, &route), 0);
	KUNIT_EXPECT_EQ(test, route.input, 1);
	KUNIT_EXPECT_EQ(test, route.max_rate, 8100);
	KUNIT_EXPECT_EQ(test, route.max_lanes, 4);
	KUNIT_EXPECT_TRUE(test, tb_dp_source_is_current(first, &source->loss));
	KUNIT_EXPECT_FALSE(test, tb_dp_source_is_current(first, &source->reply));
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, &route), -EBUSY);
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(first, &source->reply), -ESTALE);
	tunnel->paths[0]->activated = false;
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(first, &source->loss), -ENOLINK);
	tunnel->paths[0]->activated = true;
	tunnel->dprx_canceled = true;
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(first, &source->loss), -ENOLINK);
	tunnel->dprx_canceled = false;
	tunnel->state = TB_TUNNEL_ACTIVE;
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(first, &source->loss), -ENOLINK);
	tunnel->state = TB_TUNNEL_ACTIVATING;
	KUNIT_EXPECT_EQ(test, source->checks, 0);
	source->check_error = -EIO;
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(first, &source->loss), -EIO);
	source->check_error = 0;
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(first, &source->loss), 0);
	KUNIT_EXPECT_EQ(test, source->checks, 2);
	KUNIT_EXPECT_EQ(test, source->prepares, 2);
	tb_dp_source_unwatch(first, &source->loss, NULL);
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(first, &source->loss), -ESTALE);
	KUNIT_EXPECT_EQ(test, source->checks, 2);
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, &route), -EALREADY);
	KUNIT_EXPECT_FALSE(test, tb_dp_source_is_current(first, &source->loss));
	mutex_lock(&tb->lock);
	tb_dp_source_stop(tunnel, tunnel->dst_port);
	tb_dp_source_start(tunnel);
	mutex_unlock(&tb->lock);
	flush_work(&source->loss);
	KUNIT_EXPECT_EQ(test, source->losses, 0);
}

static void tb_test_dp_source_lifetime(struct kunit *test)
{
	struct tb_dp_source_route route = {};
	struct tb_test_dp_source *source;
	struct tb_tunnel *tunnel;
	struct list_head *tunnels;
	struct tb *tb;
	u64 first;
	int i;

	source = tb_test_alloc_dp_source(test, &tunnels);
	tunnel = source->tunnel;
	tb = tunnel->tb;
	tb_test_dp_begin(test, source, tunnels);
	tb_test_dp_replace(test, source);
	tb_test_dp_unwatch(test, source);

	/* Suspend and loss on a different branch must leave the consumer quiet. */
	for (i = 0; i < 2; i++) {
		first = source->state.cookie;
		KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, &route), 0);
		mutex_lock(&tb->lock);
		tb_dp_source_stop(tunnel, i ? &tb->root_switch->ports[3] : NULL);
		tb_dp_source_start(tunnel);
		mutex_unlock(&tb->lock);
		flush_work(&source->loss);
		KUNIT_EXPECT_EQ(test, source->losses, 0);
		KUNIT_EXPECT_FALSE(test, tb_dp_source_is_current(first, &source->loss));
		tb_dp_source_unwatch(first, &source->loss, NULL);
	}

	/* A DP OUT unplug can leave the dock attached. Deliver loss once. */
	first = source->state.cookie;
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, NULL, &route), 0);
	KUNIT_EXPECT_EQ(test, route.input, 1);
	KUNIT_EXPECT_EQ(test, route.max_rate, 8100);
	KUNIT_EXPECT_EQ(test, route.max_lanes, 4);
	KUNIT_EXPECT_TRUE(test, source->state.consumed);
	KUNIT_EXPECT_EQ(test, source->prepares, 5);
	mutex_lock(&tb->lock);
	tunnel->state = TB_TUNNEL_ACTIVE;
	tb_dp_source_stop(tunnel, tunnel->dst_port);
	tb_dp_source_stop(tunnel, tunnel->dst_port);
	KUNIT_EXPECT_EQ(test, source->stops, 7);
	KUNIT_EXPECT_EQ(test, source->state.cookie, 0);
	list_del_init(&tunnel->list);
	mutex_unlock(&tb->lock);
	flush_work(&source->loss);
	KUNIT_EXPECT_FALSE(test, tb_dp_source_is_current(first, &source->loss));
	tb_dp_source_unwatch(first, &source->loss, NULL);
	KUNIT_EXPECT_EQ(test, source->losses, 1);

	tunnel->dprx_started = false;
	tunnel->state = TB_TUNNEL_INACTIVE;
	for (i = 0; i < tunnel->npaths; i++)
		tunnel->paths[i]->activated = false;
}

struct tb_test_dp_listener {
	struct fwnode_handle connector;
	struct fwnode_handle other;
	struct tb_test_dp_source *source;
	struct completion entered;
	struct completion ready;
	unsigned int calls;
	u64 ids[2];
	bool pending[2];
	int results[2];
};

static void tb_test_dp_start(void *data, u64 id)
{
	struct tb_test_dp_listener *ctx = data;
	struct tb_dp_source_route route = {};
	unsigned int i = ctx->calls++;

	if (i >= ARRAY_SIZE(ctx->ids))
		return;
	ctx->ids[i] = id;
	complete(&ctx->entered);
	ctx->pending[i] = tb_dp_source_can_prepare(id);
	ctx->results[i] = tb_dp_source_prepare(id, &ctx->source->loss, NULL, &route);
	complete(&ctx->ready);
}

static noinline_for_stack void
tb_test_dp_late_listener(struct kunit *test, struct tb_test_dp_listener *ctx)
{
	struct tb_test_dp_source *source = ctx->source;
	struct tb_tunnel *tunnel = source->tunnel;
	struct tb_dp_source_listener *listener;
	struct tb *tb = tunnel->tb;
	u64 next;

	/* Now publish the input before its display driver registers. */
	ctx->calls = 0;
	mutex_lock(&tb->lock);
	tb_dp_source_start(tunnel);
	next = source->state.cookie;
	KUNIT_EXPECT_FALSE(test, tb_dp_source_offer(&ctx->connector, 1, next));
	KUNIT_EXPECT_FALSE(test, tunnel->dp_source_offered);
	mutex_unlock(&tb->lock);
	KUNIT_EXPECT_FALSE(test, tb_dp_source_can_prepare(next));

	listener = tb_dp_source_listen(&ctx->connector, 1, tb_test_dp_start, ctx);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, listener);
	if (!IS_ERR_OR_NULL(listener)) {
		KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&ctx->ready, HZ), 0);
		tb_dp_source_unlisten(listener);
	}
	KUNIT_EXPECT_EQ(test, ctx->calls, 1);
	KUNIT_EXPECT_TRUE(test, ctx->pending[0]);
	KUNIT_EXPECT_FALSE(test, tb_dp_source_can_prepare(next));
	KUNIT_EXPECT_EQ(test, ctx->ids[0], next);
	KUNIT_EXPECT_EQ(test, ctx->results[0], 0);
	KUNIT_EXPECT_EQ(test, source->prepares, 2);
	KUNIT_EXPECT_TRUE(test, tunnel->dp_source_offered);
	KUNIT_EXPECT_NULL(test, tunnel->dp_wait_connector);

	mutex_lock(&tb->lock);
	tb_dp_source_stop(tunnel, tunnel->dst_port);
	list_del_init(&tunnel->list);
	mutex_unlock(&tb->lock);
	flush_work(&source->loss);
	KUNIT_EXPECT_EQ(test, source->losses, 2);
	tb_dp_source_unwatch(next, &source->loss, NULL);
}

static void tb_test_dp_source_listener(struct kunit *test)
{
	struct tb_dp_source_listener *listener, *duplicate;
	struct tb_test_dp_listener *ctx;
	struct tb_test_dp_source *source;
	struct list_head *tunnels;
	struct tb_tunnel *tunnel;
	struct tb *tb;
	u64 first, next;
	int i;

	source = tb_test_alloc_dp_source(test, &tunnels);
	tunnel = source->tunnel;
	tb = tunnel->tb;
	tb->nhi->ops = &tb_test_dp_source_ops;
	ctx = kunit_kzalloc(test, sizeof(*ctx), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, ctx);
	ctx->source = source;
	init_completion(&ctx->entered);
	init_completion(&ctx->ready);
	listener = tb_dp_source_listen(&ctx->connector, 1, tb_test_dp_start, ctx);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, listener);
	duplicate = tb_dp_source_listen(&ctx->connector, 1, tb_test_dp_start, ctx);
	KUNIT_EXPECT_EQ(test, PTR_ERR_OR_ZERO(duplicate), -EBUSY);
	if (!IS_ERR(duplicate))
		tb_dp_source_unlisten(duplicate);

	mutex_lock(&tb->lock);
	tb_test_dp_activate(tunnel, tunnels);
	tb_dp_source_start(tunnel);
	first = source->state.cookie;
	KUNIT_EXPECT_FALSE(test, tb_dp_source_offer(&ctx->other, 1, first));
	KUNIT_EXPECT_FALSE(test, tb_dp_source_offer(&ctx->connector, 0, first));
	KUNIT_EXPECT_FALSE(test, tb_dp_source_offer(&ctx->connector, 1, 0));
	KUNIT_EXPECT_FALSE(test, tunnel->dp_source_offered);
	KUNIT_EXPECT_TRUE(test, tb_dp_source_offer(&ctx->connector, 1, first));
	KUNIT_EXPECT_TRUE(test, tunnel->dp_source_offered);
	KUNIT_EXPECT_FALSE(test, tb_dp_source_offer(&ctx->connector, 1, first));
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&ctx->entered, HZ), 0);

	/* Replace the input while its first callback is waiting for the domain. */
	tb_dp_source_stop(tunnel, tunnel->src_port);
	KUNIT_EXPECT_FALSE(test, tunnel->dp_source_offered);
	tb_dp_source_start(tunnel);
	next = source->state.cookie;
	KUNIT_EXPECT_FALSE(test, tb_dp_source_offer(&ctx->connector, 1, first));
	KUNIT_EXPECT_TRUE(test, tb_dp_source_offer(&ctx->connector, 1, next));
	mutex_unlock(&tb->lock);

	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&ctx->ready, HZ), 0);
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&ctx->ready, HZ), 0);
	tb_dp_source_unlisten(listener);
	KUNIT_EXPECT_EQ(test, ctx->calls, 2);
	KUNIT_EXPECT_FALSE(test, ctx->pending[0]);
	KUNIT_EXPECT_TRUE(test, ctx->pending[1]);
	KUNIT_EXPECT_FALSE(test, tb_dp_source_can_prepare(0));
	KUNIT_EXPECT_FALSE(test, tb_dp_source_can_prepare(next));
	KUNIT_EXPECT_EQ(test, ctx->ids[0], first);
	KUNIT_EXPECT_EQ(test, ctx->results[0], -ESTALE);
	KUNIT_EXPECT_NE(test, first, next);
	KUNIT_EXPECT_EQ(test, ctx->ids[1], next);
	KUNIT_EXPECT_EQ(test, ctx->results[1], 0);
	KUNIT_EXPECT_EQ(test, source->prepares, 1);

	/* Stopping delivery of new sources must not cancel prepared loss work. */
	mutex_lock(&tb->lock);
	KUNIT_EXPECT_FALSE(test, tb_dp_source_offer(&ctx->connector, 1, next));
	tb_dp_source_stop(tunnel, tunnel->src_port);
	mutex_unlock(&tb->lock);
	flush_work(&source->loss);
	KUNIT_EXPECT_EQ(test, source->losses, 1);
	tb_dp_source_unwatch(next, &source->loss, NULL);

	tb_test_dp_late_listener(test, ctx);
	tunnel->state = TB_TUNNEL_INACTIVE;
	for (i = 0; i < tunnel->npaths; i++)
		tunnel->paths[i]->activated = false;
}

static bool tb_test_dp_first_input(struct tb_nhi *nhi, u8 port)
{
	return port == 5;
}

static void tb_test_dp_inputs(struct kunit *test)
{
	static const struct tb_nhi_ops ops = { .dp_in_supported = tb_test_dp_first_input };
	struct tb_switch *host, *dock;
	struct list_head *tunnels;
	struct tb *tb;

	host = alloc_host(test);
	KUNIT_ASSERT_NOT_NULL(test, host);
	dock = alloc_dev_with_dpin(test, host, 1, true);
	KUNIT_ASSERT_NOT_NULL(test, dock);
	tb = tb_test_alloc_domain(test, host, &tunnels);
	KUNIT_ASSERT_NOT_NULL(test, tb);
	tb->nhi = kunit_kzalloc(test, sizeof(*tb->nhi), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, tb->nhi);

	/* No host restrictions, including a source with no input filter. */
	KUNIT_EXPECT_TRUE(test, tb_dp_in_supported(tb, &host->ports[6]));
	tb->nhi->ops = &tb_test_dp_source_ops;
	KUNIT_EXPECT_TRUE(test, tb_dp_in_supported(tb, &host->ports[6]));

	tb->nhi->ops = &ops;
	KUNIT_EXPECT_FALSE(test, tb_dp_in_supported(tb, &host->ports[1]));
	KUNIT_EXPECT_TRUE(test, tb_dp_in_supported(tb, &host->ports[5]));
	KUNIT_EXPECT_FALSE(test, tb_dp_in_supported(tb, &host->ports[6]));
	KUNIT_EXPECT_TRUE(test, tb_dp_in_supported(tb, &dock->ports[13]));
}

static void tb_test_dp_output_order(struct kunit *test)
{
	struct tb_port *in, *old, *next;
	struct tb_switch *host, *dock;
	LIST_HEAD(resources);

	host = alloc_host(test);
	KUNIT_ASSERT_NOT_NULL(test, host);
	dock = alloc_dev_default(test, host, 1, true);
	KUNIT_ASSERT_NOT_NULL(test, dock);
	in = &host->ports[5];
	old = &dock->ports[13];
	next = &dock->ports[14];
	INIT_LIST_HEAD(&in->list);
	list_add_tail(&old->list, &resources);

	/* A timeout removes the input until another output appears. */
	in->dp_source_timeout = true;
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_next_out(&resources, in, NULL), NULL);
	list_add_tail(&in->list, &resources);
	list_add_tail(&host->ports[6].list, &resources);
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_next_out(&resources, in, NULL), NULL);
	list_add_tail(&next->list, &resources);
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_next_out(&resources, in, NULL), next);
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_next_out(&resources, in, next), NULL);

	/* Ordinary pairing keeps the original order, skipping other inputs. */
	in->dp_source_timeout = false;
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_next_out(&resources, in, NULL), old);
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_next_out(&resources, in, old), next);
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_next_out(&resources, in, next), NULL);
}

static void tb_test_dp_adapter_limits(struct kunit *test)
{
	const u32 in = FIELD_PREP(DP_COMMON_CAP_RATE_MASK, DP_COMMON_CAP_RATE_HBR2) |
		       FIELD_PREP(DP_COMMON_CAP_LANES_MASK, DP_COMMON_CAP_4_LANES);
	const u32 out = FIELD_PREP(DP_COMMON_CAP_RATE_MASK, DP_COMMON_CAP_RATE_HBR3) |
			FIELD_PREP(DP_COMMON_CAP_LANES_MASK, DP_COMMON_CAP_2_LANES);
	struct apple_dp_limits limits;

	/* The rate and lane count can come from opposite ends. */
	KUNIT_ASSERT_EQ(test, apple_dp_decode_limits(in, out, &limits), 0);
	KUNIT_EXPECT_EQ(test, limits.rate, 5400);
	KUNIT_EXPECT_EQ(test, limits.lanes, 2);
	KUNIT_ASSERT_EQ(test, apple_dp_decode_limits(out, in, &limits), 0);
	KUNIT_EXPECT_EQ(test, limits.rate, 5400);
	KUNIT_EXPECT_EQ(test, limits.lanes, 2);

	/* An invalid local field cannot be hidden by a valid remote field. */
	KUNIT_EXPECT_EQ(test, apple_dp_decode_limits(DP_COMMON_CAP_RATE_MASK, out, &limits),
			-ERANGE);
}

static void tb_test_dp_source_limits(struct kunit *test)
{
	const struct apple_dp_limits full = { .rate = 8100, .lanes = 4 };
	const struct apple_dp_limits half = { .rate = 8100, .lanes = 2 };
	const struct apple_dp_limits slow = { .rate = 5400, .lanes = 4 };
	struct apple_dp_source source;

	apple_dp_source_change(&source, 1, true);
	KUNIT_EXPECT_EQ(test, apple_dp_source_clock(&source, 1, slow), -EAGAIN);
	KUNIT_ASSERT_EQ(test, apple_dp_source_begin(&source, 1, slow), 0);
	KUNIT_EXPECT_EQ(test, apple_dp_source_begin(&source, 1, full), -EALREADY);
	KUNIT_EXPECT_EQ(test, apple_dp_source_clock(&source, 1, full), -ENOLINK);
	KUNIT_EXPECT_EQ(test, apple_dp_source_clock(&source, 1, slow), -EALREADY);
	apple_dp_source_change(&source, 1, false);
	KUNIT_EXPECT_EQ(test, apple_dp_source_begin(&source, 1, slow), -ESTALE);
	KUNIT_EXPECT_EQ(test, apple_dp_source_clock(&source, 0, slow), -ESTALE);

	/* A change in lane count alone invalidates the prepared path. */
	apple_dp_source_change(&source, 2, true);
	KUNIT_ASSERT_EQ(test, apple_dp_source_begin(&source, 2, full), 0);
	KUNIT_EXPECT_EQ(test, apple_dp_source_clock(&source, 2, half), -ENOLINK);
	KUNIT_EXPECT_EQ(test, apple_dp_source_clock(&source, 2, full), -EALREADY);
	apple_dp_source_change(&source, 3, true);
	KUNIT_ASSERT_EQ(test, apple_dp_source_begin(&source, 3, half), 0);
	KUNIT_EXPECT_EQ(test, apple_dp_source_clock(&source, 3, half), 0);
	KUNIT_EXPECT_TRUE(test, apple_dp_source_matches(&source, half));
	KUNIT_EXPECT_FALSE(test, apple_dp_source_matches(&source, full));
}

static void tb_test_dp_irq_events(struct kunit *test)
{
	const struct apple_dp_limits limits = { .rate = 8100, .lanes = 4 };
	struct apple_dp_source source = {};

	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 0, BIT(1)), -ESTALE);
	apple_dp_source_change(&source, 7, true);
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 7, BIT(1)), -EAGAIN);
	KUNIT_ASSERT_EQ(test, apple_dp_source_begin(&source, 7, limits), 0);
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 7, BIT(1)), -EAGAIN);
	KUNIT_ASSERT_EQ(test, apple_dp_source_clock(&source, 7, limits), 0);
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 7, 0), 0);
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 7, BIT(1)), BIT(1));
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 7, BIT(0)), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 7, BIT(0) | BIT(1)),
			-EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 7, ~0U), -EOPNOTSUPP);
	apple_dp_source_change(&source, 8, true);
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 7, BIT(1)), -ESTALE);
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 8, BIT(1)), -EAGAIN);
	apple_dp_source_change(&source, 8, false);
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 8, BIT(1)), -ESTALE);
}

static void tb_test_dp_initial_hpd(struct kunit *test)
{
	const struct apple_dp_limits limits = { .rate = 8100, .lanes = 4 };
	struct apple_dp_source source = {};

	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 0, 1, 5));
	apple_dp_source_change(&source, 7, true);
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 7, 1, 5));
	KUNIT_ASSERT_EQ(test, apple_dp_source_begin(&source, 7, limits), 0);
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 0, 1, 5));
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 8, 1, 5));
	KUNIT_EXPECT_TRUE(test, apple_dp_source_initial_hpd(&source, 7, 1, 5));

	/* A sink request, low indication or unknown bits are not startup. */
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 7, 0, 5));
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 7, 2, 4));
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 7, 3, 5));
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 7, 1, 0));
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 7, 1, 1));
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 7, 1, 4));
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 7, 1, 7));

	/* Do not acknowledge a later level event under the startup rule. */
	KUNIT_ASSERT_EQ(test, apple_dp_source_clock(&source, 7, limits), 0);
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 7, 1, 5));
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 7, 1), -EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test, apple_dp_source_irq_mask(&source, 7, 2), 2);
	apple_dp_source_change(&source, 7, false);
	KUNIT_EXPECT_FALSE(test, apple_dp_source_initial_hpd(&source, 7, 1, 5));
}

static void tb_test_dp_irq_cleanup(struct tb_test_dp_source *source)
{
	struct tb_tunnel *tunnel = source->tunnel;
	struct tb *tb = tunnel->tb;
	int i;

	scoped_guard(mutex, &tb->lock) {
		tb_dp_source_stop(tunnel, NULL);
		list_del_init(&tunnel->list);
	}
	tb_dp_source_unwatch(source->irq_cookie, &source->loss, &source->irq);
	tunnel->dprx_started = false;
	tunnel->state = TB_TUNNEL_INACTIVE;
	for (i = 0; i < tunnel->npaths; i++)
		tunnel->paths[i]->activated = false;
}

static void tb_test_dp_source_irq(struct kunit *test)
{
	struct tb_dp_source_route route = {};
	struct tb_test_dp_source *source;
	struct tb_tunnel *tunnel;
	struct list_head *tunnels;
	struct tb *tb;
	u64 id;
	int i;

	source = tb_test_alloc_dp_source(test, &tunnels);
	tunnel = source->tunnel;
	tb = tunnel->tb;
	tb->nhi->ops = &tb_test_dp_source_ops;
	scoped_guard(mutex, &tb->lock) {
		tb_test_dp_activate(tunnel, tunnels);
		tb_dp_source_start(tunnel);
		id = source->state.cookie;
		KUNIT_EXPECT_FALSE(test, tb_dp_source_hpd_irq(tb, id, tb_test_dp_irq_ack, source));
	}
	KUNIT_EXPECT_EQ(test, source->irq_acks, 0);
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(id, &source->loss, &source->loss, &route),
			-EINVAL);
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(id, &source->loss, &source->irq, &route), 0);
	source->irq_cookie = id;
	source->irq_gate = true;
	scoped_guard(mutex, &tb->lock)
		KUNIT_EXPECT_TRUE(test, tb_dp_source_hpd_irq(tb, id, tb_test_dp_irq_ack, source));
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&source->irq_entered, HZ), 0);

	/* A running notification can have one coalesced follow-up pending. */
	scoped_guard(mutex, &tb->lock) {
		for (i = 0; i < 3; i++)
			KUNIT_EXPECT_TRUE(test, tb_dp_source_hpd_irq(tb, id, tb_test_dp_irq_ack,
								    source));
	}
	complete_all(&source->irq_release);
	flush_work(&source->irq);
	KUNIT_EXPECT_EQ(test, source->irq_acks, 4);
	KUNIT_EXPECT_EQ(test, source->irqs, 2);
	KUNIT_EXPECT_EQ(test, source->losses, 0);
	KUNIT_EXPECT_TRUE(test, tb_dp_source_is_current(id, &source->loss));

	tb_dp_source_unwatch(id, &source->loss, &source->irq);
	scoped_guard(mutex, &tb->lock)
		KUNIT_EXPECT_FALSE(test, tb_dp_source_hpd_irq(tb, id, tb_test_dp_irq_ack, source));
	KUNIT_EXPECT_EQ(test, source->irq_acks, 4);
	KUNIT_EXPECT_EQ(test, source->irqs, 2);
	tb_test_dp_irq_cleanup(source);
}

static void tb_test_dp_irq_after_detach(struct kunit *test)
{
	struct tb_dp_source_route route = {};
	struct tb_test_dp_source *source;
	struct tb_tunnel *tunnel;
	struct list_head *tunnels;
	struct tb *tb;
	u64 first, next;

	source = tb_test_alloc_dp_source(test, &tunnels);
	tunnel = source->tunnel;
	tb = tunnel->tb;
	tb->nhi->ops = &tb_test_dp_source_ops;
	scoped_guard(mutex, &tb->lock) {
		tb_test_dp_activate(tunnel, tunnels);
		tb_dp_source_start(tunnel);
		first = source->state.cookie;
	}
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(first, &source->loss, &source->irq, &route), 0);
	source->irq_cookie = first;
	source->irq_gate = true;
	scoped_guard(mutex, &tb->lock)
		KUNIT_EXPECT_TRUE(test, tb_dp_source_hpd_irq(tb, first, tb_test_dp_irq_ack,
								     source));
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&source->irq_entered, HZ), 0);

	/* Retire the ID while the old worker has not yet checked its owner. */
	scoped_guard(mutex, &tb->lock) {
		tb_dp_source_stop(tunnel, tunnel->dst_port);
		tb_dp_source_start(tunnel);
		next = source->state.cookie;
		KUNIT_EXPECT_NE(test, next, first);
		KUNIT_EXPECT_FALSE(test, tb_dp_source_hpd_irq(tb, first, tb_test_dp_irq_ack,
								     source));
		KUNIT_EXPECT_FALSE(test, tb_dp_source_hpd_irq(tb, next, tb_test_dp_irq_ack,
								     source));
	}
	complete_all(&source->irq_release);
	flush_work(&source->loss);
	tb_dp_source_unwatch(first, &source->loss, &source->irq);
	KUNIT_EXPECT_EQ(test, source->irqs, 0);
	KUNIT_EXPECT_EQ(test, source->irq_acks, 1);
	KUNIT_EXPECT_EQ(test, source->losses, 1);

	/* Reuse the work only after unwatch drained the old activation. */
	source->irq_cookie = next;
	KUNIT_EXPECT_EQ(test, tb_dp_source_prepare(next, &source->loss, &source->irq, &route), 0);
	scoped_guard(mutex, &tb->lock)
		KUNIT_EXPECT_TRUE(test, tb_dp_source_hpd_irq(tb, next, tb_test_dp_irq_ack,
								     source));
	flush_work(&source->irq);
	KUNIT_EXPECT_EQ(test, source->irqs, 1);
	KUNIT_EXPECT_EQ(test, source->irq_acks, 2);
	tb_test_dp_irq_cleanup(source);
}

static void tb_test_dp_clock_cleanup(struct tb_test_dp_source *source)
{
	struct tb_tunnel *tunnel = source->tunnel;
	int i;

	scoped_guard(mutex, &tunnel->tb->lock) {
		tb_dp_source_stop(tunnel, NULL);
		list_del_init(&tunnel->list);
	}
	tb_dp_source_unwatch(source->state.cookie, &source->loss, NULL);
	tunnel->dprx_started = false;
	tunnel->state = TB_TUNNEL_INACTIVE;
	for (i = 0; i < tunnel->npaths; i++)
		tunnel->paths[i]->activated = false;
}

static struct tb_test_dp_source *
tb_test_alloc_clock_source(struct kunit *test)
{
	struct tb_test_dp_source *source;
	struct list_head *tunnels;
	struct tb_nhi_ops *ops;

	source = tb_test_alloc_dp_source(test, &tunnels);
	tb_test_dp_begin(test, source, tunnels);
	ops = kunit_kzalloc(test, sizeof(*ops), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, ops);
	*ops = tb_test_dp_source_ops;
	ops->dp_clock = tb_test_dp_source_clock;
	source->nhi.ops = ops;
	INIT_WORK(&source->clock_work, tb_test_dp_clock_work);
	INIT_WORK(&source->unwatch_work, tb_test_dp_clock_unwatch_work);
	init_completion(&source->clock_entered);
	init_completion(&source->clock_release);
	init_completion(&source->lookup_entered);
	init_completion(&source->lookup_release);
	init_completion(&source->unwatch_entered);
	init_completion(&source->unwatch_done);
	return source;
}

static void tb_test_dp_callback_clock(struct kunit *test)
{
	struct tb_test_dp_source *source = tb_test_alloc_clock_source(test);
	struct tb_dp_source_route route = {};
	struct tb_tunnel *tunnel = source->tunnel;
	u64 id = source->state.cookie;

	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(0, &source->loss), -EINVAL);
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, NULL), -EINVAL);
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->loss), -ESTALE);
	KUNIT_ASSERT_EQ(test, tb_dp_source_prepare(id, &source->loss, NULL, &route), 0);
	KUNIT_EXPECT_TRUE(test, route.clock_on_callback);
	KUNIT_EXPECT_TRUE(test, source->state.armed);
	KUNIT_EXPECT_FALSE(test, source->state.consumed);
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->reply), -ESTALE);

	/* Receiver completion does not invalidate the prepared subscription. */
	tunnel->state = TB_TUNNEL_ACTIVE;
	KUNIT_EXPECT_EQ(test, tb_dp_source_validate(id, &source->loss), 0);
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->loss), 0);
	KUNIT_EXPECT_TRUE(test, source->state.clock_ready);
	KUNIT_EXPECT_EQ(test, source->clocks, 1);
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->loss), 0);
	KUNIT_EXPECT_EQ(test, source->clocks, 1);

	tunnel->paths[0]->activated = false;
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->loss), -ENOLINK);
	tunnel->paths[0]->activated = true;
	tunnel->dprx_canceled = true;
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->loss), -ENOLINK);
	tunnel->dprx_canceled = false;
	tb_dp_source_unwatch(id, &source->loss, NULL);
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->loss), -ESTALE);
	tb_test_dp_clock_cleanup(source);
}

static void tb_test_dp_clock_failure(struct kunit *test)
{
	struct tb_test_dp_source *source = tb_test_alloc_clock_source(test);
	struct tb_dp_source_route route = {};
	u64 id = source->state.cookie;

	KUNIT_ASSERT_EQ(test, tb_dp_source_prepare(id, &source->loss, NULL, &route), 0);
	source->clock_error = -EIO;
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->loss), -EIO);
	KUNIT_EXPECT_FALSE(test, source->state.clock_ready);
	KUNIT_EXPECT_TRUE(test, source->state.consumed);
	source->clock_error = 0;
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->loss), -EALREADY);
	KUNIT_EXPECT_EQ(test, source->clocks, 1);
	tb_test_dp_clock_cleanup(source);
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->loss), -ESTALE);
}

static void tb_test_dp_clock_unwatch(struct kunit *test)
{
	struct tb_test_dp_source *source = tb_test_alloc_clock_source(test);
	struct tb_dp_source_route route = {};
	u64 id = source->state.cookie;
	unsigned long entered;

	KUNIT_ASSERT_EQ(test, tb_dp_source_prepare(id, &source->loss, NULL, &route), 0);
	source->clock_gate = true;
	schedule_work(&source->clock_work);
	entered = wait_for_completion_timeout(&source->clock_entered, HZ);
	KUNIT_EXPECT_NE(test, entered, 0);
	if (!entered)
		goto done;
	schedule_work(&source->unwatch_work);
	entered = wait_for_completion_timeout(&source->unwatch_entered, HZ);
	KUNIT_EXPECT_NE(test, entered, 0);
	KUNIT_EXPECT_FALSE(test, completion_done(&source->unwatch_done));
	/* The registry mutex must remain available during provider polling. */
	KUNIT_EXPECT_TRUE(test, tb_dp_source_is_current(id, &source->loss));
done:
	complete_all(&source->clock_release);
	flush_work(&source->clock_work);
	flush_work(&source->unwatch_work);
	KUNIT_EXPECT_EQ(test, source->clock_result, 0);
	KUNIT_EXPECT_EQ(test, tb_dp_source_clock(id, &source->loss), -ESTALE);
	tb_test_dp_clock_cleanup(source);
}

static void tb_test_dp_clock_lookup_witness(struct tb *tb, u64 id)
{
	struct kunit *test = kunit_get_current_test();
	struct tb_test_dp_source *source = test->priv;

	if (id != source->lookup_cookie)
		return;
	source->lookup_calls++;
	KUNIT_EXPECT_PTR_EQ(test, tb, source->tunnel->tb);
	lockdep_assert_not_held(&tb->lock);
	KUNIT_EXPECT_FALSE(test, irqs_disabled());
	complete(&source->lookup_entered);
	/* The real domain reference is pinned; let unwatch/retirement win. */
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&source->lookup_release, 2 * HZ), 0);
}

static void tb_test_dp_clock_gate_lookup(struct kunit *test,
					 struct tb_test_dp_source *source, u64 id)
{
	test->priv = source;
	source->clock_test = test;
	source->clock_cookie = id;
	source->lookup_cookie = id;
	source->clock_result = -EINPROGRESS;
	kunit_activate_static_stub(test, tb_test_dp_clock_domain_lookup,
				   tb_test_dp_clock_lookup_witness);
	schedule_work(&source->clock_work);
}

static void tb_test_dp_clock_unwatch_before_domain(struct kunit *test)
{
	struct tb_test_dp_source *source = tb_test_alloc_clock_source(test);
	struct tb_dp_source_route route = {};
	u64 id = source->state.cookie;
	unsigned long entered;
	int ret;

	ret = tb_dp_source_prepare(id, &source->loss, NULL, &route);
	KUNIT_EXPECT_EQ(test, ret, 0);
	if (ret)
		goto cleanup;
	tb_test_dp_clock_gate_lookup(test, source, id);
	entered = wait_for_completion_timeout(&source->lookup_entered, HZ);
	KUNIT_EXPECT_NE(test, entered, 0);
	/* Public unwatch completes after lookup but before the clock takes tb->lock. */
	tb_dp_source_unwatch(id, &source->loss, NULL);
	KUNIT_EXPECT_FALSE(test, tb_dp_source_is_current(id, &source->loss));
	complete_all(&source->lookup_release);
	flush_work(&source->clock_work);
	KUNIT_EXPECT_EQ(test, source->lookup_calls, 1);
	KUNIT_EXPECT_EQ(test, source->clock_result, -ESTALE);
	KUNIT_EXPECT_EQ(test, source->clocks, 0);
	KUNIT_EXPECT_FALSE(test, source->state.consumed);
cleanup:
	tb_test_dp_clock_cleanup(source);
}

static void tb_test_dp_clock_replaced_before_domain(struct kunit *test)
{
	struct tb_test_dp_source *source = tb_test_alloc_clock_source(test);
	struct tb_dp_source_route route = {};
	struct tb_tunnel *tunnel = source->tunnel;
	u64 first = source->state.cookie, next = 0;
	unsigned long entered;
	int ret;

	ret = tb_dp_source_prepare(first, &source->loss, NULL, &route);
	KUNIT_EXPECT_EQ(test, ret, 0);
	if (ret)
		goto cleanup;
	tb_test_dp_clock_gate_lookup(test, source, first);
	entered = wait_for_completion_timeout(&source->lookup_entered, HZ);
	KUNIT_EXPECT_NE(test, entered, 0);
	scoped_guard(mutex, &tunnel->tb->lock) {
		tb_dp_source_stop(tunnel, NULL);
		tb_dp_source_start(tunnel);
		next = source->state.cookie;
	}
	KUNIT_EXPECT_NE(test, next, first);
	KUNIT_EXPECT_NE(test, next, 0);
	/* Drain the old subscription before legitimately reusing its work token. */
	tb_dp_source_unwatch(first, &source->loss, NULL);
	ret = tb_dp_source_prepare(next, &source->loss, NULL, &route);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, tb_dp_source_is_current(next, &source->loss));
	complete_all(&source->lookup_release);
	flush_work(&source->clock_work);
	KUNIT_EXPECT_EQ(test, source->lookup_calls, 1);
	KUNIT_EXPECT_EQ(test, source->clock_result, -ESTALE);
	KUNIT_EXPECT_EQ(test, source->clocks, 0);
	KUNIT_EXPECT_FALSE(test, source->state.consumed);
	/* The new ID remains usable; the old lookup cannot consume it. */
	if (!ret) {
		KUNIT_EXPECT_EQ(test, tb_dp_source_clock(next, &source->loss), 0);
		KUNIT_EXPECT_EQ(test, source->clocks, 1);
		KUNIT_EXPECT_TRUE(test, source->state.clock_ready);
	}
cleanup:
	tb_test_dp_clock_cleanup(source);
}

static void tb_test_dp_source_caps(struct kunit *test)
{
	struct apple_dp_limits limits;
	u32 cap, lanes;

	for (lanes = 0; lanes <= DP_COMMON_CAP_4_LANES; lanes++) {
		cap = FIELD_PREP(DP_COMMON_CAP_RATE_MASK, DP_COMMON_CAP_RATE_HBR2) |
		      FIELD_PREP(DP_COMMON_CAP_LANES_MASK, lanes);
		KUNIT_ASSERT_EQ(test, apple_dp_decode_limits(cap, cap, &limits), 0);
		KUNIT_EXPECT_EQ(test, limits.rate, 5400);
		KUNIT_EXPECT_EQ(test, limits.lanes, 1U << lanes);
	}

	cap = FIELD_PREP(DP_COMMON_CAP_RATE_MASK, DP_COMMON_CAP_RATE_HBR3);
	KUNIT_ASSERT_EQ(test, apple_dp_decode_limits(cap, cap, &limits), 0);
	KUNIT_EXPECT_EQ(test, limits.rate, 8100);
	KUNIT_EXPECT_EQ(test, limits.lanes, 1);

	/* Optional higher rates do not select a different line coding. */
	cap |= DP_COMMON_CAP_UHBR20;
	KUNIT_EXPECT_EQ(test, apple_dp_decode_limits(cap, cap, &limits), -ERANGE);
	cap |= DP_COMMON_CAP_UHBR10;
	KUNIT_ASSERT_EQ(test, apple_dp_decode_limits(cap, cap, &limits), 0);
	KUNIT_EXPECT_EQ(test, limits.rate, 8100);
	KUNIT_EXPECT_EQ(test, limits.lanes, 1);
	cap |= FIELD_PREP(DP_COMMON_CAP_LANES_MASK, DP_COMMON_CAP_4_LANES);
	KUNIT_ASSERT_EQ(test, apple_dp_decode_limits(cap, cap, &limits), 0);
	KUNIT_EXPECT_EQ(test, limits.rate, 8100);
	KUNIT_EXPECT_EQ(test, limits.lanes, 4);
	cap &= ~(DP_COMMON_CAP_UHBR10 | DP_COMMON_CAP_UHBR20);
	cap |= DP_COMMON_CAP_LANES_MASK;
	KUNIT_EXPECT_EQ(test, apple_dp_decode_limits(cap, cap, &limits), -ERANGE);
	cap = FIELD_PREP(DP_COMMON_CAP_RATE_MASK, DP_COMMON_CAP_RATE_HBR);
	KUNIT_EXPECT_EQ(test, apple_dp_decode_limits(cap, cap, &limits), -ERANGE);
}

static void tb_test_dp_tunnel_isolation(struct kunit *test)
{
	struct tb_switch *host, *dock, *display;
	struct tb_tunnel *local, *chained;
	struct tb_port *in1, *in2, *out1, *out2;
	struct list_head *tunnels;
	struct tb *tb;
	int i;

	host = alloc_host(test);
	dock = alloc_dev_default(test, host, 0x1, true);
	display = alloc_dev_default(test, dock, 0x701, true);
	tb = tb_test_alloc_domain(test, host, &tunnels);
	KUNIT_ASSERT_NOT_NULL(test, tb);

	in1 = &host->ports[5];
	in2 = &host->ports[6];
	out1 = &dock->ports[13];
	out2 = &display->ports[14];

	local = tb_tunnel_alloc_dp(NULL, in1, out1, 1, 0, 0,
				   tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, local);
	chained = tb_tunnel_alloc_dp(NULL, in2, out2, 1, 0, 0,
				     tb_test_dp_tunnel_active);
	if (!chained) {
		tb_tunnel_put(local);
		KUNIT_FAIL(test, "Failed to allocate the second DP tunnel");
		return;
	}

	mutex_lock(&tb->lock);
	list_add_tail(&local->list, tunnels);
	list_add_tail(&chained->list, tunnels);
	local->state = TB_TUNNEL_ACTIVE;
	for (i = 0; i < local->npaths; i++)
		local->paths[i]->activated = true;

	/* A second input must never fall back to the first active output. */
	KUNIT_EXPECT_NULL(test, tb_dp_tunnel_output(tb, in2));
	chained->state = TB_TUNNEL_ACTIVE;
	for (i = 0; i < chained->npaths; i++)
		chained->paths[i]->activated = true;
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_tunnel_output(tb, in1), out1);
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_tunnel_output(tb, in2), out2);

	/* Removing the downstream router leaves the dock output intact. */
	display->is_unplugged = true;
	KUNIT_EXPECT_NULL(test, tb_dp_tunnel_output(tb, in2));
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_tunnel_output(tb, in1), out1);
	list_del_init(&chained->list);
	KUNIT_EXPECT_NULL(test, tb_dp_tunnel_output(tb, in2));
	KUNIT_EXPECT_PTR_EQ(test, tb_dp_tunnel_output(tb, in1), out1);
	list_del_init(&local->list);
	mutex_unlock(&tb->lock);

	chained->state = TB_TUNNEL_INACTIVE;
	for (i = 0; i < chained->npaths; i++)
		chained->paths[i]->activated = false;
	local->state = TB_TUNNEL_INACTIVE;
	for (i = 0; i < local->npaths; i++)
		local->paths[i]->activated = false;
	tb_tunnel_put(chained);
	tb_tunnel_put(local);
}

static unsigned int tb_test_dp_preferred_min_rate(struct tb_nhi *nhi, u8 port)
{
	return port == 5 ? 5400 : 0;
}

static void tb_test_dp_source_budget(struct kunit *test)
{
	static const struct tb_nhi_ops ops = {
		.dp_preferred_min_rate = tb_test_dp_preferred_min_rate,
	};
	const u32 full = FIELD_PREP(DP_COMMON_CAP_RATE_MASK, DP_COMMON_CAP_RATE_HBR3) |
			 FIELD_PREP(DP_COMMON_CAP_LANES_MASK, DP_COMMON_CAP_4_LANES);
	struct tb_switch *host, *dock;
	struct list_head *tunnels;
	struct tb_port *in;
	struct tb *tb;
	u32 cap, initial;

	host = alloc_host(test);
	KUNIT_ASSERT_NOT_NULL(test, host);
	dock = alloc_dev_default(test, host, 0x1, true);
	KUNIT_ASSERT_NOT_NULL(test, dock);
	tb = tb_test_alloc_domain(test, host, &tunnels);
	KUNIT_ASSERT_NOT_NULL(test, tb);
	host->tb = tb;
	dock->tb = tb;
	tb->nhi = kunit_kzalloc(test, sizeof(*tb->nhi), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, tb->nhi);
	in = &host->ports[5];

	/* The default policy prefers HBR x4 over HBR2 x2. */
	cap = full;
	KUNIT_ASSERT_EQ(test, tb_dp_reduce_bandwidth(in, 8640, full, &cap), 0);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_rate(cap), 2700);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_lanes(cap), 4);

	tb->nhi->ops = &ops;
	cap = full | DP_COMMON_CAP_LTTPR_NS;
	KUNIT_ASSERT_EQ(test, tb_dp_reduce_bandwidth(in, 8640, full, &cap), 0);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_rate(cap), 5400);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_lanes(cap), 2);
	KUNIT_EXPECT_TRUE(test, cap & DP_COMMON_CAP_LTTPR_NS);

	/* A second stream can have 10080 Mb/s before DPTX negotiation. */
	initial = full | DP_COMMON_CAP_LTTPR_NS;
	KUNIT_ASSERT_EQ(test, tb_dp_reduce_bandwidth(in, 10080, full | DP_COMMON_CAP_BW_MODE,
						     &initial), 0);
	KUNIT_EXPECT_EQ(test, initial, cap);

	/* Skip RBR x4 if only HBR2 x1 can be prepared. */
	cap = full;
	KUNIT_ASSERT_EQ(test, tb_dp_reduce_bandwidth(in, 5184, full, &cap), 0);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_rate(cap), 5400);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_lanes(cap), 1);
	cap = full;
	/* No preferred combination fits. Keep the ordinary fallback. */
	KUNIT_ASSERT_EQ(test, tb_dp_reduce_bandwidth(in, 4319, full, &cap), 0);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_rate(cap), 1620);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_lanes(cap), 2);
	cap = full;
	KUNIT_EXPECT_EQ(test, tb_dp_reduce_bandwidth(in, 1295, full, &cap), -ENOSR);
	KUNIT_EXPECT_EQ(test, cap, full);

	/* Preserve extended capabilities while limiting the initial link. */
	cap = full | DP_COMMON_CAP_UHBR10;
	KUNIT_ASSERT_EQ(test, tb_dp_reduce_bandwidth(in, 8640, full, &cap), 0);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_rate(cap), 5400);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_lanes(cap), 2);
	KUNIT_EXPECT_TRUE(test, cap & DP_COMMON_CAP_UHBR10);
	cap = full;

	/* Do not apply the host limit to another input or another router. */
	in = &host->ports[6];
	KUNIT_ASSERT_EQ(test, tb_dp_reduce_bandwidth(in, 8640, full, &cap), 0);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_rate(cap), 2700);
	cap = full;
	in = &dock->ports[5];
	KUNIT_ASSERT_EQ(test, tb_dp_reduce_bandwidth(in, 8640, full, &cap), 0);
	KUNIT_EXPECT_EQ(test, tb_dp_cap_get_rate(cap), 2700);
}

static void tb_test_dp_usb3_budget(struct kunit *test)
{
	struct tb_switch *host, *dock, *display;
	struct tb_tunnel usb3 = {};
	struct tb_port *in, *out;

	host = alloc_host(test);
	KUNIT_ASSERT_NOT_NULL(test, host);
	dock = alloc_dev_default(test, host, 0x1, true);
	KUNIT_ASSERT_NOT_NULL(test, dock);
	display = alloc_dev_default(test, dock, 0x701, true);
	KUNIT_ASSERT_NOT_NULL(test, display);
	usb3.src_port = &host->ports[12];
	usb3.allocated_down = 9000;
	in = &host->ports[5];
	out = &dock->ports[13];

	/* Leave hardware allocations alone. */
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(in, out, &usb3, 36000, 13500), 13500);
	host->no_usb3_bw_alloc = true;
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(in, out, &usb3, 36000, 13500), 10080);
	out = &display->ports[13];
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(in, out, &usb3, 36000, 13500), 10080);
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(in, out, &usb3, 36000, 9000), 9000);
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(in, out, &usb3, 18000, 13500), 13500);
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(in, out, &usb3, 72000, 13500), 13500);
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(in, out, &usb3, 34919, 13500), 13500);
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(in, out, &usb3, 34920, 13500), 9000);
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(in, &dock->ports[16], &usb3,
						36000, 13500), 13500);
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(usb3.src_port, out, &usb3,
						36000, 13500), 13500);
	usb3.allocated_down = 18000;
	KUNIT_EXPECT_EQ(test, tb_dp_usb3_budget(in, out, &usb3, 36000, 27000), 27000);
}

static void tb_test_tunnel_usb3(struct kunit *test)
{
	struct tb_switch *host, *dev1, *dev2;
	struct tb_tunnel *tunnel1, *tunnel2;
	struct tb_port *down, *up;

	/*
	 * Create USB3 tunnel between host and two devices.
	 *
	 *   [Host]
	 *    1 |
	 *    1 |
	 *  [Device #1]
	 *          \ 7
	 *           \ 1
	 *         [Device #2]
	 */
	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	dev2 = alloc_dev_default(test, dev1, 0x701, true);

	down = &host->ports[12];
	up = &dev1->ports[16];
	tunnel1 = tb_tunnel_alloc_usb3(NULL, up, down, 0, 0);
	KUNIT_ASSERT_NOT_NULL(test, tunnel1);
	KUNIT_EXPECT_EQ(test, tunnel1->type, TB_TUNNEL_USB3);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->src_port, down);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->dst_port, up);
	KUNIT_ASSERT_EQ(test, tunnel1->npaths, 2);
	KUNIT_ASSERT_EQ(test, tunnel1->paths[0]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->paths[0]->hops[0].in_port, down);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->paths[0]->hops[1].out_port, up);
	KUNIT_ASSERT_EQ(test, tunnel1->paths[1]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->paths[1]->hops[0].in_port, up);
	KUNIT_EXPECT_PTR_EQ(test, tunnel1->paths[1]->hops[1].out_port, down);

	down = &dev1->ports[17];
	up = &dev2->ports[16];
	tunnel2 = tb_tunnel_alloc_usb3(NULL, up, down, 0, 0);
	KUNIT_ASSERT_NOT_NULL(test, tunnel2);
	KUNIT_EXPECT_EQ(test, tunnel2->type, TB_TUNNEL_USB3);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->src_port, down);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->dst_port, up);
	KUNIT_ASSERT_EQ(test, tunnel2->npaths, 2);
	KUNIT_ASSERT_EQ(test, tunnel2->paths[0]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->paths[0]->hops[0].in_port, down);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->paths[0]->hops[1].out_port, up);
	KUNIT_ASSERT_EQ(test, tunnel2->paths[1]->path_length, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->paths[1]->hops[0].in_port, up);
	KUNIT_EXPECT_PTR_EQ(test, tunnel2->paths[1]->hops[1].out_port, down);

	tb_tunnel_put(tunnel2);
	tb_tunnel_put(tunnel1);
}

static void tb_test_tunnel_port_on_path(struct kunit *test)
{
	struct tb_switch *host, *dev1, *dev2, *dev3, *dev4, *dev5;
	struct tb_port *in, *out, *port;
	struct tb_tunnel *dp_tunnel;

	/*
	 *          [Host]
	 *           3 |
	 *           1 |
	 *         [Device #1]
	 *       3 /   | 5  \ 7
	 *      1 /    |     \ 1
	 * [Device #2] |    [Device #4]
	 *             | 1
	 *         [Device #3]
	 *             | 5
	 *             | 1
	 *         [Device #5]
	 */
	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x3, true);
	dev2 = alloc_dev_with_dpin(test, dev1, 0x303, true);
	dev3 = alloc_dev_default(test, dev1, 0x503, true);
	dev4 = alloc_dev_default(test, dev1, 0x703, true);
	dev5 = alloc_dev_default(test, dev3, 0x50503, true);

	in = &dev2->ports[13];
	out = &dev5->ports[13];

	dp_tunnel = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0,
				       tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, dp_tunnel);

	KUNIT_EXPECT_TRUE(test, tb_tunnel_port_on_path(dp_tunnel, in));
	KUNIT_EXPECT_TRUE(test, tb_tunnel_port_on_path(dp_tunnel, out));

	port = &host->ports[8];
	KUNIT_EXPECT_FALSE(test, tb_tunnel_port_on_path(dp_tunnel, port));

	port = &host->ports[3];
	KUNIT_EXPECT_FALSE(test, tb_tunnel_port_on_path(dp_tunnel, port));

	port = &dev1->ports[1];
	KUNIT_EXPECT_FALSE(test, tb_tunnel_port_on_path(dp_tunnel, port));

	port = &dev1->ports[3];
	KUNIT_EXPECT_TRUE(test, tb_tunnel_port_on_path(dp_tunnel, port));

	port = &dev1->ports[5];
	KUNIT_EXPECT_TRUE(test, tb_tunnel_port_on_path(dp_tunnel, port));

	port = &dev1->ports[7];
	KUNIT_EXPECT_FALSE(test, tb_tunnel_port_on_path(dp_tunnel, port));

	port = &dev3->ports[1];
	KUNIT_EXPECT_TRUE(test, tb_tunnel_port_on_path(dp_tunnel, port));

	port = &dev5->ports[1];
	KUNIT_EXPECT_TRUE(test, tb_tunnel_port_on_path(dp_tunnel, port));

	port = &dev4->ports[1];
	KUNIT_EXPECT_FALSE(test, tb_tunnel_port_on_path(dp_tunnel, port));

	tb_tunnel_put(dp_tunnel);
}

static void tb_test_tunnel_dma(struct kunit *test)
{
	struct tb_port *nhi, *port;
	struct tb_tunnel *tunnel;
	struct tb_switch *host;

	/*
	 * Create DMA tunnel from NHI to port 1 and back.
	 *
	 *   [Host 1]
	 *    1 ^ In HopID 1 -> Out HopID 8
	 *      |
	 *      v In HopID 8 -> Out HopID 1
	 * ............ Domain border
	 *      |
	 *   [Host 2]
	 */
	host = alloc_host(test);
	nhi = &host->ports[7];
	port = &host->ports[1];

	tunnel = tb_tunnel_alloc_dma(NULL, nhi, port, 8, 1, 8, 1);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->type, TB_TUNNEL_DMA);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->src_port, nhi);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->dst_port, port);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, 2);
	/* RX path */
	KUNIT_ASSERT_EQ(test, tunnel->paths[0]->path_length, 1);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].in_port, port);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[0].in_hop_index, 8);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].out_port, nhi);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[0].next_hop_index, 1);
	/* TX path */
	KUNIT_ASSERT_EQ(test, tunnel->paths[1]->path_length, 1);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[0].in_port, nhi);
	KUNIT_EXPECT_EQ(test, tunnel->paths[1]->hops[0].in_hop_index, 1);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[0].out_port, port);
	KUNIT_EXPECT_EQ(test, tunnel->paths[1]->hops[0].next_hop_index, 8);

	tb_tunnel_put(tunnel);
}

static void tb_test_tunnel_dma_rx(struct kunit *test)
{
	struct tb_port *nhi, *port;
	struct tb_tunnel *tunnel;
	struct tb_switch *host;

	/*
	 * Create DMA RX tunnel from port 1 to NHI.
	 *
	 *   [Host 1]
	 *    1 ^
	 *      |
	 *      | In HopID 15 -> Out HopID 2
	 * ............ Domain border
	 *      |
	 *   [Host 2]
	 */
	host = alloc_host(test);
	nhi = &host->ports[7];
	port = &host->ports[1];

	tunnel = tb_tunnel_alloc_dma(NULL, nhi, port, -1, -1, 15, 2);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->type, TB_TUNNEL_DMA);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->src_port, nhi);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->dst_port, port);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, 1);
	/* RX path */
	KUNIT_ASSERT_EQ(test, tunnel->paths[0]->path_length, 1);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].in_port, port);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[0].in_hop_index, 15);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].out_port, nhi);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[0].next_hop_index, 2);

	tb_tunnel_put(tunnel);
}

static void tb_test_tunnel_dma_tx(struct kunit *test)
{
	struct tb_port *nhi, *port;
	struct tb_tunnel *tunnel;
	struct tb_switch *host;

	/*
	 * Create DMA TX tunnel from NHI to port 1.
	 *
	 *   [Host 1]
	 *    1 | In HopID 2 -> Out HopID 15
	 *      |
	 *      v
	 * ............ Domain border
	 *      |
	 *   [Host 2]
	 */
	host = alloc_host(test);
	nhi = &host->ports[7];
	port = &host->ports[1];

	tunnel = tb_tunnel_alloc_dma(NULL, nhi, port, 15, 2, -1, -1);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->type, TB_TUNNEL_DMA);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->src_port, nhi);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->dst_port, port);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, 1);
	/* TX path */
	KUNIT_ASSERT_EQ(test, tunnel->paths[0]->path_length, 1);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].in_port, nhi);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[0].in_hop_index, 2);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].out_port, port);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[0].next_hop_index, 15);

	tb_tunnel_put(tunnel);
}

static void tb_test_tunnel_dma_chain(struct kunit *test)
{
	struct tb_switch *host, *dev1, *dev2;
	struct tb_port *nhi, *port;
	struct tb_tunnel *tunnel;

	/*
	 * Create DMA tunnel from NHI to Device #2 port 3 and back.
	 *
	 *   [Host 1]
	 *    1 ^ In HopID 1 -> Out HopID x
	 *      |
	 *    1 | In HopID x -> Out HopID 1
	 *  [Device #1]
	 *         7 \
	 *          1 \
	 *         [Device #2]
	 *           3 | In HopID x -> Out HopID 8
	 *             |
	 *             v In HopID 8 -> Out HopID x
	 * ............ Domain border
	 *             |
	 *          [Host 2]
	 */
	host = alloc_host(test);
	dev1 = alloc_dev_default(test, host, 0x1, true);
	dev2 = alloc_dev_default(test, dev1, 0x701, true);

	nhi = &host->ports[7];
	port = &dev2->ports[3];
	tunnel = tb_tunnel_alloc_dma(NULL, nhi, port, 8, 1, 8, 1);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->type, TB_TUNNEL_DMA);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->src_port, nhi);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->dst_port, port);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, 2);
	/* RX path */
	KUNIT_ASSERT_EQ(test, tunnel->paths[0]->path_length, 3);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].in_port, port);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[0].in_hop_index, 8);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[0].out_port,
			    &dev2->ports[1]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[1].in_port,
			    &dev1->ports[7]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[1].out_port,
			    &dev1->ports[1]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[2].in_port,
			    &host->ports[1]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[0]->hops[2].out_port, nhi);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[2].next_hop_index, 1);
	/* TX path */
	KUNIT_ASSERT_EQ(test, tunnel->paths[1]->path_length, 3);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[0].in_port, nhi);
	KUNIT_EXPECT_EQ(test, tunnel->paths[1]->hops[0].in_hop_index, 1);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[1].in_port,
			    &dev1->ports[1]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[1].out_port,
			    &dev1->ports[7]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[2].in_port,
			    &dev2->ports[1]);
	KUNIT_EXPECT_PTR_EQ(test, tunnel->paths[1]->hops[2].out_port, port);
	KUNIT_EXPECT_EQ(test, tunnel->paths[1]->hops[2].next_hop_index, 8);

	tb_tunnel_put(tunnel);
}

static void tb_test_tunnel_dma_match(struct kunit *test)
{
	struct tb_port *nhi, *port;
	struct tb_tunnel *tunnel;
	struct tb_switch *host;

	host = alloc_host(test);
	nhi = &host->ports[7];
	port = &host->ports[1];

	tunnel = tb_tunnel_alloc_dma(NULL, nhi, port, 15, 1, 15, 1);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);

	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, 15, 1, 15, 1));
	KUNIT_ASSERT_FALSE(test, tb_tunnel_match_dma(tunnel, 8, 1, 15, 1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, -1, 15, 1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, 15, 1, -1, -1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, 15, -1, -1, -1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, 1, -1, -1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, -1, 15, -1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, -1, -1, 1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, -1, -1, -1));
	KUNIT_ASSERT_FALSE(test, tb_tunnel_match_dma(tunnel, 8, -1, 8, -1));

	tb_tunnel_put(tunnel);

	tunnel = tb_tunnel_alloc_dma(NULL, nhi, port, 15, 1, -1, -1);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, 15, 1, -1, -1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, 15, -1, -1, -1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, 1, -1, -1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, -1, -1, -1));
	KUNIT_ASSERT_FALSE(test, tb_tunnel_match_dma(tunnel, 15, 1, 15, 1));
	KUNIT_ASSERT_FALSE(test, tb_tunnel_match_dma(tunnel, -1, -1, 15, 1));
	KUNIT_ASSERT_FALSE(test, tb_tunnel_match_dma(tunnel, 15, 11, -1, -1));

	tb_tunnel_put(tunnel);

	tunnel = tb_tunnel_alloc_dma(NULL, nhi, port, -1, -1, 15, 11);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, -1, 15, 11));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, -1, 15, -1));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, -1, -1, 11));
	KUNIT_ASSERT_TRUE(test, tb_tunnel_match_dma(tunnel, -1, -1, -1, -1));
	KUNIT_ASSERT_FALSE(test, tb_tunnel_match_dma(tunnel, -1, -1, 15, 1));
	KUNIT_ASSERT_FALSE(test, tb_tunnel_match_dma(tunnel, -1, -1, 10, 11));
	KUNIT_ASSERT_FALSE(test, tb_tunnel_match_dma(tunnel, 15, 11, -1, -1));

	tb_tunnel_put(tunnel);
}

static void tb_test_credit_alloc_legacy_not_bonded(struct kunit *test)
{
	struct tb_switch *host, *dev;
	struct tb_port *up, *down;
	struct tb_tunnel *tunnel;
	struct tb_path *path;

	host = alloc_host(test);
	dev = alloc_dev_default(test, host, 0x1, false);

	down = &host->ports[8];
	up = &dev->ports[9];
	tunnel = tb_tunnel_alloc_pci(NULL, up, down);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, (size_t)2);

	path = tunnel->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 16U);

	path = tunnel->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 16U);

	tb_tunnel_put(tunnel);
}

static void tb_test_credit_alloc_legacy_bonded(struct kunit *test)
{
	struct tb_switch *host, *dev;
	struct tb_port *up, *down;
	struct tb_tunnel *tunnel;
	struct tb_path *path;

	host = alloc_host(test);
	dev = alloc_dev_default(test, host, 0x1, true);

	down = &host->ports[8];
	up = &dev->ports[9];
	tunnel = tb_tunnel_alloc_pci(NULL, up, down);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, (size_t)2);

	path = tunnel->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 32U);

	path = tunnel->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 32U);

	tb_tunnel_put(tunnel);
}

static void tb_test_credit_alloc_pcie(struct kunit *test)
{
	struct tb_switch *host, *dev;
	struct tb_port *up, *down;
	struct tb_tunnel *tunnel;
	struct tb_path *path;

	host = alloc_host_usb4(test);
	dev = alloc_dev_usb4(test, host, 0x1, true);

	down = &host->ports[8];
	up = &dev->ports[9];
	tunnel = tb_tunnel_alloc_pci(NULL, up, down);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, (size_t)2);

	path = tunnel->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 32U);

	path = tunnel->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 64U);

	tb_tunnel_put(tunnel);
}

static void tb_test_credit_alloc_without_dp(struct kunit *test)
{
	struct tb_switch *host, *dev;
	struct tb_port *up, *down;
	struct tb_tunnel *tunnel;
	struct tb_path *path;

	host = alloc_host_usb4(test);
	dev = alloc_dev_without_dp(test, host, 0x1, true);

	/*
	 * The device has no DP therefore baMinDPmain = baMinDPaux = 0
	 *
	 * Create PCIe path with buffers less than baMaxPCIe.
	 *
	 * For a device with buffers configurations:
	 * baMaxUSB3 = 109
	 * baMinDPaux = 0
	 * baMinDPmain = 0
	 * baMaxPCIe = 30
	 * baMaxHI = 1
	 * Remaining Buffers = Total - (CP + DP) = 120 - (2 + 0) = 118
	 * PCIe Credits = Max(6, Min(baMaxPCIe, Remaining Buffers - baMaxUSB3)
	 *		= Max(6, Min(30, 9) = 9
	 */
	down = &host->ports[8];
	up = &dev->ports[9];
	tunnel = tb_tunnel_alloc_pci(NULL, up, down);
	KUNIT_ASSERT_TRUE(test, tunnel != NULL);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, (size_t)2);

	/* PCIe downstream path */
	path = tunnel->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 9U);

	/* PCIe upstream path */
	path = tunnel->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 64U);

	tb_tunnel_put(tunnel);
}

static void tb_test_credit_alloc_dp(struct kunit *test)
{
	struct tb_switch *host, *dev;
	struct tb_port *in, *out;
	struct tb_tunnel *tunnel;
	struct tb_path *path;

	host = alloc_host_usb4(test);
	dev = alloc_dev_usb4(test, host, 0x1, true);

	in = &host->ports[5];
	out = &dev->ports[14];

	tunnel = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0,
				    tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, (size_t)3);

	/* Video (main) path */
	path = tunnel->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 12U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 18U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 0U);

	/* AUX TX */
	path = tunnel->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 1U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 1U);

	/* AUX RX */
	path = tunnel->paths[2];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 1U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 1U);

	tb_tunnel_put(tunnel);
}

static void tb_test_credit_alloc_dp_full(struct kunit *test)
{
	struct tb_switch *host, *dock, *dev;
	struct tb_port *in, *out, *up;
	struct tb_tunnel *tunnel;

	host = alloc_host_usb4(test);
	dock = alloc_dev_usb4(test, host, 0x1, true);
	dev = alloc_dev_usb4(test, dock, 0x301, true);
	in = &host->ports[5];
	out = &dev->ports[14];
	up = &dock->ports[1];

	/* The intermediate router has buffers for just two streams. */
	dock->max_usb3_credits = 0;
	dock->max_pcie_credits = 0;
	dock->max_dma_credits = 1;
	up->total_credits = 42;

	up->config.nfc_credits = 2 * dock->min_dp_main_credits;
	tunnel = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0, tb_test_dp_tunnel_active);
	KUNIT_EXPECT_NULL(test, tunnel);
	if (tunnel)
		tb_tunnel_put(tunnel);

	/* The failed attempt must release the path and its Hop IDs. */
	up->config.nfc_credits = dock->min_dp_main_credits;
	tunnel = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0, tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->path_length, 3);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[1].nfc_credits, 18U);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[2].nfc_credits, 18U);
	tb_tunnel_put(tunnel);
}

static void tb_test_credit_alloc_dp_single_lane(struct kunit *test)
{
	struct tb_switch *host, *dev;
	struct tb_tunnel *tunnel;

	host = alloc_host_usb4(test);
	dev = alloc_dev_usb4(test, host, 0x1, false);

	/* 60 buffers less control, USB3 and one DP stream leave 25 for PCIe. */
	tunnel = tb_tunnel_alloc_dp(NULL, &host->ports[5], &dev->ports[13],
				    0, 0, 0, tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[1].nfc_credits, 18U);
	tb_tunnel_put(tunnel);

	dev->ports[1].config.nfc_credits = dev->min_dp_main_credits;
	tunnel = tb_tunnel_alloc_dp(NULL, &host->ports[6], &dev->ports[14],
				    0, 0, 0, tb_test_dp_tunnel_active);
	KUNIT_EXPECT_NULL(test, tunnel);
	if (tunnel)
		tb_tunnel_put(tunnel);

	tunnel = tb_tunnel_alloc_pci(NULL, &dev->ports[9], &host->ports[8]);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_EXPECT_EQ(test, tunnel->paths[0]->hops[1].initial_credits, 25U);
	tb_tunnel_put(tunnel);
}

static void tb_test_credit_alloc_usb3(struct kunit *test)
{
	struct tb_switch *host, *dev;
	struct tb_port *up, *down;
	struct tb_tunnel *tunnel;
	struct tb_path *path;

	host = alloc_host_usb4(test);
	dev = alloc_dev_usb4(test, host, 0x1, true);

	down = &host->ports[12];
	up = &dev->ports[16];
	tunnel = tb_tunnel_alloc_usb3(NULL, up, down, 0, 0);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, (size_t)2);

	path = tunnel->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 14U);

	path = tunnel->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 32U);

	tb_tunnel_put(tunnel);
}

static void tb_test_credit_alloc_dma(struct kunit *test)
{
	struct tb_switch *host, *dev;
	struct tb_port *nhi, *port;
	struct tb_tunnel *tunnel;
	struct tb_path *path;

	host = alloc_host_usb4(test);
	dev = alloc_dev_usb4(test, host, 0x1, true);

	nhi = &host->ports[7];
	port = &dev->ports[3];

	tunnel = tb_tunnel_alloc_dma(NULL, nhi, port, 8, 1, 8, 1);
	KUNIT_ASSERT_NOT_NULL(test, tunnel);
	KUNIT_ASSERT_EQ(test, tunnel->npaths, (size_t)2);

	/* DMA RX */
	path = tunnel->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 14U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 14U);

	/* DMA TX */
	path = tunnel->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 14U);

	tb_tunnel_put(tunnel);
}

static void tb_test_credit_alloc_dma_multiple(struct kunit *test)
{
	struct tb_tunnel *tunnel1, *tunnel2, *tunnel3;
	struct tb_switch *host, *dev;
	struct tb_port *nhi, *port;
	struct tb_path *path;

	host = alloc_host_usb4(test);
	dev = alloc_dev_usb4(test, host, 0x1, true);

	nhi = &host->ports[7];
	port = &dev->ports[3];

	/*
	 * Create three DMA tunnels through the same ports. With the
	 * default buffers we should be able to create two and the last
	 * one fails.
	 *
	 * For default host we have following buffers for DMA:
	 *
	 *   120 - (2 + 2 * (1 + 0) + 32 + 64 + spare) = 20
	 *
	 * For device we have following:
	 *
	 *  120 - (2 + 2 * (1 + 18) + 14 + 32 + spare) = 34
	 *
	 * spare = 14 + 1 = 15
	 *
	 * So on host the first tunnel gets 14 and the second gets the
	 * remaining 1 and then we run out of buffers.
	 */
	tunnel1 = tb_tunnel_alloc_dma(NULL, nhi, port, 8, 1, 8, 1);
	KUNIT_ASSERT_NOT_NULL(test, tunnel1);
	KUNIT_ASSERT_EQ(test, tunnel1->npaths, (size_t)2);

	path = tunnel1->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 14U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 14U);

	path = tunnel1->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 14U);

	tunnel2 = tb_tunnel_alloc_dma(NULL, nhi, port, 9, 2, 9, 2);
	KUNIT_ASSERT_NOT_NULL(test, tunnel2);
	KUNIT_ASSERT_EQ(test, tunnel2->npaths, (size_t)2);

	path = tunnel2->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 14U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 1U);

	path = tunnel2->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 1U);

	tunnel3 = tb_tunnel_alloc_dma(NULL, nhi, port, 10, 3, 10, 3);
	KUNIT_ASSERT_NULL(test, tunnel3);

	/*
	 * Release the first DMA tunnel. That should make 14 buffers
	 * available for the next tunnel.
	 */
	tb_tunnel_put(tunnel1);

	tunnel3 = tb_tunnel_alloc_dma(NULL, nhi, port, 10, 3, 10, 3);
	KUNIT_ASSERT_NOT_NULL(test, tunnel3);

	path = tunnel3->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 14U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 14U);

	path = tunnel3->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 14U);

	tb_tunnel_put(tunnel3);
	tb_tunnel_put(tunnel2);
}

static struct tb_tunnel *TB_TEST_PCIE_TUNNEL(struct kunit *test,
			struct tb_switch *host, struct tb_switch *dev)
{
	struct tb_port *up, *down;
	struct tb_tunnel *pcie_tunnel;
	struct tb_path *path;

	down = &host->ports[8];
	up = &dev->ports[9];
	pcie_tunnel = tb_tunnel_alloc_pci(NULL, up, down);
	KUNIT_ASSERT_NOT_NULL(test, pcie_tunnel);
	KUNIT_ASSERT_EQ(test, pcie_tunnel->npaths, (size_t)2);

	path = pcie_tunnel->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 32U);

	path = pcie_tunnel->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 64U);

	return pcie_tunnel;
}

static struct tb_tunnel *TB_TEST_DP_TUNNEL1(struct kunit *test,
			struct tb_switch *host, struct tb_switch *dev)
{
	struct tb_port *in, *out;
	struct tb_tunnel *dp_tunnel1;
	struct tb_path *path;

	in = &host->ports[5];
	out = &dev->ports[13];
	dp_tunnel1 = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0,
					tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, dp_tunnel1);
	KUNIT_ASSERT_EQ(test, dp_tunnel1->npaths, (size_t)3);

	path = dp_tunnel1->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 12U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 18U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 0U);

	path = dp_tunnel1->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 1U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 1U);

	path = dp_tunnel1->paths[2];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 1U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 1U);

	return dp_tunnel1;
}

static struct tb_tunnel *TB_TEST_DP_TUNNEL2(struct kunit *test,
			struct tb_switch *host, struct tb_switch *dev)
{
	struct tb_port *in, *out;
	struct tb_tunnel *dp_tunnel2;
	struct tb_path *path;

	in = &host->ports[6];
	out = &dev->ports[14];
	dp_tunnel2 = tb_tunnel_alloc_dp(NULL, in, out, 1, 0, 0,
					tb_test_dp_tunnel_active);
	KUNIT_ASSERT_NOT_NULL(test, dp_tunnel2);
	KUNIT_ASSERT_EQ(test, dp_tunnel2->npaths, (size_t)3);

	path = dp_tunnel2->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 12U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 18U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 0U);

	path = dp_tunnel2->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 1U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 1U);

	path = dp_tunnel2->paths[2];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 1U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 1U);

	return dp_tunnel2;
}

static struct tb_tunnel *TB_TEST_USB3_TUNNEL(struct kunit *test,
			struct tb_switch *host, struct tb_switch *dev)
{
	struct tb_port *up, *down;
	struct tb_tunnel *usb3_tunnel;
	struct tb_path *path;

	down = &host->ports[12];
	up = &dev->ports[16];
	usb3_tunnel = tb_tunnel_alloc_usb3(NULL, up, down, 0, 0);
	KUNIT_ASSERT_NOT_NULL(test, usb3_tunnel);
	KUNIT_ASSERT_EQ(test, usb3_tunnel->npaths, (size_t)2);

	path = usb3_tunnel->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 14U);

	path = usb3_tunnel->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 7U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 32U);

	return usb3_tunnel;
}

static struct tb_tunnel *TB_TEST_DMA_TUNNEL1(struct kunit *test,
			struct tb_switch *host, struct tb_switch *dev)
{
	struct tb_port *nhi, *port;
	struct tb_tunnel *dma_tunnel1;
	struct tb_path *path;

	nhi = &host->ports[7];
	port = &dev->ports[3];
	dma_tunnel1 = tb_tunnel_alloc_dma(NULL, nhi, port, 8, 1, 8, 1);
	KUNIT_ASSERT_NOT_NULL(test, dma_tunnel1);
	KUNIT_ASSERT_EQ(test, dma_tunnel1->npaths, (size_t)2);

	path = dma_tunnel1->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 14U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 14U);

	path = dma_tunnel1->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 14U);

	return dma_tunnel1;
}

static struct tb_tunnel *TB_TEST_DMA_TUNNEL2(struct kunit *test,
			struct tb_switch *host, struct tb_switch *dev)
{
	struct tb_port *nhi, *port;
	struct tb_tunnel *dma_tunnel2;
	struct tb_path *path;

	nhi = &host->ports[7];
	port = &dev->ports[3];
	dma_tunnel2 = tb_tunnel_alloc_dma(NULL, nhi, port, 9, 2, 9, 2);
	KUNIT_ASSERT_NOT_NULL(test, dma_tunnel2);
	KUNIT_ASSERT_EQ(test, dma_tunnel2->npaths, (size_t)2);

	path = dma_tunnel2->paths[0];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 14U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 1U);

	path = dma_tunnel2->paths[1];
	KUNIT_ASSERT_EQ(test, path->path_length, 2);
	KUNIT_EXPECT_EQ(test, path->hops[0].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[0].initial_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].nfc_credits, 0U);
	KUNIT_EXPECT_EQ(test, path->hops[1].initial_credits, 1U);

	return dma_tunnel2;
}

static void tb_test_credit_alloc_all(struct kunit *test)
{
	struct tb_tunnel *pcie_tunnel, *dp_tunnel1, *dp_tunnel2, *usb3_tunnel;
	struct tb_tunnel *dma_tunnel1, *dma_tunnel2;
	struct tb_switch *host, *dev;

	/*
	 * Create PCIe, 2 x DP, USB 3.x and two DMA tunnels from host to
	 * device. Expectation is that all these can be established with
	 * the default credit allocation found in Intel hardware.
	 */

	host = alloc_host_usb4(test);
	dev = alloc_dev_usb4(test, host, 0x1, true);

	pcie_tunnel = TB_TEST_PCIE_TUNNEL(test, host, dev);
	dp_tunnel1 = TB_TEST_DP_TUNNEL1(test, host, dev);
	dp_tunnel2 = TB_TEST_DP_TUNNEL2(test, host, dev);
	usb3_tunnel = TB_TEST_USB3_TUNNEL(test, host, dev);
	dma_tunnel1 = TB_TEST_DMA_TUNNEL1(test, host, dev);
	dma_tunnel2 = TB_TEST_DMA_TUNNEL2(test, host, dev);

	tb_tunnel_put(dma_tunnel2);
	tb_tunnel_put(dma_tunnel1);
	tb_tunnel_put(usb3_tunnel);
	tb_tunnel_put(dp_tunnel2);
	tb_tunnel_put(dp_tunnel1);
	tb_tunnel_put(pcie_tunnel);
}

static const u32 root_directory[] = {
	0x55584401,	/* "UXD" v1 */
	0x00000018,	/* Root directory length */
	0x76656e64,	/* "vend" */
	0x6f726964,	/* "orid" */
	0x76000001,	/* "v" R 1 */
	0x00000a27,	/* Immediate value, ! Vendor ID */
	0x76656e64,	/* "vend" */
	0x6f726964,	/* "orid" */
	0x74000003,	/* "t" R 3 */
	0x0000001a,	/* Text leaf offset, (“Apple Inc.”) */
	0x64657669,	/* "devi" */
	0x63656964,	/* "ceid" */
	0x76000001,	/* "v" R 1 */
	0x0000000a,	/* Immediate value, ! Device ID */
	0x64657669,	/* "devi" */
	0x63656964,	/* "ceid" */
	0x74000003,	/* "t" R 3 */
	0x0000001d,	/* Text leaf offset, (“Macintosh”) */
	0x64657669,	/* "devi" */
	0x63657276,	/* "cerv" */
	0x76000001,	/* "v" R 1 */
	0x80000100,	/* Immediate value, Device Revision */
	0x6e657477,	/* "netw" */
	0x6f726b00,	/* "ork" */
	0x44000014,	/* "D" R 20 */
	0x00000021,	/* Directory data offset, (Network Directory) */
	0x4170706c,	/* "Appl" */
	0x6520496e,	/* "e In" */
	0x632e0000,	/* "c." ! */
	0x4d616369,	/* "Maci" */
	0x6e746f73,	/* "ntos" */
	0x68000000,	/* "h" */
	0x00000000,	/* padding */
	0xca8961c6,	/* Directory UUID, Network Directory */
	0x9541ce1c,	/* Directory UUID, Network Directory */
	0x5949b8bd,	/* Directory UUID, Network Directory */
	0x4f5a5f2e,	/* Directory UUID, Network Directory */
	0x70727463,	/* "prtc" */
	0x69640000,	/* "id" */
	0x76000001,	/* "v" R 1 */
	0x00000001,	/* Immediate value, Network Protocol ID */
	0x70727463,	/* "prtc" */
	0x76657273,	/* "vers" */
	0x76000001,	/* "v" R 1 */
	0x00000001,	/* Immediate value, Network Protocol Version */
	0x70727463,	/* "prtc" */
	0x72657673,	/* "revs" */
	0x76000001,	/* "v" R 1 */
	0x00000001,	/* Immediate value, Network Protocol Revision */
	0x70727463,	/* "prtc" */
	0x73746e73,	/* "stns" */
	0x76000001,	/* "v" R 1 */
	0x00000000,	/* Immediate value, Network Protocol Settings */
};

static const uuid_t network_dir_uuid =
	UUID_INIT(0xc66189ca, 0x1cce, 0x4195,
		  0xbd, 0xb8, 0x49, 0x59, 0x2e, 0x5f, 0x5a, 0x4f);

static void tb_test_property_parse(struct kunit *test)
{
	struct tb_property_dir *dir, *network_dir;
	struct tb_property *p;

	dir = tb_property_parse_dir(root_directory, ARRAY_SIZE(root_directory));
	KUNIT_ASSERT_NOT_NULL(test, dir);

	p = tb_property_find(dir, "foo", TB_PROPERTY_TYPE_TEXT);
	KUNIT_ASSERT_NULL(test, p);

	p = tb_property_find(dir, "vendorid", TB_PROPERTY_TYPE_TEXT);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_EXPECT_STREQ(test, p->value.text, "Apple Inc.");

	p = tb_property_find(dir, "vendorid", TB_PROPERTY_TYPE_VALUE);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_EXPECT_EQ(test, p->value.immediate, 0xa27);

	p = tb_property_find(dir, "deviceid", TB_PROPERTY_TYPE_TEXT);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_EXPECT_STREQ(test, p->value.text, "Macintosh");

	p = tb_property_find(dir, "deviceid", TB_PROPERTY_TYPE_VALUE);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_EXPECT_EQ(test, p->value.immediate, 0xa);

	p = tb_property_find(dir, "missing", TB_PROPERTY_TYPE_DIRECTORY);
	KUNIT_ASSERT_NULL(test, p);

	p = tb_property_find(dir, "network", TB_PROPERTY_TYPE_DIRECTORY);
	KUNIT_ASSERT_NOT_NULL(test, p);

	network_dir = p->value.dir;
	KUNIT_EXPECT_TRUE(test, uuid_equal(network_dir->uuid, &network_dir_uuid));

	p = tb_property_find(network_dir, "prtcid", TB_PROPERTY_TYPE_VALUE);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_EXPECT_EQ(test, p->value.immediate, 0x1);

	p = tb_property_find(network_dir, "prtcvers", TB_PROPERTY_TYPE_VALUE);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_EXPECT_EQ(test, p->value.immediate, 0x1);

	p = tb_property_find(network_dir, "prtcrevs", TB_PROPERTY_TYPE_VALUE);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_EXPECT_EQ(test, p->value.immediate, 0x1);

	p = tb_property_find(network_dir, "prtcstns", TB_PROPERTY_TYPE_VALUE);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_EXPECT_EQ(test, p->value.immediate, 0x0);

	p = tb_property_find(network_dir, "deviceid", TB_PROPERTY_TYPE_VALUE);
	KUNIT_EXPECT_TRUE(test, !p);
	p = tb_property_find(network_dir, "deviceid", TB_PROPERTY_TYPE_TEXT);
	KUNIT_EXPECT_TRUE(test, !p);

	tb_property_free_dir(dir);
}

static void tb_test_property_format(struct kunit *test)
{
	struct tb_property_dir *dir;
	ssize_t block_len;
	u32 *block;
	int ret, i;

	dir = tb_property_parse_dir(root_directory, ARRAY_SIZE(root_directory));
	KUNIT_ASSERT_NOT_NULL(test, dir);

	ret = tb_property_format_dir(dir, NULL, 0);
	KUNIT_ASSERT_EQ(test, ret, ARRAY_SIZE(root_directory));

	block_len = ret;

	block = kunit_kzalloc(test, block_len * sizeof(u32), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, block);

	ret = tb_property_format_dir(dir, block, block_len);
	KUNIT_EXPECT_EQ(test, ret, 0);

	for (i = 0; i < ARRAY_SIZE(root_directory); i++)
		KUNIT_EXPECT_EQ(test, root_directory[i], block[i]);

	tb_property_free_dir(dir);
}

static void compare_dirs(struct kunit *test, struct tb_property_dir *d1,
			 struct tb_property_dir *d2)
{
	struct tb_property *p1, *p2, *tmp;
	int n1, n2, i;

	if (d1->uuid) {
		KUNIT_ASSERT_NOT_NULL(test, d2->uuid);
		KUNIT_ASSERT_TRUE(test, uuid_equal(d1->uuid, d2->uuid));
	} else {
		KUNIT_ASSERT_NULL(test, d2->uuid);
	}

	n1 = 0;
	tb_property_for_each(d1, tmp)
		n1++;
	KUNIT_ASSERT_NE(test, n1, 0);

	n2 = 0;
	tb_property_for_each(d2, tmp)
		n2++;
	KUNIT_ASSERT_NE(test, n2, 0);

	KUNIT_ASSERT_EQ(test, n1, n2);

	p1 = NULL;
	p2 = NULL;
	for (i = 0; i < n1; i++) {
		p1 = tb_property_get_next(d1, p1);
		KUNIT_ASSERT_NOT_NULL(test, p1);
		p2 = tb_property_get_next(d2, p2);
		KUNIT_ASSERT_NOT_NULL(test, p2);

		KUNIT_ASSERT_STREQ(test, &p1->key[0], &p2->key[0]);
		KUNIT_ASSERT_EQ(test, p1->type, p2->type);
		KUNIT_ASSERT_EQ(test, p1->length, p2->length);

		switch (p1->type) {
		case TB_PROPERTY_TYPE_DIRECTORY:
			KUNIT_ASSERT_NOT_NULL(test, p1->value.dir);
			KUNIT_ASSERT_NOT_NULL(test, p2->value.dir);
			compare_dirs(test, p1->value.dir, p2->value.dir);
			break;

		case TB_PROPERTY_TYPE_DATA:
			KUNIT_ASSERT_NOT_NULL(test, p1->value.data);
			KUNIT_ASSERT_NOT_NULL(test, p2->value.data);
			KUNIT_ASSERT_TRUE(test,
				!memcmp(p1->value.data, p2->value.data,
					p1->length * 4)
			);
			break;

		case TB_PROPERTY_TYPE_TEXT:
			KUNIT_ASSERT_NOT_NULL(test, p1->value.text);
			KUNIT_ASSERT_NOT_NULL(test, p2->value.text);
			KUNIT_ASSERT_STREQ(test, p1->value.text, p2->value.text);
			break;

		case TB_PROPERTY_TYPE_VALUE:
			KUNIT_ASSERT_EQ(test, p1->value.immediate,
					p2->value.immediate);
			break;
		default:
			KUNIT_FAIL(test, "unexpected property type");
			break;
		}
	}
}

static void tb_test_property_copy(struct kunit *test)
{
	struct tb_property_dir *src, *dst;
	u32 *block;
	int ret, i;

	src = tb_property_parse_dir(root_directory, ARRAY_SIZE(root_directory));
	KUNIT_ASSERT_NOT_NULL(test, src);

	dst = tb_property_copy_dir(src);
	KUNIT_ASSERT_NOT_NULL(test, dst);

	/* Compare the structures */
	compare_dirs(test, src, dst);

	/* Compare the resulting property block */
	ret = tb_property_format_dir(dst, NULL, 0);
	KUNIT_ASSERT_EQ(test, ret, ARRAY_SIZE(root_directory));

	block = kunit_kzalloc(test, sizeof(root_directory), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, block);

	ret = tb_property_format_dir(dst, block, ARRAY_SIZE(root_directory));
	KUNIT_EXPECT_TRUE(test, !ret);

	for (i = 0; i < ARRAY_SIZE(root_directory); i++)
		KUNIT_EXPECT_EQ(test, root_directory[i], block[i]);

	tb_property_free_dir(dst);
	tb_property_free_dir(src);
}

/*
 * Reproducers for three memory-safety defects in
 * drivers/thunderbolt/property.c reached from a crafted XDomain
 * PROPERTIES_RESPONSE payload.  Without the fix these trip KASAN or
 * smash the kernel stack; with the fix each returns NULL cleanly.
 *
 * The on-wire entry layout matches struct tb_property_entry in
 * property.c (private to that translation unit): u32 key_hi, u32
 * key_lo, then a packed u32 = (type << 24) | (reserved << 16) |
 * length, then u32 value.  Each entry is 4 dwords.
 */

static void tb_test_property_parse_u32_wrap(struct kunit *test)
{
	/*
	 * 0x102 dwords: enough for the entry's length field (0x100) to
	 * pass the "entry->length > block_len" gate so the wrap check
	 * is actually exercised.  parse_dwdata's downstream OOB read
	 * lands ~16 GiB past the allocation regardless.
	 */
	u32 *block = kunit_kzalloc(test, 0x102 * sizeof(u32), GFP_KERNEL);
	struct tb_property_dir *dir;

	KUNIT_ASSERT_NOT_NULL(test, block);

	block[0] = 0x55584401;	/* "UXD" v1 magic */
	block[1] = 0x00000004;	/* Root directory length: one entry */

	/*
	 * DATA entry whose value 0xffffff00 + length 0x100 wrap to 0
	 * in u32, passing the sum <= block_len guard even though the
	 * real offset is far past the allocation.
	 */
	block[2] = 0x61616161;	/* key_hi */
	block[3] = 0x61616161;	/* key_lo */
	block[4] = 0x64000100;	/* type=DATA, reserved=0, length=0x100 */
	block[5] = 0xffffff00;	/* value */

	dir = tb_property_parse_dir(block, 0x102);
	KUNIT_EXPECT_NULL(test, dir);
	tb_property_free_dir(dir);
}

static void tb_test_property_parse_recursion(struct kunit *test)
{
	/*
	 * 10 dwords: rootdir header (2) + parent DIRECTORY entry (4) +
	 * the child entry that lives at dir_offset(2) + UUID(4) = 6,
	 * occupying block[6..9].  Each recursive level re-reads the
	 * same block[6..9] as its first child entry, which is itself
	 * a DIRECTORY pointing at offset 2.
	 */
	u32 *block = kunit_kzalloc(test, 10 * sizeof(u32), GFP_KERNEL);
	struct tb_property_dir *dir;

	KUNIT_ASSERT_NOT_NULL(test, block);

	block[0] = 0x55584401;	/* "UXD" v1 magic */
	block[1] = 0x00000004;	/* Root directory length: one entry */

	/*
	 * DIRECTORY entry pointing at dir_offset = 2 with length = 8.
	 * Non-root parse derives content_offset = 6, content_len = 4,
	 * nentries = 1.  block[6..9] is read both as the parent's UUID
	 * (kmemdup'd into dir->uuid) and as the single child entry --
	 * which is itself a DIRECTORY pointing at offset 2, so the
	 * recursion never terminates and the kernel stack is exhausted.
	 */
	block[2] = 0x61616161;	/* key_hi */
	block[3] = 0x61616161;	/* key_lo */
	block[4] = 0x44000008;	/* type=DIRECTORY, reserved=0, length=8 */
	block[5] = 0x00000002;	/* value = dir_offset */

	block[6] = 0x62626262;	/* doubles as UUID dword 0 / child key_hi */
	block[7] = 0x62626262;	/* doubles as UUID dword 1 / child key_lo */
	block[8] = 0x44000008;	/* type=DIRECTORY, reserved=0, length=8 */
	block[9] = 0x00000002;	/* value = dir_offset (back at parent) */

	dir = tb_property_parse_dir(block, 10);
	KUNIT_EXPECT_NULL(test, dir);
	tb_property_free_dir(dir);
}

static void tb_test_property_parse_dir_len_underflow(struct kunit *test)
{
	/*
	 * Allocate exactly 7 dwords (28 bytes) so the kmalloc-32 chunk
	 * leaves a 4-byte slab redzone tail that KASAN-Generic can flag.
	 * With block_len = 7, dir_offset = 4, dir_len = 3, the non-root
	 * UUID kmemdup reads 16 bytes from byte 16, so bytes 28..31 fall
	 * in the redzone and trip a KASAN slab-out-of-bounds report on
	 * the pre-fix kernel.  Sizing the buffer at a power of two (32,
	 * 64, ...) puts the over-read into the slab cache tail where
	 * KASAN's generic shadow does not flag it, and the test reduces
	 * to the downstream content_len = dir_len - 4 underflow path
	 * which also returns NULL.
	 */
	u32 *block = kunit_kzalloc(test, 7 * sizeof(u32), GFP_KERNEL);
	struct tb_property_dir *dir;

	KUNIT_ASSERT_NOT_NULL(test, block);

	block[0] = 0x55584401;	/* "UXD" v1 magic */
	block[1] = 0x00000004;	/* Root directory length: one entry */

	/*
	 * DIRECTORY entry with length = 3 pointing at dir_offset = 4.
	 * tb_property_entry_valid() permits value(4) + length(3) <=
	 * block_len(7).  Non-root parse begins with a kmemdup of 4
	 * dwords from dir_offset for the UUID; that read runs past the
	 * 28-byte allocation before the dir_len < 4 reject would fire.
	 */
	block[2] = 0x61616161;	/* key_hi */
	block[3] = 0x61616161;	/* key_lo */
	block[4] = 0x44000003;	/* type=DIRECTORY, reserved=0, length=3 */
	block[5] = 0x00000004;	/* value = dir_offset */
	/* block[6] is the start of the four UUID dwords; block[7..] is OOB. */

	dir = tb_property_parse_dir(block, 7);
	KUNIT_EXPECT_NULL(test, dir);
	tb_property_free_dir(dir);
}

static void tb_test_property_parse_zero_length(struct kunit *test)
{
	u32 *block = kunit_kzalloc(test, 6 * sizeof(u32), GFP_KERNEL);
	struct tb_property_dir *dir;

	KUNIT_ASSERT_NOT_NULL(test, block);

	block[0] = 0x55584401;	/* rootdir magic */
	block[1] = 0x00000004;	/* root length: one entry */

	block[2] = 0x61616161;	/* key_hi */
	block[3] = 0x61616161;	/* key_lo */
	block[4] = 0x74000000;	/* type=TEXT, reserved=0, length=0 */
	block[5] = 0x00000000;	/* value */

	dir = tb_property_parse_dir(block, 6);
	KUNIT_EXPECT_NULL(test, dir);
	tb_property_free_dir(dir);
}

static void tb_test_property_parse_rootdir_overflow(struct kunit *test)
{
	u32 *block = kunit_kzalloc(test, 4 * sizeof(u32), GFP_KERNEL);
	struct tb_property_dir *dir;

	KUNIT_ASSERT_NOT_NULL(test, block);

	block[0] = 0x55584401;	/* rootdir magic */
	block[1] = 0x00000004;	/* root length claims 4 dwords of content */
	block[2] = 0x61616161;
	block[3] = 0x61616161;

	/* content_offset(2) + content_len(4) = 6 > block_len(4) */
	dir = tb_property_parse_dir(block, 4);
	KUNIT_EXPECT_NULL(test, dir);
	tb_property_free_dir(dir);
}

static void tb_test_property_merge(struct kunit *test)
{
	struct tb_property_dir *dir1, *dir2, *dir3;
	struct tb_property *p;
	uuid_t uuid;
	int ret;

	dir1 = tb_property_create_dir(&network_dir_uuid);
	KUNIT_ASSERT_NOT_NULL(test, dir1);
	ret = tb_property_add_immediate(dir1, "prtcid", 1);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = tb_property_add_immediate(dir1, "prtcvers", 1);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = tb_property_add_immediate(dir1, "prtcrevs", 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = tb_property_add_immediate(dir1, "prtcstns", 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	dir2 = tb_property_create_dir(&network_dir_uuid);
	KUNIT_ASSERT_NOT_NULL(test, dir2);
	ret = tb_property_add_text(dir2, "descr", "This is text");
	KUNIT_EXPECT_EQ(test, ret, 0);
	/* This replaces the value in dir1 */
	ret = tb_property_add_immediate(dir2, "prtcvers", 0x1234);
	KUNIT_EXPECT_EQ(test, ret, 0);

	uuid_gen(&uuid);
	dir3 = tb_property_create_dir(&uuid);
	KUNIT_ASSERT_NOT_NULL(test, dir3);
	ret = tb_property_add_immediate(dir3, "value0", 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = tb_property_add_text(dir3, "value1", "Text value");
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = tb_property_add_dir(dir2, "my", dir3);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = tb_property_merge_dir(dir1, dir2, true);
	KUNIT_EXPECT_EQ(test, ret, 0);

	p = tb_property_get_next(dir1, NULL);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_ASSERT_STREQ(test, &p->key[0], "prtcid");
	KUNIT_ASSERT_EQ(test, p->type, TB_PROPERTY_TYPE_VALUE);
	KUNIT_ASSERT_EQ(test, p->length, 1);
	KUNIT_ASSERT_EQ(test, p->value.immediate, 1);
	p = tb_property_get_next(dir1, p);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_ASSERT_STREQ(test, &p->key[0], "prtcvers");
	KUNIT_ASSERT_EQ(test, p->type, TB_PROPERTY_TYPE_VALUE);
	KUNIT_ASSERT_EQ(test, p->length, 1);
	KUNIT_ASSERT_EQ(test, p->value.immediate, 0x1234);
	p = tb_property_get_next(dir1, p);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_ASSERT_STREQ(test, &p->key[0], "prtcrevs");
	KUNIT_ASSERT_EQ(test, p->type, TB_PROPERTY_TYPE_VALUE);
	KUNIT_ASSERT_EQ(test, p->length, 1);
	KUNIT_ASSERT_EQ(test, p->value.immediate, 0);
	p = tb_property_get_next(dir1, p);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_ASSERT_STREQ(test, &p->key[0], "prtcstns");
	KUNIT_ASSERT_EQ(test, p->type, TB_PROPERTY_TYPE_VALUE);
	KUNIT_ASSERT_EQ(test, p->length, 1);
	KUNIT_ASSERT_EQ(test, p->value.immediate, 0);
	p = tb_property_get_next(dir1, p);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_ASSERT_STREQ(test, &p->key[0], "descr");
	KUNIT_ASSERT_EQ(test, p->type, TB_PROPERTY_TYPE_TEXT);
	KUNIT_ASSERT_EQ(test, p->length, 4);
	KUNIT_ASSERT_STREQ(test, p->value.text, "This is text");
	p = tb_property_get_next(dir1, p);
	KUNIT_ASSERT_NOT_NULL(test, p);
	KUNIT_ASSERT_STREQ(test, &p->key[0], "my");
	KUNIT_ASSERT_EQ(test, p->type, TB_PROPERTY_TYPE_DIRECTORY);
	compare_dirs(test, p->value.dir, dir3);
	p = tb_property_get_next(dir1, p);
	KUNIT_ASSERT_NULL(test, p);

	tb_property_free_dir(dir2);
	tb_property_free_dir(dir1);
}

static struct kunit_case tb_test_cases[] = {
	KUNIT_CASE(tb_test_property_parse_u32_wrap),
	KUNIT_CASE(tb_test_property_parse_recursion),
	KUNIT_CASE(tb_test_property_parse_dir_len_underflow),
	KUNIT_CASE(tb_test_path_basic),
	KUNIT_CASE(tb_test_path_not_connected_walk),
	KUNIT_CASE(tb_test_path_single_hop_walk),
	KUNIT_CASE(tb_test_path_daisy_chain_walk),
	KUNIT_CASE(tb_test_path_simple_tree_walk),
	KUNIT_CASE(tb_test_path_complex_tree_walk),
	KUNIT_CASE(tb_test_path_max_length_walk),
	KUNIT_CASE(tb_test_path_not_connected),
	KUNIT_CASE(tb_test_path_not_bonded_lane0),
	KUNIT_CASE(tb_test_path_not_bonded_lane1),
	KUNIT_CASE(tb_test_path_not_bonded_lane1_chain),
	KUNIT_CASE(tb_test_path_not_bonded_lane1_chain_reverse),
	KUNIT_CASE(tb_test_path_mixed_chain),
	KUNIT_CASE(tb_test_path_mixed_chain_reverse),
	KUNIT_CASE(tb_test_tunnel_pcie),
	KUNIT_CASE(tb_test_dp_bandwidth_available),
	KUNIT_CASE(tb_test_tmu_disable_root_success),
	KUNIT_CASE(tb_test_tmu_disable_root_read_error),
	KUNIT_CASE(tb_test_tmu_disable_root_write_error),
	KUNIT_CASE(tb_test_tmu_disable_root_already_off),
	KUNIT_CASE(tb_test_dp_tmu_prepare),
	KUNIT_CASE(tb_test_dp_tmu_prepare_bidir),
	KUNIT_CASE(tb_test_dp_tmu_prepare_existing),
	KUNIT_CASE(tb_test_dp_tmu_prepare_failed),
	KUNIT_CASE(tb_test_dp_tmu_prepare_incomplete),
	KUNIT_CASE(tb_test_dp_tmu_prepare_suspended),
	KUNIT_CASE(tb_test_dp_tmu_prepare_always_on),
	KUNIT_CASE(tb_test_dp_tmu_prepare_unplugged),
	KUNIT_CASE(tb_test_dp_tmu_prepare_tree),
	KUNIT_CASE(tb_test_dp_tmu_prepare_noop),
	KUNIT_CASE_PARAM(tb_test_dp_tmu_prepare_fault, tb_test_tmu_fault_gen_params),
	KUNIT_CASE(tb_test_dp_tmu_nested_hold),
	KUNIT_CASE(tb_test_dp_tmu_post_timeout_held),
	KUNIT_CASE(tb_test_dp_tmu_unowned_disruption),
	KUNIT_CASE(tb_test_dp_tmu_prepare_enhanced),
	KUNIT_CASE(tb_test_dp_tmu_prepare_pm_error),
	KUNIT_CASE(tb_test_dp_tmu_prepare_missing_host),
	KUNIT_CASE(tb_test_dp_tmu_legacy_sibling),
	KUNIT_CASE(tb_test_dp_tmu_legacy_no_cap_sibling),
	KUNIT_CASE(tb_test_dp_tmu_legacy_held_sibling),
	KUNIT_CASE(tb_test_dp_tmu_legacy_held_noop),
	KUNIT_CASE(tb_test_dp_tmu_legacy_deep_cache),
	KUNIT_CASE(tb_test_dp_tmu_legacy_noop),
	KUNIT_CASE(tb_test_dp_tmu_read_retry),
	KUNIT_CASE(tb_test_dp_tmu_begin_read_retry),
	KUNIT_CASE(tb_test_dp_tmu_plan_retry),
	KUNIT_CASE(tb_test_dp_tmu_legacy_read_retry),
	KUNIT_CASE(tb_test_dp_tmu_first_write_latched),
	KUNIT_CASE(tb_test_dp_tmu_legacy_partial_write),
	KUNIT_CASE(tb_test_dp_tmu_nonparticipant),
	KUNIT_CASE(tb_test_dp_tmu_nonparticipant_usb3_up),
	KUNIT_CASE_PARAM(tb_test_tmu_non_tsp_startup, tb_test_tmu_startup_gen_params),
	KUNIT_CASE(tb_test_tmu_non_tsp_startup_error),
	KUNIT_CASE(tb_test_tmu_non_tsp_init_error),
	KUNIT_CASE(tb_test_tmu_non_tsp_legacy_parent),
	KUNIT_CASE(tb_test_tmu_non_tsp_enumeration_admission),
	KUNIT_CASE_PARAM(tb_test_tmu_supported_startup, tb_test_tmu_startup_gen_params),
	KUNIT_CASE(tb_test_tmu_legacy_startup),
	KUNIT_CASE_PARAM(tb_test_dp_tmu_nonparticipant_scope,
			 tb_test_tmu_nonparticipant_gen_params),
	KUNIT_CASE(tb_test_dp_tmu_nonparticipant_read_retry),
	KUNIT_CASE(tb_test_dp_tmu_xdomain_inactive),
	KUNIT_CASE_PARAM(tb_test_dp_tmu_xdomain_scope, tb_test_tmu_xdomain_gen_params),
	KUNIT_CASE(tb_test_dp_tmu_xdomain_partial_write),
	KUNIT_CASE(tb_test_dp_tmu_required_failed_compat),
	KUNIT_CASE(tb_test_dp_tmu_required_read_compat),
	KUNIT_CASE(tb_test_dp_tmu_deep_lowres_compat),
	KUNIT_CASE(tb_test_dp_tmu_path_incomplete),
	KUNIT_CASE(tb_test_dp_tmu_affected_hifi_sibling),
	KUNIT_CASE_PARAM(tb_test_dp_tmu_required_cap_noop,
			 tb_test_tmu_required_cap_gen_params),
	KUNIT_CASE_PARAM(tb_test_dp_tmu_prepare_scope,
			 tb_test_tmu_scope_gen_params),
	KUNIT_CASE(tb_test_dp_granularity),
	KUNIT_CASE(tb_test_tunnel_dp),
	KUNIT_CASE(tb_test_tunnel_dp_chain),
	KUNIT_CASE(tb_test_tunnel_dp_tree),
	KUNIT_CASE(tb_test_tunnel_dp_max_length),
	KUNIT_CASE(tb_test_tunnel_3dp),
	KUNIT_CASE(tb_test_tunnel_port_on_path),
	KUNIT_CASE(tb_test_dp_tunnel_output),
	KUNIT_CASE(tb_test_dp_source_lifetime),
	KUNIT_CASE(tb_test_dp_source_listener),
	KUNIT_CASE(tb_test_dp_inputs),
	KUNIT_CASE(tb_test_dp_output_order),
	KUNIT_CASE(tb_test_dp_adapter_limits),
	KUNIT_CASE(tb_test_dp_source_limits),
	KUNIT_CASE(tb_test_dp_irq_events),
	KUNIT_CASE(tb_test_dp_initial_hpd),
	KUNIT_CASE(tb_test_dp_callback_clock),
	KUNIT_CASE(tb_test_dp_clock_failure),
	KUNIT_CASE(tb_test_dp_clock_unwatch),
	KUNIT_CASE(tb_test_dp_clock_unwatch_before_domain),
	KUNIT_CASE(tb_test_dp_clock_replaced_before_domain),
	KUNIT_CASE(tb_test_dp_source_irq),
	KUNIT_CASE(tb_test_dp_irq_after_detach),
	KUNIT_CASE(tb_test_dp_source_caps),
	KUNIT_CASE(tb_test_dp_tunnel_isolation),
	KUNIT_CASE(tb_test_dp_source_budget),
	KUNIT_CASE(tb_test_dp_usb3_budget),
	KUNIT_CASE(tb_test_tunnel_usb3),
	KUNIT_CASE(tb_test_tunnel_dma),
	KUNIT_CASE(tb_test_tunnel_dma_rx),
	KUNIT_CASE(tb_test_tunnel_dma_tx),
	KUNIT_CASE(tb_test_tunnel_dma_chain),
	KUNIT_CASE(tb_test_tunnel_dma_match),
	KUNIT_CASE(tb_test_credit_alloc_legacy_not_bonded),
	KUNIT_CASE(tb_test_credit_alloc_legacy_bonded),
	KUNIT_CASE(tb_test_credit_alloc_pcie),
	KUNIT_CASE(tb_test_credit_alloc_without_dp),
	KUNIT_CASE(tb_test_credit_alloc_dp),
	KUNIT_CASE(tb_test_credit_alloc_dp_full),
	KUNIT_CASE(tb_test_credit_alloc_dp_single_lane),
	KUNIT_CASE(tb_test_credit_alloc_usb3),
	KUNIT_CASE(tb_test_credit_alloc_dma),
	KUNIT_CASE(tb_test_credit_alloc_dma_multiple),
	KUNIT_CASE(tb_test_credit_alloc_all),
	KUNIT_CASE(tb_test_property_parse),
	KUNIT_CASE(tb_test_property_format),
	KUNIT_CASE(tb_test_property_copy),
	KUNIT_CASE(tb_test_property_parse_zero_length),
	KUNIT_CASE(tb_test_property_parse_rootdir_overflow),
	KUNIT_CASE(tb_test_property_merge),
	{ }
};

static struct kunit_suite tb_test_suite = {
	.name = "thunderbolt",
	.test_cases = tb_test_cases,
};

kunit_test_suite(tb_test_suite);
