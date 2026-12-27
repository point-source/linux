// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Copyright 2022 Sven Peter <sven@svenpeter.dev> */

#include <kunit/visibility.h>
#include <linux/bitfield.h>
#include <linux/completion.h>
#include <linux/phy/phy.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/ktime.h>
#include <linux/moduleparam.h>
#include <linux/mux/apple-display-crossbar.h>
#include <linux/mux/consumer.h>
#include <linux/of.h>
#include <linux/of_graph.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/thunderbolt.h>

#include "afk.h"
#include "dcp.h"
#include "dptxep.h"
#include "parser.h"
#include "retirement.h"
#include "trace.h"

/*
 * Diagnostic switch for separating the DCP-side DPTX lifecycle from AP PHY
 * MMIO.  The T8132 DPTX windows are inaccessible until DCP has raised its
 * internal PHY gate, so first establish that the callback transaction itself
 * completes before allowing the callbacks to touch the PHY.
 */
static bool dptx_bypass_phy;
module_param_named(dptx_bypass_phy, dptx_bypass_phy, bool, 0644);
MODULE_PARM_DESC(dptx_bypass_phy, "Acknowledge DPTX PHY callbacks without MMIO");

/* The global diagnostic remains available independently of the tunnel. */
static bool dptx_skip_phy(struct apple_epic_service *service)
{
	return READ_ONCE(dptx_bypass_phy) ||
	       READ_ONCE(service->ep->dcp->tunnel_service) == service;
}

/* Diagnostic: <0 = derive from the connector (default), 0/1 = forced answer */
static int dptx_hpd_support = -1;
module_param(dptx_hpd_support, int, 0644);
MODULE_PARM_DESC(dptx_hpd_support,
		 "GET_SUPPORTS_HPD answer: -1 auto (typec-managed DCPs), 0 or 1 forced");

static unsigned int neo_max_link_rate = LINK_RATE_HBR2;
module_param(neo_max_link_rate, uint, 0644);
MODULE_PARM_DESC(neo_max_link_rate, "Neo rate-qualification limit (0x0a or 0x14)");

/* Diagnostic: nonzero = raw GET_MAX_LINK_RATE answer (macOS USB4 tunnel: 0x82) */
static unsigned int dptx_max_link_rate_raw;
module_param(dptx_max_link_rate_raw, uint, 0644);
MODULE_PARM_DESC(dptx_max_link_rate_raw,
		 "Raw GET_MAX_LINK_RATE (cmd 7) answer, 0 = derive (default)");

struct dcpdptx_connection_cmd {
	__le32 unk;
	__le32 target;
} __attribute__((packed));

struct dcpdptx_hotplug_cmd {
	u8 _pad0[16];
	__le32 unk;
} __attribute__((packed));

struct dptxport_apcall_link_rate {
	__le32 retcode;
	u8 _unk0[12];
	__le32 link_rate;
	u8 _unk1[12];
} __attribute__((packed));

struct dptxport_apcall_lane_count {
	__le32 retcode;
	u8 _unk0[12];
	__le64 lane_count;
	u8 _unk1[8];
} __attribute__((packed));

struct dptxport_apcall_set_active_lane_count {
	__le32 retcode;
	u8 _unk0[12];
	__le64 lane_count;
	u8 _unk1[8];
} __packed;

struct dptxport_apcall_get_support {
	__le32 retcode;
	u8 _unk0[12];
	__le32 supported;
	u8 _unk1[12];
} __attribute__((packed));

struct dptxport_apcall_max_drive_settings {
	__le32 retcode;
	u8 _unk0[12];
	__le32 max_drive_settings[2];
	u8 _unk1[8];
};

struct dptxport_apcall_drive_settings {
	__le32 retcode;
	u8 _unk0[12];
	__le32 unk1;
	__le32 unk2;
	__le32 unk3;
	__le32 unk4;
	__le32 unk5;
	__le32 unk6;
	__le32 unk7;
};

static u32 dptxport_target(u8 core, u8 atc, u8 die)
{
	return FIELD_PREP(DCPDPTX_REMOTE_PORT_CORE, core) |
	       FIELD_PREP(DCPDPTX_REMOTE_PORT_ATC, atc) |
	       FIELD_PREP(DCPDPTX_REMOTE_PORT_DIE, die) |
	       DCPDPTX_REMOTE_PORT_CONNECTED;
}

static int dptxport_validate_target(struct apple_epic_service *service, u32 word, u32 target)
{
	struct dcpdptx_connection_cmd cmd, resp;
	int ret;

	cmd.target = cpu_to_le32(target);
	cmd.unk = cpu_to_le32(word);
	ret = afk_service_call(service, 0, 12, &cmd, sizeof(cmd), 40, &resp,
			       sizeof(resp), 40);
	if (ret)
		return ret;
	if (resp.target != cmd.target || resp.unk != cmd.unk)
		return -EINVAL;

	return 0;
}

int dptxport_validate_connection(struct apple_epic_service *service, u8 core,
				 u8 atc, u8 die)
{
	struct dptx_port *dptx = service->cookie;

	trace_dptxport_validate_connection(dptx, core, atc, die);

	return dptxport_validate_target(service, 0x100, dptxport_target(core, atc, die));
}

static int dptxport_connect_target(struct apple_epic_service *service, u32 word, u32 target)
{
	struct dcpdptx_connection_cmd cmd, resp;
	int ret;

	cmd.target = cpu_to_le32(target);
	cmd.unk = cpu_to_le32(word);
	ret = afk_service_call(service, 0, 11, &cmd, sizeof(cmd), 24, &resp,
			       sizeof(resp), 24);
	if (ret)
		return ret;
	if (resp.target != cmd.target)
		return -EINVAL;

	/* Unlike validation, connect can return 0x100 for a zero word. */
	if (resp.unk != cmd.unk)
		dev_notice(service->ep->dcp->dev, "unexpected unk field in reply: 0x%x (0x%x)\n",
			   le32_to_cpu(resp.unk), word);

	return 0;
}

int dptxport_connect(struct apple_epic_service *service, u8 core, u8 atc,
		     u8 die)
{
	struct dptx_port *dptx = service->cookie;

	trace_dptxport_connect(dptx, core, atc, die);

	return dptxport_connect_target(service, 0, dptxport_target(core, atc, die));
}

static void dptxport_reset_link(struct apple_epic_service *service)
{
	struct dptx_port *dptx = service->cookie;

	guard(spinlock_irqsave)(&service->ep->dcp->link_lock);
	dptx->active_link = (struct dptx_link){};
	dptx_forget_idle_link(dptx);
}

int dptxport_request_display(struct apple_epic_service *service)
{
	dptxport_reset_link(service);
	return afk_service_call(service, 0, 6, NULL, 0, 16, NULL, 0, 16);
}

int dptxport_release_display(struct apple_epic_service *service)
{
	u16 group = dcp_rs_dptx_release_group(service->ep->dcp->chip_profile);

	dptxport_reset_link(service);
	return afk_service_call(service, group, 7, NULL, 0, 16, NULL, 0, 16);
}

int dptxport_set_hpd(struct apple_epic_service *service, bool hpd)
{
	struct dcpdptx_hotplug_cmd cmd, resp;
	int ret;

	memset(&cmd, 0, sizeof(cmd));

	if (hpd)
		cmd.unk = cpu_to_le32(1);

	ret = afk_service_call(service, 8, 8, &cmd, sizeof(cmd), 12, &resp,
			       sizeof(resp), 12);
	if (ret)
		return ret;
	/* T8132 firmware answers 1 for both HPD states. */
	if (le32_to_cpu(resp.unk) != (dcp_is_t8132(service->ep->dcp) ? 1 : hpd))
		return -EINVAL;
	return 0;
}

/* Native command 8:9 follows the controller's HPD IRQ indication. */
int dptxport_hpd_irq(struct apple_epic_service *service)
{
	u8 cmd[16] = {}, reply[16];

	return afk_service_call(service, 8, 9, cmd, sizeof(cmd), 16,
				reply, sizeof(reply), 16);
}

static int
dptxport_call_get_max_drive_settings(struct apple_epic_service *service,
				     void *reply_, size_t reply_size)
{
	struct dptxport_apcall_max_drive_settings *reply = reply_;

	if (reply_size < sizeof(*reply))
		return -EINVAL;

	reply->retcode = cpu_to_le32(0);
	reply->max_drive_settings[0] = cpu_to_le32(0x3);
	reply->max_drive_settings[1] = cpu_to_le32(0x3);

	return 0;
}

static int
dptxport_call_get_drive_settings(struct apple_epic_service *service,
				     const void *request_, size_t request_size,
				     void *reply_, size_t reply_size)
{
	struct dptx_port *dptx = service->cookie;
	const struct dptxport_apcall_drive_settings *request = request_;
	struct dptxport_apcall_drive_settings *reply = reply_;

	if (reply_size < sizeof(*reply) || request_size < sizeof(*request))
		return -EINVAL;

	*reply = *request;

	/* Clear the rest of the buffer */
	memset(reply_ + sizeof(*reply), 0, reply_size - sizeof(*reply));

	/*
	 * retcode appears to be lane count, seeing 2 for USB-C dp alt mode
	 * with lanes splitted for DP/USB3.
	 */
	if (le32_to_cpu(reply->retcode) != dptx->lane_count)
		dev_err(service->ep->dcp->dev,
			"get_drive_settings: unexpected retcode %d\n",
			reply->retcode);

	reply->retcode = cpu_to_le32(dptx->lane_count);
	reply->unk5 = cpu_to_le32(dptx->drive_settings[0]);
	reply->unk6 = cpu_to_le32(0);
	reply->unk7 = cpu_to_le32(dptx->drive_settings[1]);

	return 0;
}

static int
dptxport_call_set_drive_settings(struct apple_epic_service *service,
				     const void *request_, size_t request_size,
				     void *reply_, size_t reply_size)
{
	struct dptx_port *dptx = service->cookie;
	const struct dptxport_apcall_drive_settings *request = request_;
	struct dptxport_apcall_drive_settings *reply = reply_;

	if (reply_size < sizeof(*reply) || request_size < sizeof(*request))
		return -EINVAL;

	*reply = *request;
	reply->retcode = cpu_to_le32(0);

	dev_info(service->ep->dcp->dev, "set_drive_settings: %d:%d:%d:%d:%d:%d:%d\n",
		 request->unk1, request->unk2, request->unk3, request->unk4,
		 request->unk5, request->unk6, request->unk7);

	dptx->drive_settings[0] = le32_to_cpu(reply->unk5);
	dptx->drive_settings[1] = le32_to_cpu(reply->unk7);

	return 0;
}

/* A claimed transmitter has no bandwidth until its input is ready. */
static bool dptx_tunnel_limit(struct apple_epic_service *service, struct dptx_link *limit)
{
	struct apple_dcp *dcp = service->ep->dcp;

	guard(spinlock_irqsave)(&dcp->link_lock);
	if (READ_ONCE(dcp->tunnel_service) != service)
		return false;

	*limit = dcp->tunnel_limit;
	return true;
}

static bool dptx_8b10b_rate(u32 code)
{
	return code == LINK_RATE_RBR || code == LINK_RATE_HBR ||
	       code == LINK_RATE_HBR2 || code == LINK_RATE_HBR3;
}

static int dptxport_call_get_max_link_rate(struct apple_epic_service *service,
					   void *reply_, size_t reply_size)
{
	struct dptxport_apcall_link_rate *reply = reply_;
	struct apple_dcp *dcp = service->ep->dcp;
	union phy_configure_opts limits = { .dp = { .set_rate = 1 } };
	struct dptx_link limit;
	int ret;

	if (reply_size < sizeof(*reply))
		return -EINVAL;

	if (dptx_tunnel_limit(service, &limit)) {
		reply->retcode = cpu_to_le32(!limit.rate);
		reply->link_rate = cpu_to_le32(limit.rate);
		return 0;
	}

	reply->retcode = cpu_to_le32(0);
	if (dptx_max_link_rate_raw) {
		reply->link_rate = cpu_to_le32(dptx_max_link_rate_raw);
		return 0;
	}
	if (service->ep->dcp->fw_compat == DCP_FIRMWARE_V_26_6_T8140) {
		if (neo_max_link_rate != LINK_RATE_HBR && neo_max_link_rate != LINK_RATE_HBR2)
			return -EINVAL;
		reply->link_rate = cpu_to_le32(neo_max_link_rate);
	} else {
		reply->link_rate = cpu_to_le32(LINK_RATE_HBR3);
	}

	/* A PHY may support less than DCP itself (e.g. CIO4 Type-C bring-up). */
	if (dcp->phy) {
		limits.dp.link_rate = le32_to_cpu(reply->link_rate) * 270;
		ret = phy_validate(dcp->phy, PHY_MODE_DP, 0, &limits);
		if (ret)
			return ret;
		reply->link_rate = cpu_to_le32(limits.dp.link_rate / 270);
	}

	return 0;
}

static int dptxport_call_get_max_lane_count(struct apple_epic_service *service,
					   void *reply_, size_t reply_size)
{
	struct dptxport_apcall_lane_count *reply = reply_;
	struct dptx_port *dptx = service->cookie;
	struct apple_dcp *dcp = service->ep->dcp;
	union phy_configure_opts phy_ops = {};
	struct dptx_link limit;
	int ret;

	if (reply_size < sizeof(*reply))
		return -EINVAL;

	if (dptx_tunnel_limit(service, &limit)) {
		dptx->lane_count = limit.lanes;
		reply->retcode = cpu_to_le32(!limit.lanes);
		reply->lane_count = cpu_to_le64(limit.lanes);
		return 0;
	}

	/* A Type-C engine's DPTX port has no PHY until its first HPD. */
	if (dptx_skip_phy(service) || (!dptx->atcphy && dcp_typec_managed(dcp))) {
		dptx->lane_count = 4;
		reply->retcode = cpu_to_le32(0);
		reply->lane_count = cpu_to_le64(dptx->lane_count);
		return 0;
	}

	ret = phy_validate(dptx->atcphy, PHY_MODE_DP, 0, &phy_ops);
	if (ret < 0) {
		dev_err(dcp->dev, "phy_validate failed: %d\n", ret);
		reply->retcode = cpu_to_le32(1);
		reply->lane_count = cpu_to_le64(0);
	} else {
		/* M4 firmware queries before Type-C selects a DP assignment. */
		if (dcp->fw_compat != DCP_FIRMWARE_V_26_6_T8140 && phy_ops.dp.lanes < 2)
			dptx->lane_count = 4;
		else
			dptx->lane_count = phy_ops.dp.lanes;
		reply->retcode = cpu_to_le32(!dptx->lane_count);
		reply->lane_count = cpu_to_le64(dptx->lane_count);
	}

	return 0;
}

static int dptxport_call_set_active_lane_count(struct apple_epic_service *service,
					       const void *data, size_t data_size,
					       void *reply_, size_t reply_size)
{
	struct dptx_port *dptx = service->cookie;
	struct apple_dcp *dcp = service->ep->dcp;
	const struct dptxport_apcall_set_active_lane_count *request = data;
	struct dptxport_apcall_set_active_lane_count *reply = reply_;
	struct dptx_link limit;
	int ret = 0;
	int retcode = 0;

	if (reply_size < sizeof(*reply) || data_size < sizeof(*request)) {
		dptxport_reset_link(service);
		return -1;
	}

	u64 lane_count = le64_to_cpu(request->lane_count);

	if (dptx->lane_count < lane_count)
		dev_err(dcp->dev, "set_active_lane_count: unexpected lane "
			"count:%llu phy: %d\n", lane_count, dptx->lane_count);

	/* Check the current path even if the cached lane count is higher. */
	if ((dcp_typec_assigned(dcp) && lane_count > dptx->lane_count) ||
	    (dptx_tunnel_limit(service, &limit) && lane_count > limit.lanes)) {
		retcode = 1;
		lane_count = 0;
		goto reply;
	}

	switch (lane_count) {
	case 0 ... 2:
	case 4:
		dptx->phy_ops.dp.lanes = lane_count;
		// Use dptx phy index > 3 as indication for dptx-phy or
		// lpdptx-phy and configure the number of lanes for those
		dptx->phy_ops.dp.set_lanes = (dcp->dptx_phy > 3);
		break;
	default:
		dev_err(dcp->dev, "set_active_lane_count: invalid lane count:%llu\n", lane_count);
		retcode = 1;
		lane_count = 0;
		break;
	}

	if (dptx->phy_ops.dp.set_lanes) {
		if (dptx->atcphy && !dptx_skip_phy(service)) {
			ret = phy_configure(dptx->atcphy, &dptx->phy_ops);
			if (ret) {
				dev_warn(service->ep->dcp->dev,
					 "DPTXPort: PHY lane count %llu failed: %d\n",
					 lane_count, ret);
				dptx->phy_ops.dp.set_lanes = 0;
				retcode = 1;
				lane_count = 0;
				ret = 0;
				goto reply;
			}
		}
		dptx->phy_ops.dp.set_lanes = 0;
		dptx->lane_count = lane_count;
	}

reply:
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (retcode || lane_count || !dptx->idle_pending)
			dptx_forget_idle_link(dptx);
		dptx->active_link.lanes = lane_count;
	}

	reply->retcode = cpu_to_le32(retcode);
	reply->lane_count = cpu_to_le64(lane_count);

	if (lane_count > 0)
		complete(&dptx->linkcfg_completion);

	return ret;
}

static int dptxport_call_get_link_rate(struct apple_epic_service *service,
				       void *reply_, size_t reply_size)
{
	struct dptx_port *dptx = service->cookie;
	struct dptxport_apcall_link_rate *reply = reply_;

	if (reply_size < sizeof(*reply))
		return -EINVAL;

	reply->retcode = cpu_to_le32(0);
	reply->link_rate = cpu_to_le32(dptx->link_rate);

	return 0;
}

static int
dptxport_call_will_change_link_config(struct apple_epic_service *service)
{
	struct dptx_port *dptx = service->cookie;
	struct apple_dcp *dcp = service->ep->dcp;

	/*
	 * An idle DPTX can switch off both the lanes and the link clock
	 * while the tunnel and sink remain present. Save the accepted
	 * pair only across a single change to zero lanes and zero rate.
	 */
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (READ_ONCE(dcp->tunnel_service) == service && dcp_tunnel_active(dcp) &&
		    READ_ONCE(dcp->tunnel_port) == dptx && !dcp->crtc_active &&
		    dcp->connector && READ_ONCE(dcp->connector->connected) &&
		    dptx->active_link.rate && dptx->active_link.lanes && !dptx->idle_pending) {
			dptx->idle_link = dptx->active_link;
			dptx->idle_pending = true;
		} else {
			dptx_forget_idle_link(dptx);
		}
	}

	dptx->phy_ops.dp.set_lanes = 0;
	dptx->phy_ops.dp.set_rate = 0;
	dptx->phy_ops.dp.set_voltages = 0;
	dptx->neo_drive_valid = false;

	return 0;
}

static int
dptxport_call_did_change_link_config(struct apple_epic_service *service)
{
	struct dptx_port *dptx = service->cookie;

	scoped_guard(spinlock_irqsave, &service->ep->dcp->link_lock) {
		if (dptx->idle_pending && !dptx->active_link.lanes && !dptx->active_link.rate)
			dptx->idle_pending = false;
		else
			dptx_forget_idle_link(dptx);
	}

	/* Let the link settle without occupying the AFK worker CPU. */
	usleep_range(10000, 10100);

	return 0;
}

static int dptxport_call_set_link_rate(struct apple_epic_service *service,
				       const void *data, size_t data_size,
				       void *reply_, size_t reply_size)
{
	struct dptx_port *dptx = service->cookie;
	const struct dptxport_apcall_link_rate *request = data;
	struct dptxport_apcall_link_rate *reply = reply_;
	union phy_configure_opts opts = dptx->phy_ops;
	struct dptx_link limit;
	u32 link_rate;
	int ret;

	if (reply_size < sizeof(*reply) || data_size < sizeof(*request)) {
		dptxport_reset_link(service);
		return -EINVAL;
	}

	link_rate = le32_to_cpu(request->link_rate);
	trace_dptxport_call_set_link_rate(dptx, link_rate);

	if (link_rate && !dptx_8b10b_rate(link_rate)) {
		dev_err(service->ep->dcp->dev,
			"DPTXPort: Unsupported link rate 0x%x requested\n",
			link_rate);
		goto reject;
	}
	if (dptx_tunnel_limit(service, &limit) && link_rate > limit.rate)
		goto reject;

	/* Legacy DP link rate codes are in units of 270 Mb/s. */
	opts.dp.link_rate = link_rate * 270;
	opts.dp.set_rate = 1;
	if (dptx->atcphy && !dptx_skip_phy(service)) {
		ret = phy_configure(dptx->atcphy, &opts);
		if (ret) {
			dev_warn(service->ep->dcp->dev,
				 "DPTXPort: PHY link rate %u failed: %d\n",
				 opts.dp.link_rate, ret);
			goto reject;
		}
	}

	/* A later lane change must not repeat the rate request. */
	dptx->phy_ops.dp.link_rate = opts.dp.link_rate;
	dptx->link_rate = link_rate;
	scoped_guard(spinlock_irqsave, &service->ep->dcp->link_lock) {
		if (link_rate || !dptx->idle_pending)
			dptx_forget_idle_link(dptx);
		dptx->active_link.rate = link_rate;
	}

	reply->retcode = cpu_to_le32(0);
	reply->link_rate = cpu_to_le32(link_rate);

	return 0;

reject:
	dptxport_reset_link(service);
	/* Keep a zero-rate disconnect idempotent even if the PHY is off. */
	if (!link_rate) {
		dptx->phy_ops.dp.link_rate = 0;
		dptx->link_rate = 0;
	}
	reply->retcode = cpu_to_le32(link_rate ? 1 : 0);
	reply->link_rate = cpu_to_le32(0);
	return 0;
}

static int dptxport_call_get_supports_hpd(struct apple_epic_service *service,
					  void *reply_, size_t reply_size)
{
	struct dptxport_apcall_get_support *reply = reply_;

	if (reply_size < sizeof(*reply))
		return -EINVAL;

	reply->retcode = cpu_to_le32(0);
	reply->supported = cpu_to_le32(dptx_hpd_support >= 0 ?
				       !!dptx_hpd_support :
				       dcp_typec_managed(service->ep->dcp));
	return 0;
}

static int
dptxport_call_get_supports_downspread(struct apple_epic_service *service,
				      void *reply_, size_t reply_size)
{
	struct dptxport_apcall_get_support *reply = reply_;

	if (reply_size < sizeof(*reply))
		return -EINVAL;

	reply->retcode = cpu_to_le32(0);
	reply->supported = cpu_to_le32(0);
	return 0;
}

static int
dptxport_call_activate(struct apple_epic_service *service,
		       const void *data, size_t data_size,
		       void *reply, size_t reply_size)
{
	struct dptx_port *dptx = service->cookie;
	const struct apple_dcp *dcp = service->ep->dcp;
	int ret = 0;

	// TODO: hack, use phy_set_mode to select the correct DCP(EXT) input
	// for standalone phy (i.e. not atc phy).
	dev_info(dcp->dev, "DPTXPort: activating PHY\n");
	if (!dcp->typec_mux && !dptx_skip_phy(service)) {
		ret = phy_set_mode_ext(dptx->atcphy, PHY_MODE_DP,
				       dcp->dptx_phy > 3 ?
				       dcp->index : 0);
		if (ret)
			dev_err(dcp->dev, "DPTXPort: PHY activation failed: %d\n",
				ret);
	}
	dev_info(dcp->dev, "DPTXPort: PHY activation returned: %d\n", ret);

	memcpy(reply, data, min(reply_size, data_size));
	if (reply_size >= 4)
		memset(reply, 0, 4);

	return ret;
}

static int
dptxport_call_deactivate(struct apple_epic_service *service,
		       const void *data, size_t data_size,
		       void *reply, size_t reply_size)
{
	struct dptx_port *dptx = service->cookie;

	dptxport_reset_link(service);

	/* deactivate phy */
	if (!dptx_skip_phy(service) && !dcp_typec_managed(service->ep->dcp))
		phy_set_mode_ext(dptx->atcphy, PHY_MODE_INVALID, 0);

	memcpy(reply, data, min(reply_size, data_size));
	if (reply_size >= 4)
		memset(reply, 0, 4);

	return 0;
}

/*
 * Compact firmware adds a second DPTX callback group whose command numbers
 * overlap the original link/PHY callbacks. Commands 3 and 4 carry an
 * 80-byte record. Preserve the traced input prefix, clear the result word,
 * and never echo the pointer-bearing tail back to firmware.
 */
/* Neo 26.6 carries a 32-byte envelope followed by per-lane triples.
 * Native request/MMIO pairs establish words 1/2 as swing/pre-emphasis.
 * Word 0 was only observed as zero; refuse other values without guessing. */
static int dptxport_call_neo_drive(struct apple_epic_service *service, u32 idx,
				 const void *data, size_t data_size,
				 void *reply, size_t reply_size)
{
	struct dptx_port *dptx = service->cookie;
	__le32 *response = reply;
	union phy_configure_opts opts = { }, limits = { };
	u32 lanes, setting[4][3];
	size_t size;
	int ret;

	ret = dcp_rs_parse_neo_drive(idx, data, data_size, &lanes, &setting[0][0]);
	if (ret)
		return ret;
	size = 32 + lanes * 12;
	if (reply_size < size || !dptx->atcphy)
		return -EINVAL;
	if (idx == 4) {
		if (!dptx->neo_drive_valid || lanes != dptx->phy_ops.dp.lanes)
			return -EAGAIN;
		memcpy(reply, data, 16);
		memset(reply + 16, 0, reply_size - 16);
		for (u32 i = 0; i < lanes; i++)
			for (u32 j = 0; j < 3; j++)
				response[8 + i * 3 + j] = cpu_to_le32(dptx->neo_drive[i][j]);
		return 0;
	}
	if (lanes != dptx->phy_ops.dp.lanes)
		return -EINVAL;
	ret = phy_validate(dptx->atcphy, PHY_MODE_DP, 0, &limits);
	if (ret || lanes > limits.dp.lanes)
		return ret ? ret : -EINVAL;
	opts.dp.link_rate = dptx->phy_ops.dp.link_rate;
	opts.dp.lanes = lanes;
	opts.dp.set_voltages = 1;
	for (u32 i = 0; i < lanes; i++) {
		opts.dp.voltage[i] = setting[i][1];
		opts.dp.pre[i] = setting[i][2];
	}
	memcpy(reply, data, size);
	if (reply_size > size)
		memset(reply + size, 0, reply_size - size);
	ret = phy_configure(dptx->atcphy, &opts);
	response[0] = cpu_to_le32(ret ? 1 : 0);
	if (ret) {
		dev_warn(service->ep->dcp->dev, "Neo drive configuration failed: %d\n", ret);
		return 0;
	}
	memcpy(dptx->neo_drive, setting, lanes * sizeof(setting[0]));
	dptx->neo_drive_valid = true;
	return 0;
}

static int dptxport_call_group1(u32 idx, const void *data, size_t data_size,
				void *reply, size_t reply_size)
{
	size_t preserved = min_t(size_t, 32, min(data_size, reply_size));
	size_t result_offset;

	if (idx != 3 && idx != 4)
		return -ENOSYS;

	memcpy(reply, data, preserved);
	if (reply_size > preserved)
		memset(reply + preserved, 0, reply_size - preserved);

	result_offset = idx == 3 ? 0 : 16;
	if (reply_size < result_offset + sizeof(__le32))
		return -EINVAL;
	memset(reply + result_offset, 0, sizeof(__le32));

	return 0;
}

VISIBLE_IF_KUNIT int dptxport_call(struct apple_epic_service *service, u16 group, u32 idx,
				   const void *data, size_t data_size, void *reply,
				   size_t reply_size)
{
	struct dptx_port *dptx = service->cookie;

	if (group == 1 && of_device_is_compatible(service->ep->dcp->dev->of_node,
						 "apple,t8140-dcpext"))
		return dptxport_call_neo_drive(service, idx, data, data_size, reply, reply_size);
	if (group == 1)
		return dptxport_call_group1(idx, data, data_size, reply,
					    reply_size);
	if (group)
		return -ENOSYS;

	trace_dptxport_apcall(dptx, idx, data_size);

	switch (idx) {
	case DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG:
		return dptxport_call_will_change_link_config(service);
	case DPTX_APCALL_DID_CHANGE_LINK_CONFIG:
		return dptxport_call_did_change_link_config(service);
	case DPTX_APCALL_GET_MAX_LINK_RATE:
		return dptxport_call_get_max_link_rate(service, reply,
						       reply_size);
	case DPTX_APCALL_GET_LINK_RATE:
		return dptxport_call_get_link_rate(service, reply, reply_size);
	case DPTX_APCALL_SET_LINK_RATE:
		return dptxport_call_set_link_rate(service, data, data_size,
						   reply, reply_size);
	case DPTX_APCALL_GET_MAX_LANE_COUNT:
		return dptxport_call_get_max_lane_count(service, reply, reply_size);
        case DPTX_APCALL_SET_ACTIVE_LANE_COUNT:
		return dptxport_call_set_active_lane_count(service, data, data_size,
							   reply, reply_size);
	case DPTX_APCALL_GET_SUPPORTS_HPD:
		return dptxport_call_get_supports_hpd(service, reply,
						      reply_size);
	case DPTX_APCALL_GET_SUPPORTS_DOWN_SPREAD:
		return dptxport_call_get_supports_downspread(service, reply,
							     reply_size);
	case DPTX_APCALL_GET_MAX_DRIVE_SETTINGS:
		return dptxport_call_get_max_drive_settings(service, reply,
							    reply_size);
	case DPTX_APCALL_GET_DRIVE_SETTINGS:
		return dptxport_call_get_drive_settings(service, data, data_size,
							reply, reply_size);
	case DPTX_APCALL_SET_DRIVE_SETTINGS:
		return dptxport_call_set_drive_settings(service, data, data_size,
							reply, reply_size);
        case DPTX_APCALL_ACTIVATE:
		return dptxport_call_activate(service, data, data_size,
					      reply, reply_size);
	case DPTX_APCALL_DEACTIVATE:
		return dptxport_call_deactivate(service, data, data_size,
						reply, reply_size);
	default:
		/* just try to ACK and hope for the best... */
		dev_info(service->ep->dcp->dev, "DPTXPort: acking unhandled call %u\n",
			idx);
		fallthrough;
	case DPTX_APCALL_GET_DOWN_SPREAD:
	case DPTX_APCALL_SET_DOWN_SPREAD:
		memcpy(reply, data, min(reply_size, data_size));
		if (reply_size >= 4)
			memset(reply, 0, 4);
		return 0;
	}
}

static void dptxport_init(struct apple_epic_service *service, const char *name,
			  const char *class, s64 unit)

{
	dev_info(service->ep->dcp->dev,
		 "DPTX init name=%s class=%s unit=%lld compact=%d\n",
		 name, class, unit, service->ep->compact);
	if (service->ep->compact) {
		if (unit < 0)
			return;
		if (unit == 0)
			service->defer_start = true;
	} else {
		if (strcmp(name, "dcpdptx-port-epic"))
			return;
		if (strcmp(class, "AppleDCPDPTXRemotePort"))
			return;
	}

	trace_dptxport_init(service->ep->dcp, unit);

	switch (unit) {
	case 0:
	case 1:
		if (service->ep->dcp->dptxport[unit].enabled) {
			dev_err(service->ep->dcp->dev,
				"DPTXPort: unit %lld already exists\n", unit);
			return;
		}
		service->ep->dcp->dptxport[unit].unit = unit;
		service->ep->dcp->dptxport[unit].service = service;
		service->ep->dcp->dptxport[unit].enabled = true;
		service->cookie = (void *)&service->ep->dcp->dptxport[unit];
		complete(&service->ep->dcp->dptxport[unit].enable_completion);
		break;
	default:
		dev_err(service->ep->dcp->dev, "DPTXPort: invalid unit %lld\n",
			unit);
	}
}

static const struct apple_epic_service_ops dptxep_ops[] = {
	{
		.name = "AppleDCPDPTXRemotePort",
		.init = dptxport_init,
		.call = dptxport_call,
	},
	{
		.name = "dcpdptx-port-epic",
		.init = dptxport_init,
		.call = dptxport_call,
	},
	{}
};

/*
 * EXPERIMENTAL USB4 DP tunnel test hook (not for upstream).
 *
 * Claim with "ID:claim", then write "ID:activate SOURCE" to prepare
 * the USB4 activation, request the display and raise HPD only after
 * rechecking the path. Losing this source withdraws HPD and releases
 * the claim after scanout stops. Explicit shutdown uses "ID:nohpd"
 * then "ID:release". Keep the global PHY diagnostic off.
 * Reading returns the owner ID, or zero when idle. Only the unscoped
 * legacy interface accepts three hexadecimal firmware arguments.
 */
static bool legacy_tunnel_wake;
module_param_named(lg_tunnel_wake, legacy_tunnel_wake, bool, 0444);
MODULE_PARM_DESC(lg_tunnel_wake, "Use DCP hotplug for the legacy j614c tunnel test");

/* Unscoped requests have no validated route. Keep their original restrictions. */
static bool dptx_legacy_hpd_ready(struct apple_dcp *dcp)
{
	return dcp->legacy_display_requested && dcp->dptxport[0].service &&
	       dptx_skip_phy(dcp->dptxport[0].service) &&
	       of_machine_is_compatible("apple,j614c") &&
	       !strcmp(dev_name(dcp->dev), "3a2e00000.dcp");
}

static void dptx_set_tunnel_hpd(struct apple_dcp *dcp, bool on)
{
	lockdep_assert_held(&dcp->hpd_mutex);

	/* Record a successful scoped assertion even if HDMI arrived during the RPC. */
	if (on && !dcp->tunnel_service) {
		if (!dptx_legacy_hpd_ready(dcp))
			return;
		if (!dcp->hdmi_hpd || gpiod_get_value_cansleep(dcp->hdmi_hpd) != 0)
			return;
	}

	guard(spinlock_irqsave)(&dcp->link_lock);
	WRITE_ONCE(dcp->tunnel_hpd, on ? DCP_TUNNEL_HPD_ASSERTED : DCP_TUNNEL_HPD_OFF);
}

/*
 * A port can be reused by a different sink. Retire the whole table,
 * including any transfer that started under the previous owner.
 */
static void dptx_set_tunnel_port(struct apple_dcp *dcp, struct dptx_port *port)
{
	lockdep_assert_held(&dcp->hpd_mutex);

	if (dcp->tunnel_port == port)
		return;

	guard(mutex)(&dcp->modes_lock);
	WRITE_ONCE(dcp->nr_modes, 0);
	kfree(dcp->modes);
	dcp->modes = NULL;
	WRITE_ONCE(dcp->sink_hdr10, false);
	dcpavserv_disconnect(&dcp->dcpavserv);
	WRITE_ONCE(dcp->width_mm, 0);
	WRITE_ONCE(dcp->height_mm, 0);
	WRITE_ONCE(dcp->tunnel_port, port);
	/* Publish the port before dcp_host_prop_start() snapshots its generation. */
	smp_store_release(&dcp->tunnel_generation, dcp->tunnel_generation + 1);
}

struct dptx_loss_watch {
	struct work_struct work;
	struct apple_dcp *dcp;
	u64 source;
	u64 claim;
	bool attempted;
	int result;
};

static int dptx_tunnel_hpd(struct apple_dcp *dcp, struct apple_epic_service *service,
			   u64 cookie, bool on)
{
	struct dptx_port *old = READ_ONCE(dcp->tunnel_port);
	int ret;

	lockdep_assert_held(&dcp->hpd_mutex);
	if (cookie && dcp->tunnel_phase !=
	    (on ? DCP_TUNNEL_REQUESTED : DCP_TUNNEL_WITHDRAW))
		return -EINVAL;
	if (!on)
		dptx_set_tunnel_hpd(dcp, false);

	/* TimingElements may arrive before the HPD call returns. */
	if (on)
		dptx_set_tunnel_port(dcp, service->cookie);
	ret = dptxport_set_hpd(service, on);
	if (ret || !on) {
		dptxport_reset_link(service);
		dptx_set_tunnel_port(dcp, ret ? old : NULL);
	}
	/* Even a failed assertion needs a confirmed low before reuse. */
	if (cookie)
		dcp->tunnel_phase = on || ret ? DCP_TUNNEL_WITHDRAW : DCP_TUNNEL_DRAINING;
	if (!ret && on)
		dptx_set_tunnel_hpd(dcp, true);
	dev_info(dcp->dev, "dptx_tunnel_test: setHPD(%d) -> %d\n", on, ret);
	return ret;
}

/* Caller holds the lifecycle and HPD locks, in that order. */
static bool dptx_tunnel_ready(struct apple_dcp *dcp)
{
	lockdep_assert_held(&dcp->hpd_mutex);
	return dcp->dptxport[0].enabled && dcp->active && !dcp->unbinding &&
	       !dcp->crashed && !dcp_lifecycle_sleeping() && !dcp_retirement_is_retired(dcp) &&
	       !dcp_retirement_failed(dcp) && !READ_ONCE(dptx_bypass_phy) &&
	       dcp->hdmi_hpd && !dcp->hdmi_phy_active && !dcp->xbar_selected;
}

static bool dptx_tunnel_can_start(struct apple_dcp *dcp)
{
	return dptx_tunnel_ready(dcp) && gpiod_get_value_cansleep(dcp->hdmi_hpd) == 0;
}

/* Explicit cleanup and path loss can arrive in either order. */
static int dptx_tunnel_withdraw(struct apple_dcp *dcp, struct apple_epic_service *service)
{
	struct dptx_loss_watch *watch = dcp->tunnel_watch;
	int ret;

	lockdep_assert_held(&dcp->hpd_mutex);
	if (!watch)
		return -EINVAL;
	if (watch->attempted)
		return watch->result;

	/*
	 * A new HDMI sink blocks starting a tunnel. It must not prevent
	 * the owner of the selected route from withdrawing its request.
	 */
	if (!dptx_tunnel_ready(dcp) || IS_ERR_OR_NULL(dcp->tunnel_mux) ||
	    dcp->dptxport[0].connected || watch->claim != dcp->tunnel_cookie ||
	    service != dcp->tunnel_service || service != dcp->dptxport[0].service)
		return -ENODEV;

	if (dcp->tunnel_phase == DCP_TUNNEL_REQUESTED && !dcp->tunnel_port) {
		/* The request completed but HPD was never asserted. */
		ret = dptxport_release_display(service);
		if (!ret) {
			dcp->legacy_display_requested = false;
			dcp->tunnel_phase = DCP_TUNNEL_DRAINING;
		}
	} else if (dcp->tunnel_phase == DCP_TUNNEL_WITHDRAW &&
		   (!dcp->tunnel_port || dcp->tunnel_port == service->cookie)) {
		ret = dptx_tunnel_hpd(dcp, service, watch->claim, false);
	} else {
		return -EINVAL;
	}

	watch->attempted = true;
	watch->result = ret;
	return ret;
}

/* Deselect releases the mux lock even on error. Never repeat it. */
int dptxep_release_route(struct apple_dcp *dcp)
{
	struct mux_control *mux = dcp->tunnel_mux;
	int ret;

	lockdep_assert_held(&dcp->hpd_mutex);
	if (IS_ERR_OR_NULL(mux))
		return PTR_ERR_OR_ZERO(mux);

	scoped_guard(spinlock_irqsave, &dcp->link_lock)
		dcp->tunnel_limit = (struct dptx_link){};
	ret = mux_control_deselect(mux);
	mux_control_put(mux);
	dcp->tunnel_mux = ret ? ERR_PTR(ret) : NULL;
	return ret;
}

#if defined(TB_DP_SOURCE_LIMITS) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
/* Require a single, reciprocal path from this connector to peer port 0. */
static struct device_node *dptx_tunnel_peer(struct device_node *connector, u32 index)
{
	struct device_node *port __free(device_node) = of_graph_get_port_by_id(connector, index);
	struct device_node *local __free(device_node) = NULL;
	struct device_node *remote __free(device_node) = NULL;
	struct device_node *back __free(device_node) = NULL;
	struct device_node *peer __free(device_node) = NULL;
	struct of_endpoint ep;

	if (!of_device_is_available(port) || of_get_child_count(port) != 1)
		return NULL;
	local = of_graph_get_next_port_endpoint(port, NULL);
	if (!of_device_is_available(local) || of_graph_parse_endpoint(local, &ep) || ep.id)
		return NULL;
	remote = of_graph_get_remote_endpoint(local);
	if (!of_device_is_available(remote) || !of_node_name_eq(remote, "endpoint") ||
	    of_graph_parse_endpoint(remote, &ep) || ep.port || ep.id)
		return NULL;
	peer = of_get_parent(remote);
	if (!of_device_is_available(peer) || of_get_child_count(peer) != 1)
		return NULL;
	back = of_graph_get_remote_endpoint(remote);
	if (back != local)
		return NULL;

	return of_graph_get_port_parent(remote);
}

/* Resolve the connector's native display path without binding to its driver. */
static struct device *dptx_tunnel_direct(struct device_node *connector)
{
	struct device_node *direct __free(device_node) = NULL;
	struct device_node *port __free(device_node) = NULL;
	struct device_node *phy __free(device_node) = NULL;
	struct device_node *lanes __free(device_node) = NULL;

	if (!of_device_is_available(connector) ||
	    !of_device_is_compatible(connector, "usb-c-connector"))
		return NULL;

	/* Port 3 carries display HPD, port 1 the SuperSpeed lanes. */
	direct = dptx_tunnel_peer(connector, 3);
	if (!of_device_is_available(direct) || !of_device_is_compatible(direct, "apple,dcpext"))
		return NULL;
	port = of_parse_phandle(direct, "apple,typec-connector", 0);
	phy = of_parse_phandle(direct, "phys", 0);
	lanes = dptx_tunnel_peer(connector, 1);
	if (port != connector || !of_device_is_available(lanes) || phy != lanes)
		return NULL;

	return bus_find_device_by_of_node(&platform_bus_type, direct);
}

static struct mux_control *dptx_tunnel_mux(struct mux_control *source,
					   const struct tb_dp_source_route *route, u32 *target)
{
	struct device *dev __free(put_device) = dptx_tunnel_direct(to_of_node(route->connector));
	struct device_node *np;
	u32 atc, die = 0;

	if (!dev)
		return ERR_PTR(-ENODEV);

	/* Only the core 1 destination for DP IN 0 is known. */
	if (route->input)
		return ERR_PTR(-EOPNOTSUPP);

	/* Use the connector's PHY, not the fixed output supplying the stream. */
	np = dev->of_node;
	if (of_property_count_u32_elems(np, "apple,dptx-phy") != 1 ||
	    of_property_read_u32(np, "apple,dptx-phy", &atc) ||
	    !FIELD_FIT(DCPDPTX_REMOTE_PORT_ATC, atc))
		return ERR_PTR(-EINVAL);
	if (of_property_present(np, "apple,dptx-die") &&
	    (of_property_count_u32_elems(np, "apple,dptx-die") != 1 ||
	     of_property_read_u32(np, "apple,dptx-die", &die) ||
	     !FIELD_FIT(DCPDPTX_REMOTE_PORT_DIE, die)))
		return ERR_PTR(-EINVAL);

	*target = dptxport_target(1, atc, die);
	return apple_dpxbar_get_dpin(source, dev, route->input);
}

static bool dptx_source_current(struct apple_dcp *dcp)
{
	struct dptx_loss_watch *watch = dcp->tunnel_watch;

	lockdep_assert_held(&dcp->hpd_mutex);
	return !IS_ERR_OR_NULL(dcp->tunnel_mux) && watch &&
	       watch->claim == dcp->tunnel_cookie && !watch->attempted &&
	       dptx_tunnel_can_start(dcp) &&
	       tb_dp_source_is_current(watch->source, &watch->work);
}

static int dptx_validate_source(struct apple_dcp *dcp)
{
	struct dptx_loss_watch *watch = dcp->tunnel_watch;
	int ret;

	if (!dptx_source_current(dcp))
		return -ESTALE;

	ret = tb_dp_source_validate(watch->source, &watch->work);
	if (ret)
		return ret;

	/* The domain can disappear as soon as the check drops its lock. */
	return dptx_source_current(dcp) ? 0 : -ESTALE;
}

/* No domain lock or borrowed Thunderbolt objects enter the DCP path. */
static void dptx_source_lost(struct work_struct *work)
{
	struct dptx_loss_watch *watch = container_of(work, struct dptx_loss_watch, work);
	struct apple_dcp *dcp = watch->dcp;
	struct apple_epic_service *service;

	dcp_lifecycle_lock();
	mutex_lock(&dcp->hpd_mutex);
	service = dcp->dptxport[0].service;
	if (watch->attempted || dcp->tunnel_watch != watch || dcp->tunnel_cookie != watch->claim ||
	    !service || dcp->tunnel_phase == DCP_TUNNEL_CLAIMED)
		goto out;

	if (!dptx_tunnel_withdraw(dcp, service)) {
		WRITE_ONCE(dcp->tunnel_retiring, watch->claim);
		dcp_tunnel_disconnected(dcp);
		dptxep_tunnel_idle(dcp);
	}
	if (watch->attempted)
		dev_info(dcp->dev, "DP source loss: withdrawal returned %d\n", watch->result);
out:
	mutex_unlock(&dcp->hpd_mutex);
	dcp_lifecycle_unlock();
}

static int dptx_prepare_source(struct apple_dcp *dcp, u64 id, u32 *target)
{
	struct tb_dp_source_route route = {};
	struct dptx_loss_watch *watch;
	struct mux_control *mux;
	int ret;

	lockdep_assert_held(&dcp->hpd_mutex);
	if (!dcp->xbar)
		return -EOPNOTSUPP;
	if (dcp->tunnel_watch || dcp->tunnel_mux || dcp->tunnel_phase != DCP_TUNNEL_CLAIMED ||
	    dcp->tunnel_port || dcp->hdmi_phy_active || dcp->xbar_selected)
		return -EBUSY;

	watch = kzalloc_obj(*watch);
	if (!watch)
		return -ENOMEM;
	INIT_WORK(&watch->work, dptx_source_lost);
	watch->dcp = dcp;
	watch->claim = dcp->tunnel_cookie;
	watch->source = id;
	/* A queued unplug must take hpd_mutex before examining this watch. */
	ret = tb_dp_source_prepare(id, &watch->work, &route);
	if (ret) {
		kfree(watch);
		return ret;
	}
	/* Even a failed selection must drain the registered work at release. */
	dcp->tunnel_watch = watch;
	mux = dptx_tunnel_mux(dcp->xbar, &route, target);
	fwnode_handle_put(route.connector);
	if (IS_ERR(mux))
		return PTR_ERR(mux);

	if (route.max_rate % 270 || !dptx_8b10b_rate(route.max_rate / 270) ||
	    (route.max_lanes != 1 && route.max_lanes != 2 && route.max_lanes != 4))
		ret = -ERANGE;
	else if (dcp->xbar_mux_index >= mux_control_states(mux))
		ret = -EINVAL;
	else if (!dptx_tunnel_can_start(dcp) || !tb_dp_source_is_current(id, &watch->work))
		ret = -ESTALE;
	else
		ret = mux_control_try_select(mux, dcp->xbar_mux_index);
	if (ret) {
		mux_control_put(mux);
		return ret;
	}

	dcp->tunnel_mux = mux;
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		dcp->tunnel_limit.rate = route.max_rate / 270;
		dcp->tunnel_limit.lanes = route.max_lanes;
	}
	return 0;
}

static void dptx_unwatch_source(struct dptx_loss_watch *watch)
{
	if (watch) {
		tb_dp_source_unwatch(watch->source, &watch->work);
		kfree(watch);
	}
}
#else
static bool dptx_source_current(struct apple_dcp *dcp)
{
	return false;
}

static int dptx_validate_source(struct apple_dcp *dcp)
{
	return -EOPNOTSUPP;
}

static int dptx_prepare_source(struct apple_dcp *dcp, u64 id, u32 *target)
{
	return -EOPNOTSUPP;
}

static void dptx_unwatch_source(struct dptx_loss_watch *watch)
{
}
#endif

/*
 * Lab access to the fixed-output transmitter. Claim before validation
 * and keep callbacks assigned until the old scanout has actually stopped.
 * Caller holds the CRTC, lifecycle and HPD locks, in that order.
 */
static int dptx_tunnel_claim(struct apple_dcp *dcp, u64 cookie, bool claim, u64 source)
{
	struct apple_epic_service *service = dcp->dptxport[0].service;
	struct drm_crtc_state *state = dcp->crtc->base.state;
	bool retired = dcp_retirement_is_retired(dcp);
	int ret;

	lockdep_assert_held(&dcp->hpd_mutex);

	if (dcp_lifecycle_sleeping())
		return -EAGAIN;
	if (!service || !dcp->dptxport[0].enabled || !dcp->connector ||
	    !dcp->active || dcp->unbinding || dcp->crashed ||
	    (retired && !source) || dcp_retirement_failed(dcp))
		return -ENODEV;
	if (!state || dcp->tunnel_port)
		return -EBUSY;
	/*
	 * A native output can still own the port after its connector
	 * disappears. Its disconnect and the final commit both kick
	 * the worker. Only an unprepared offer may wait for them.
	 */
	if (state->enable || state->active ||
	    (state->commit && !completion_done(&state->commit->hw_done)) ||
	    READ_ONCE(dcp->connector->connected) || (claim && dcp->dptxport[0].connected))
		return source && !retired && !dcp->tunnel_service ? -EAGAIN : -EBUSY;

	if (!claim) {
		if (dcp->tunnel_service != service || cookie != dcp->tunnel_cookie)
			return -ESTALE;
		if (dcp->tunnel_phase != DCP_TUNNEL_CLAIMED &&
		    dcp->tunnel_phase != DCP_TUNNEL_DRAINING)
			return -EBUSY;
		ret = dptxep_release_route(dcp);
		if (ret)
			return ret;
		WRITE_ONCE(dcp->tunnel_service, NULL);
		WRITE_ONCE(dcp->tunnel_retiring, 0);
		return 0;
	}

	if (!dcp->hdmi_hpd || dcp->main_display || dcp_typec_managed(dcp) ||
	    dcp->fw_compat == DCP_FIRMWARE_V_26_6_T8140)
		return -EOPNOTSUPP;
	if (dcp->tunnel_service || dcp->tunnel_mux || READ_ONCE(dptx_bypass_phy) ||
	    dcp->hdmi_phy_active || dcp->xbar_selected || dcp->hdmi_release_failed)
		return -EBUSY;
	/* The final HDMI sample will kick an unprepared offer. */
	if (READ_ONCE(dcp->hdmi_hpd_debouncing))
		return source && !retired ? -EAGAIN : -EBUSY;
	if (gpiod_get_value_cansleep(dcp->hdmi_hpd) != 0)
		return -EBUSY;
	for (int i = 0; i < ARRAY_SIZE(dcp->dptxport); i++)
		if (dcp->dptxport[i].connected)
			return -EBUSY;

	if (cookie <= dcp->tunnel_cookie || (source && dcp->tunnel_pending != source))
		return -ESTALE;
	if (!dcp_typec_tunnel_available_locked(dcp))
		return source ? -EAGAIN : -EBUSY;
	if (retired)
		return -EHOSTDOWN;
	dcp->tunnel_cookie = cookie;
	dcp->tunnel_phase = DCP_TUNNEL_CLAIMED;
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		dcp->tunnel_limit = (struct dptx_link){};
		WRITE_ONCE(dcp->tunnel_service, service);
	}
	return 0;
}

static int dptx_tunnel_change_owner(struct apple_dcp *dcp, u64 cookie, bool claim, u64 source)
{
	struct dptx_loss_watch *watch = NULL;
	int ret;

	if (!dcp->crtc || !cookie)
		return -EINVAL;

	ret = drm_modeset_lock(&dcp->crtc->base.mutex, NULL);
	if (ret)
		return ret;
	dcp_lifecycle_lock();
	mutex_lock(&dcp->hpd_mutex);
	ret = dptx_tunnel_claim(dcp, cookie, claim, source);
#if defined(TB_DP_SOURCE_CAN_PREPARE) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
	if (ret == -EHOSTDOWN && source) {
		struct apple_epic_service *service = dcp->dptxport[0].service;

		/*
		 * Keep idle retirement and system sleep serialized with the
		 * claim. Drop the HPD mutex across the firmware restart, then
		 * check the offer, service and native output again.
		 */
		mutex_unlock(&dcp->hpd_mutex);
		ret = tb_dp_source_can_prepare(source) ?
			dcp_retirement_restart_locked(dcp) : -ESTALE;
		mutex_lock(&dcp->hpd_mutex);
		/* Only system sleep can defer an offer to resume. */
		if (ret == -EAGAIN)
			ret = -EHOSTDOWN;
		if (!ret && service != dcp->dptxport[0].service)
			ret = -ESTALE;
		if (!ret)
			ret = dptx_tunnel_claim(dcp, cookie, claim, source);
	}
#endif
	if (!ret && !claim) {
		watch = dcp->tunnel_watch;
		dcp->tunnel_watch = NULL;
	}
	mutex_unlock(&dcp->hpd_mutex);
	drm_modeset_unlock(&dcp->crtc->base.mutex);
	/* Native connection can wait for link configuration. */
	if (!ret && !claim)
		dcp_tunnel_released_locked(dcp);
	dcp_lifecycle_unlock();
	dptx_unwatch_source(watch);
	return ret;
}

#if defined(TB_DP_SOURCE_LISTENER) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
static void dptx_start_pending(struct apple_dcp *dcp);
#else
static inline void dptx_start_pending(struct apple_dcp *dcp) { }
#endif

/*
 * HPD withdrawal, the disconnected callback and the commit disabling
 * scanout can arrive in any order. Each gives the same worker a chance
 * to finish. Never wait for a modeset while holding the HPD lock.
 */
static void dptx_tunnel_work(struct work_struct *work)
{
	struct apple_dcp *dcp = container_of(work, struct apple_dcp, tunnel_work);
	u64 cookie;
	int ret;

	scoped_guard(mutex, &dcp->hpd_mutex)
		cookie = dcp->tunnel_retiring;

	if (cookie) {
		/* Revalidate the old claim and completion under the CRTC lock. */
		ret = dptx_tunnel_change_owner(dcp, cookie, false, 0);
		if (ret && ret != -EBUSY && ret != -ESTALE && ret != -EAGAIN)
			dev_warn(dcp->dev, "failed to release lost DP source: %d\n", ret);
		if (ret)
			return;
	}

	dptx_start_pending(dcp);
}

void dptxep_tunnel_idle(struct apple_dcp *dcp)
{
	if (dcp && (READ_ONCE(dcp->tunnel_service) || READ_ONCE(dcp->tunnel_pending)))
		queue_work(system_freezable_wq, &dcp->tunnel_work);
}

void dptxep_init_tunnel(struct apple_dcp *dcp)
{
	dcp->tunnel_retiring = 0;
	WRITE_ONCE(dcp->tunnel_pending, 0);
	INIT_LIST_HEAD(&dcp->tunnel_node);
	INIT_WORK(&dcp->tunnel_work, dptx_tunnel_work);
}

/* Opaque lab arguments. Do not derive them from USB4 adapter numbers. */
#define DPTX_LAB_VALIDATE	0x2101
#define DPTX_LAB_CONNECT	0x170a2101

static int dptx_tunnel_request(struct apple_dcp *dcp, struct apple_epic_service *service,
			       u32 vword, u32 cword, u32 target)
{
	bool scoped = dcp->tunnel_service;
	int ret;

	lockdep_assert_held(&dcp->hpd_mutex);
	if (scoped && !dptx_source_current(dcp))
		return -ESTALE;

	dcp->legacy_display_requested = false;
	dptx_set_tunnel_hpd(dcp, false);
	ret = dptxport_validate_target(service, vword, target);
	if (ret)
		return ret;
	if (scoped && !dptx_source_current(dcp))
		return -ESTALE;

	ret = dptxport_connect_target(service, cword, target);
	if (ret)
		return ret;
	if (scoped && !dptx_source_current(dcp))
		return -ESTALE;

	ret = dptxport_request_display(service);
	if (scoped)
		dcp->tunnel_phase = ret ? DCP_TUNNEL_WITHDRAW : DCP_TUNNEL_REQUESTED;
	if (!scoped && !ret && legacy_tunnel_wake && vword == DPTX_LAB_VALIDATE &&
	    cword == DPTX_LAB_CONNECT && target == dptxport_target(1, 1, 0))
		dcp->legacy_display_requested = true;
	dev_info(dcp->dev, "dptx_tunnel_test: requestDisplay -> %d\n", ret);
	return ret;
}

static int dptx_tunnel_activate(struct apple_dcp *dcp, u64 id)
{
	struct apple_epic_service *service = dcp->tunnel_service;
	u32 target;
	int ret;

	ret = dptx_prepare_source(dcp, id, &target);
	if (ret)
		return ret;

	ret = dptx_tunnel_request(dcp, service, DPTX_LAB_VALIDATE, DPTX_LAB_CONNECT, target);
	if (ret) {
		/* Once requestDisplay has run even an error needs withdrawal. */
		if (dcp->tunnel_phase == DCP_TUNNEL_CLAIMED)
			return dptxep_release_route(dcp) ?: ret;
		return ret;
	}

	ret = dptx_validate_source(dcp);
	if (ret) {
		/* No HPD was sent. Share the unwind with any pending loss work. */
		return dptx_tunnel_withdraw(dcp, service) ?: ret;
	}

	return dptx_tunnel_hpd(dcp, service, dcp->tunnel_cookie, true);
}

#if defined(TB_DP_SOURCE_LISTENER) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
static LIST_HEAD(dptx_tunnel_outputs);

static bool dptx_watch_lost(struct apple_dcp *dcp)
{
	struct dptx_loss_watch *watch = dcp->tunnel_watch;

	lockdep_assert_held(&dcp->hpd_mutex);
	return watch && watch->claim == dcp->tunnel_cookie &&
	       !tb_dp_source_is_current(watch->source, &watch->work);
}

/* Serialize offers from different connectors with the old route release. */
static void dptx_offer_source(void *data, u64 id)
{
	struct apple_dcp *dcp = data;

	scoped_guard(mutex, &dcp->hpd_mutex)
		WRITE_ONCE(dcp->tunnel_pending, max(dcp->tunnel_pending, id));
	queue_work(system_freezable_wq, &dcp->tunnel_work);
}

static void dptx_start_pending(struct apple_dcp *dcp)
{
	struct apple_epic_service *service;
	struct dptx_loss_watch *watch;
	u64 cookie, id;
	int ret;

	scoped_guard(mutex, &dcp->hpd_mutex) {
		id = dcp->tunnel_pending;
		if (!id)
			return;

		/*
		 * An unplug removes the source before the loss callback runs.
		 * Let that callback and the final commit finish the old claim.
		 * Keep a live stream or a failed withdrawal undisturbed.
		 */
		watch = dcp->tunnel_watch;
		if (watch && id > watch->source && !watch->result && dptx_watch_lost(dcp))
			return;

		if (dcp->tunnel_service) {
			WRITE_ONCE(dcp->tunnel_pending, 0);
			return;
		}
	}

	cookie = ktime_get_ns();
	ret = dptx_tunnel_change_owner(dcp, cookie, true, id);
	if (ret) {
		/* Sleep, native disable and display limits can defer an offer. */
		if (ret != -EAGAIN) {
			guard(mutex)(&dcp->hpd_mutex);
			if (dcp->tunnel_pending == id)
				WRITE_ONCE(dcp->tunnel_pending, 0);
		}
		dev_dbg(dcp->dev, "DP source unavailable: %d\n", ret);
		return;
	}

	dcp_lifecycle_lock();
	mutex_lock(&dcp->hpd_mutex);
	service = dcp->dptxport[0].service;
	if (!service || dcp->tunnel_service != service || dcp->tunnel_cookie != cookie ||
	    dcp->tunnel_phase != DCP_TUNNEL_CLAIMED || dcp->tunnel_watch ||
	    dcp->tunnel_pending != id) {
		ret = -ESTALE;
	} else if (!dptx_tunnel_can_start(dcp)) {
		ret = -ENODEV;
	} else {
		ret = dptx_tunnel_activate(dcp, id);
		/* A failed request or HPD can still have reached firmware. */
		if (ret && dcp->tunnel_phase == DCP_TUNNEL_WITHDRAW)
			dptx_tunnel_withdraw(dcp, service);
	}
	/* Sleep can also start after the claim, before preparation. */
	if (!dcp_lifecycle_sleeping() && dcp->tunnel_pending == id)
		WRITE_ONCE(dcp->tunnel_pending, 0);
	if (ret && service && dcp->tunnel_cookie == cookie && dcp->tunnel_service == service &&
	    (dcp->tunnel_phase == DCP_TUNNEL_CLAIMED ||
	     dcp->tunnel_phase == DCP_TUNNEL_DRAINING))
		WRITE_ONCE(dcp->tunnel_retiring, cookie);
	mutex_unlock(&dcp->hpd_mutex);
	dcp_lifecycle_unlock();

	if (ret) {
		dev_dbg(dcp->dev, "DP source activation failed: %d\n", ret);
		/* Also covers failure before a loss watch could be installed. */
		ret = dptx_tunnel_change_owner(dcp, cookie, false, 0);
		if (ret && ret != -EBUSY && ret != -ESTALE && ret != -EAGAIN)
			dev_warn(dcp->dev, "failed to drop unused DP source: %d\n", ret);
	}
}

static void dptx_listen(struct apple_dcp *source, struct apple_dcp *native)
{
	struct device_node *connector __free(device_node) = NULL;
	struct device_node *direct __free(device_node) = NULL;
	struct tb_dp_source_listener *listener;
	struct tb_dp_source_route route = {};
	struct mux_control *mux;
	u32 target;

	connector = of_parse_phandle(native->dev->of_node, "apple,typec-connector", 0);
	if (!connector)
		return;
	direct = of_graph_get_remote_node(connector, 3, 0);
	if (!direct || direct != native->dev->of_node)
		return;

	/* Validate the shared fabric without selecting or powering the mux. */
	route.connector = of_fwnode_handle(connector);
	mux = dptx_tunnel_mux(source->xbar, &route, &target);
	if (IS_ERR(mux))
		return;
	mux_control_put(mux);

	listener = tb_dp_source_listen(route.connector, route.input, dptx_offer_source, source);
	if (IS_ERR(listener)) {
		dev_warn(native->dev, "Cannot listen for DP sources: %pe\n", listener);
		return;
	}
	native->tunnel_input = listener;
}
#endif

void dptxep_register_inputs(struct drm_device *drm)
{
#if defined(TB_DP_SOURCE_LISTENER) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
	struct apple_dcp *source = NULL;
	struct drm_crtc *crtc;

	/* Do not guess when more than one fixed output could supply the stream. */
	drm_for_each_crtc(crtc, drm) {
		struct apple_dcp *dcp = platform_get_drvdata(to_apple_crtc(crtc)->dcp);

		if (!dcp->hdmi_hpd || dcp->main_display || dcp_typec_managed(dcp) ||
		    dcp->fw_compat != DCP_FIRMWARE_V_26_6 || IS_ERR_OR_NULL(dcp->xbar))
			continue;
		if (source)
			return;
		source = dcp;
	}

	if (source) {
		dcp_lifecycle_lock();
		list_add_tail(&source->tunnel_node, &dptx_tunnel_outputs);
		dcp_lifecycle_unlock();
		drm_for_each_crtc(crtc, drm)
			dptx_listen(source, platform_get_drvdata(to_apple_crtc(crtc)->dcp));
	}
#endif
}

/*
 * Only an asserted and watched USB4 path owns the shared HDMI connector
 * across sleep. Check the existing subscription even while new requests
 * are blocked. A current claim never implies a new hotplug assertion.
 */
u64 dptxep_retained_claim(struct apple_dcp *dcp)
{
#if defined(TB_DP_SOURCE_LISTENER) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
	struct dptx_loss_watch *watch;
	struct dptx_port *port;

	guard(mutex)(&dcp->hpd_mutex);
	if (!dcp_tunnel_active(dcp) || !dcp->active || dcp->crashed || dcp->unbinding ||
	    dcp->tunnel_phase != DCP_TUNNEL_WITHDRAW || dcp->tunnel_retiring)
		return 0;

	port = dcp->tunnel_port;
	if (!port || !port->enabled || !port->service || port->service != dcp->tunnel_service)
		return 0;

	watch = dcp->tunnel_watch;
	if (IS_ERR_OR_NULL(dcp->tunnel_mux) || !watch || watch->attempted ||
	    watch->claim != dcp->tunnel_cookie)
		return 0;

	return tb_dp_source_is_current(watch->source, &watch->work) ? watch->claim : 0;
#else
	return 0;
#endif
}

/* Avoid restoring a saved scanout to a path removed during suspend. */
bool dptxep_tunnel_lost(struct platform_device *pdev)
{
#if defined(TB_DP_SOURCE_LISTENER) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
	struct apple_dcp *dcp = platform_get_drvdata(pdev);

	guard(mutex)(&dcp->hpd_mutex);
	return dptx_watch_lost(dcp);
#else
	return false;
#endif
}

/* A shared slot became available. Only retry registered, unclaimed offers. */
void dptxep_retry_pending_locked(void)
{
#if defined(TB_DP_SOURCE_LISTENER) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
	struct apple_dcp *dcp;

	list_for_each_entry(dcp, &dptx_tunnel_outputs, tunnel_node) {
		if (READ_ONCE(dcp->tunnel_pending) && !READ_ONCE(dcp->tunnel_service))
			queue_work(system_freezable_wq, &dcp->tunnel_work);
	}
#endif
}

/*
 * The connection manager silently retires DP paths at suspend. Work can
 * also run between the freezer and the PM notifier in either direction.
 * Only recheck sources that still belong to this driver. An aborted
 * suspend may have left a working input completely unchanged.
 */
void dptxep_resume_inputs(void)
{
#if defined(TB_DP_SOURCE_LISTENER) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
	struct apple_dcp *dcp;

	/* The caller holds the display lifecycle lock. */
	list_for_each_entry(dcp, &dptx_tunnel_outputs, tunnel_node) {
		struct dptx_loss_watch *watch;

		guard(mutex)(&dcp->hpd_mutex);
		watch = dcp->tunnel_watch;
		if (watch && !watch->attempted && dptx_watch_lost(dcp))
			queue_work(system_freezable_wq, &watch->work);
		if (dcp->tunnel_retiring || dcp->tunnel_pending)
			queue_work(system_freezable_wq, &dcp->tunnel_work);
	}
#endif
}

void dptxep_unregister_inputs(struct drm_device *drm)
{
#if defined(TB_DP_SOURCE_LISTENER) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
	struct drm_crtc *crtc;

	drm_for_each_crtc(crtc, drm) {
		struct apple_dcp *dcp = platform_get_drvdata(to_apple_crtc(crtc)->dcp);

		tb_dp_source_unlisten(dcp->tunnel_input);
		dcp->tunnel_input = NULL;
	}

	/* No listener can add more offers. Drain work already in flight. */
	drm_for_each_crtc(crtc, drm) {
		struct apple_dcp *dcp = platform_get_drvdata(to_apple_crtc(crtc)->dcp);

		if (!dcp->hdmi_hpd)
			continue;
		dcp_lifecycle_lock();
		list_del_init(&dcp->tunnel_node);
		dcp_lifecycle_unlock();
		scoped_guard(mutex, &dcp->hpd_mutex)
			WRITE_ONCE(dcp->tunnel_pending, 0);
		flush_work(&dcp->tunnel_work);
	}
#endif
}

static ssize_t dptx_tunnel_test_show(struct device *dev,
				     struct device_attribute *attr, char *buf)
{
	struct apple_dcp *dcp = dev_get_drvdata(dev);

	if (!dcp)
		return -ENODEV;
	guard(mutex)(&dcp->hpd_mutex);
	return sysfs_emit(buf, "%llu\n", dcp->tunnel_service ? dcp->tunnel_cookie : 0);
}

/* Prefix every scoped test command with the same increasing decimal ID. */
static ssize_t dptx_tunnel_test_store(struct device *dev,
				      struct device_attribute *attr,
				      const char *buf, size_t count)
{
	struct apple_dcp *dcp = dev_get_drvdata(dev);
	struct apple_epic_service *service;
	const char *sep = strchr(buf, ':');
	u32 vword, cword, target;
	u64 cookie = 0;
	int ret;

	if (!dcp)
		return -ENODEV;
	if (sep) {
		char id[21];
		size_t len = sep - buf;

		if (!len || len >= sizeof(id))
			return -EINVAL;
		memcpy(id, buf, len);
		id[len] = '\0';
		if (kstrtou64(id, 10, &cookie) || !cookie)
			return -EINVAL;
		buf = sep + 1;
		if (sysfs_streq(buf, "claim") || sysfs_streq(buf, "release")) {
			ret = dptx_tunnel_change_owner(dcp, cookie, sysfs_streq(buf, "claim"), 0);
			return ret ? ret : count;
		}
	}

	if (cookie)
		dcp_lifecycle_lock();
	mutex_lock(&dcp->hpd_mutex);
	service = dcp->dptxport[0].service;
	if (!service || dcp->unbinding) {
		ret = -ENODEV;
		goto out;
	}
	if (cookie != (dcp->tunnel_service ? dcp->tunnel_cookie : 0) ||
	    (cookie && dcp->tunnel_service != service)) {
		ret = -ESTALE;
		goto out;
	}
	if (sysfs_streq(buf, "hpd") || sysfs_streq(buf, "nohpd")) {
		bool on = sysfs_streq(buf, "hpd");

		if (!cookie)
			ret = dptx_tunnel_hpd(dcp, service, 0, on);
		else if (on)
			ret = -EOPNOTSUPP;
		else
			ret = dptx_tunnel_withdraw(dcp, service);
		goto out;
	}
	if (sysfs_streq(buf, "hpdirq")) {
		/* run50: macOS sends 8:9 after clearing atc1-dpin0 +0x4 bit 1 */
		if (cookie) {
			ret = -EOPNOTSUPP;
			goto out;
		}
		ret = dptxport_hpd_irq(service);
		dev_info(dev, "dptx_tunnel_test: hpd_irq (8:9) -> %d\n", ret);
		goto out;
	}
	if (cookie) {
		size_t len = str_has_prefix(buf, "activate ");
		u64 id;

		if (!dptx_tunnel_can_start(dcp))
			ret = -ENODEV;
		else if (!len)
			ret = -EOPNOTSUPP;
		else if (kstrtou64(buf + len, 10, &id) || !id)
			ret = -EINVAL;
		else
			ret = dptx_tunnel_activate(dcp, id);
	} else if (sscanf(buf, "%x %x %x", &vword, &cword, &target) == 3) {
		ret = dptx_tunnel_request(dcp, service, vword, cword, target);
	} else {
		ret = -EINVAL;
	}
out:
	mutex_unlock(&dcp->hpd_mutex);
	if (cookie)
		dcp_lifecycle_unlock();
	return ret ? ret : count;
}
static DEVICE_ATTR_RW(dptx_tunnel_test);

void dptxep_remove_test(struct apple_dcp *dcp)
{
	struct dptx_loss_watch *watch;

	device_remove_file(dcp->dev, &dev_attr_dptx_tunnel_test);
	/* Disconnect and commit callbacks can still run during shutdown. */
	disable_work_sync(&dcp->tunnel_work);
	mutex_lock(&dcp->hpd_mutex);
	watch = dcp->tunnel_watch;
	dcp->tunnel_watch = NULL;
	mutex_unlock(&dcp->hpd_mutex);
	dptx_unwatch_source(watch);
}

int dptxep_init(struct apple_dcp *dcp)
{
	int ret;
	u32 port;
	unsigned long timeout = msecs_to_jiffies(1000);

	init_completion(&dcp->dptxport[0].enable_completion);
	init_completion(&dcp->dptxport[1].enable_completion);
	init_completion(&dcp->dptxport[0].linkcfg_completion);
	init_completion(&dcp->dptxport[1].linkcfg_completion);

	dcp->dptxep = afk_init(dcp,
			dcp->hw.dptx_endpoint ?: (dcp->fw_compat == DCP_FIRMWARE_V_26_6_T8140 ?
			EPIC2C_ENDPOINT : DPTX_ENDPOINT), dptxep_ops);
	if (IS_ERR(dcp->dptxep))
		return PTR_ERR(dcp->dptxep);

	ret = afk_start(dcp->dptxep);
	if (ret)
		return ret;

	dev_info(dcp->dev, "DPTX waiting for %u port services\n", dcp->hw.num_dptx_ports);
	for (port = 0; port < dcp->hw.num_dptx_ports; port++) {
		ret = wait_for_completion_timeout(&dcp->dptxport[port].enable_completion,
						timeout);
		if (!ret)
			return -ETIMEDOUT;
		else if (ret < 0)
			return ret;
		timeout = ret;
	}

	if (dcp->dptxep->compact && dcp->dptxport[0].service) {
		ret = afk_start_service(dcp->dptxport[0].service);
		if (ret)
			return ret;
	}

	if (device_create_file(dcp->dev, &dev_attr_dptx_tunnel_test))
		dev_warn(dcp->dev, "failed to create dptx_tunnel_test\n");

	return 0;
}
