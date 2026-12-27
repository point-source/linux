// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* The controller layout is selected before any service is contacted. */
#include <kunit/test.h>

static void dcp_aux_layout(struct kunit *test)
{
	struct apple_dcp *dcp = kunit_kzalloc(test, sizeof(*dcp), GFP_KERNEL);
	const struct of_device_id *id;

	KUNIT_ASSERT_NOT_NULL(test, dcp);
	dcp->phy = kunit_kzalloc(test, sizeof(*dcp->phy), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, dcp->phy);
	dcp->fw_compat = DCP_FIRMWARE_V_26_6;
	for (id = of_match; id->compatible[0]; id++) {
		bool external = !strcmp(id->compatible, "apple,t6041-dcpext");

		dcp->hw = *(const struct apple_dcp_hw_data *)id->data;
		KUNIT_EXPECT_EQ_MSG(test, dcp_t6041_ep_layout(dcp), external,
				    "%s", id->compatible);
		KUNIT_EXPECT_EQ_MSG(test, dcp->hw.dpavserv_endpoint,
				    external ? DPTX_ENDPOINT : 0, "%s", id->compatible);
		if (!strcmp(id->compatible, "apple,t6050-dcpext")) {
			KUNIT_EXPECT_EQ(test, dcp->hw.num_dptx_ports, 2);
			KUNIT_EXPECT_EQ(test, dcp->hw.dptx_endpoint, EPIC2C_ENDPOINT);
		}
	}
}

static void dcp_aux_firmware(struct kunit *test)
{
	struct apple_dcp *dcp = kunit_kzalloc(test, sizeof(*dcp), GFP_KERNEL);

	KUNIT_ASSERT_NOT_NULL(test, dcp);
	dcp->hw = apple_dcp_hw_t6041_dcpext;
	dcp->fw_compat = DCP_FIRMWARE_V_26_6;
	KUNIT_EXPECT_FALSE(test, dcp_t6041_ep_layout(dcp));
	dcp->phy = kunit_kzalloc(test, sizeof(*dcp->phy), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, dcp->phy);
	for (int fw = DCP_FIRMWARE_UNKNOWN; fw <= DCP_FIRMWARE_V_27_3_T8142; fw++) {
		dcp->fw_compat = fw;
		KUNIT_EXPECT_EQ_MSG(test, dcp_t6041_ep_layout(dcp),
				    fw == DCP_FIRMWARE_V_26_6, "firmware %d", fw);
	}
}

static void dcp_aux_channel_reuse(struct kunit *test)
{
	struct apple_dcp *dcp = kunit_kzalloc(test, sizeof(*dcp), GFP_KERNEL);
	struct apple_dcp_afkep *ep = kunit_kzalloc(test, sizeof(*ep), GFP_KERNEL);
	struct apple_epic_service *cmd = kunit_kzalloc(test, sizeof(*cmd), GFP_KERNEL);
	struct apple_epic_service *slot;

	KUNIT_ASSERT_NOT_NULL(test, dcp);
	KUNIT_ASSERT_NOT_NULL(test, ep);
	KUNIT_ASSERT_NOT_NULL(test, cmd);
	ep->dcp = dcp;
	ep->compact = true;
	slot = &ep->services[0];
	slot->ep = ep;
	slot->channel = 17;
	slot->cmd_tag = 4;
	spin_lock_init(&slot->lock);
	spin_lock_init(&dcp->av_video_lock);

	dcp->av_video_service = slot;
	KUNIT_ASSERT_TRUE(test, dcp_take_video_open(dcp, cmd));
	KUNIT_EXPECT_FALSE(test, dcp_take_video_open(dcp, cmd));
	KUNIT_EXPECT_EQ(test, slot->cmd_tag, 5);
	dcp_compact_aux_teardown(slot);
	slot->channel = 18;
	slot->cmd_tag = 0;

	KUNIT_EXPECT_PTR_EQ(test, cmd->ep, ep);
	KUNIT_EXPECT_EQ(test, cmd->channel, 17);
	KUNIT_EXPECT_EQ(test, cmd->cmd_tag, 4);

	/* Retirement before the worker runs cancels the pending open. */
	dcp->av_video_service = slot;
	dcp_compact_aux_teardown(slot);
	KUNIT_EXPECT_FALSE(test, dcp_take_video_open(dcp, cmd));
	KUNIT_EXPECT_EQ(test, slot->cmd_tag, 0);
}

static struct kunit_case dcp_aux_cases[] = {
	KUNIT_CASE(dcp_aux_channel_reuse),
	KUNIT_CASE(dcp_aux_layout),
	KUNIT_CASE(dcp_aux_firmware),
	{}
};

static struct kunit_suite dcp_aux_suite = {
	.name = "apple-dcp-aux",
	.test_cases = dcp_aux_cases,
};

kunit_test_suite(dcp_aux_suite);
