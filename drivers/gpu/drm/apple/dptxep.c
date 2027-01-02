// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Copyright 2022 Sven Peter <sven@svenpeter.dev> */

#include <kunit/visibility.h>
#include <kunit/static_stub.h>
#include <linux/bitfield.h>
#include <linux/completion.h>
#include <linux/phy/phy.h>
#include <linux/delay.h>
#include <linux/moduleparam.h>
#include <linux/of.h>
#include <linux/unaligned.h>

#include "afk.h"
#include "dcp.h"
#include "dptxep.h"
#include "parser.h"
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
bool dptxport_phy_bypassed(void)
{
	return READ_ONCE(dptx_bypass_phy);
}

/* Opt in to service-owned dispatch; retain the legacy callback baseline. */
static bool tunnel_only;
module_param_named(tunnel_only, tunnel_only, bool, 0444);
MODULE_PARM_DESC(tunnel_only, "Enable experimental service-owned DPTX dispatch");

bool dptxport_tunnel_only(struct apple_dcp *dcp)
{
	KUNIT_STATIC_STUB_REDIRECT(dptxport_tunnel_only, dcp);
	return tunnel_only;
}

static struct dptx_port *
dptxport_bound_locked(struct apple_dcp *dcp, struct apple_epic_service *service)
{
	struct dptx_port *port = NULL;

	lockdep_assert_held(&dcp->link_lock);
	if (!service || service->ep != dcp->dptxep ||
	    !service->ep || service->ep->dcp != dcp ||
	    !READ_ONCE(service->enabled) || READ_ONCE(service->torndown))
		return NULL;
	/* Compare the cookie before dereferencing an accepted embedded port. */
	for (int i = 0; i < ARRAY_SIZE(dcp->dptxport); i++)
		if (service->cookie == &dcp->dptxport[i])
			port = &dcp->dptxport[i];
	if (!port || !port->enabled || port->service != service)
		return NULL;
	/* AFK service slots can be reused; an old address is not a new epoch. */
	for (int i = 0; i < ARRAY_SIZE(dcp->dptxport); i++)
		if (dcp->dptxport[i].tunnel_dispatch &&
		    dcp->dptxport[i].service == service && port != &dcp->dptxport[i])
			return NULL;
	return port;
}

bool dptxport_native_blocked_locked(struct apple_dcp *dcp)
{
	lockdep_assert_held(&dcp->link_lock);
	if (dcp->tunnel_service)
		return true;
	for (int i = 0; i < ARRAY_SIZE(dcp->dptxport); i++)
		if (dcp->dptxport[i].tunnel_dispatch || dcp->dptxport[i].tunnel_reserving)
			return true;
	return false;
}

int dptxport_native_connect_check_locked(struct apple_dcp *dcp, u32 index)
{
	struct dptx_port *port;

	lockdep_assert_held(&dcp->link_lock);
	if (index >= ARRAY_SIZE(dcp->dptxport))
		return -EINVAL;
	if (dptxport_native_blocked_locked(dcp))
		return -EBUSY;
	port = &dcp->dptxport[index];
	return dptxport_bound_locked(dcp, port->service) == port ? 0 : -ESTALE;
}

int dptxport_tunnel_claim_locked(struct apple_dcp *dcp,
			       struct apple_epic_service *service, u64 source)
{
	struct dptx_port *port = dptxport_bound_locked(dcp, service);

	if (!source || port != &dcp->dptxport[0])
		return -ESTALE;
	/* Block new native callbacks without assigning an unpublished tunnel role. */
	if (!port->tunnel_dispatch)
		port->tunnel_reserving = source;
	for (int i = 0; i < ARRAY_SIZE(dcp->dptxport); i++)
		if (dcp->dptxport[i].native_callbacks)
			return -EAGAIN;
	/* The caller publishes the owner before dropping this same link lock. */
	port->tunnel_dispatch = true;
	port->tunnel_reserving = 0;
	return 0;
}

bool dptxport_tunnel_cancel_locked(struct apple_dcp *dcp, u64 source)
{
	struct dptx_port *port = &dcp->dptxport[0];

	lockdep_assert_held(&dcp->hpd_mutex);
	lockdep_assert_held(&dcp->link_lock);
	if (!source || port->tunnel_reserving != source || port->tunnel_dispatch ||
	    dcp->tunnel_service || dcp->tunnel_watch || dcp->tunnel_mux ||
	    dcp->tunnel_port || dcp->tunnel_retiring)
		return false;
	port->tunnel_reserving = 0;
	return true;
}

enum dptx_dispatch {
	DPTX_DISPATCH_REJECT,
	DPTX_DISPATCH_NATIVE,
	DPTX_DISPATCH_TUNNEL,
};

static enum dptx_dispatch
dptxport_callback_begin(struct apple_epic_service *service,
			struct dptx_port **accepted)
{
	struct apple_dcp *dcp = service->ep->dcp;
	struct dptx_port *port;

	guard(spinlock_irqsave)(&dcp->link_lock);
	port = dptxport_bound_locked(dcp, service);
	if (!port)
		return DPTX_DISPATCH_REJECT;
	if (port->tunnel_dispatch)
		return DPTX_DISPATCH_TUNNEL;
	if (dptxport_native_blocked_locked(dcp))
		return DPTX_DISPATCH_REJECT;
	port->native_callbacks++;
	*accepted = port;
	return DPTX_DISPATCH_NATIVE;
}

static void dptxport_callback_end(struct apple_dcp *dcp, struct dptx_port *port)
{
	bool drained = true, blocked;

	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (WARN_ON_ONCE(!port->native_callbacks))
			return;
		port->native_callbacks--;
		for (int i = 0; i < ARRAY_SIZE(dcp->dptxport); i++)
			if (dcp->dptxport[i].native_callbacks)
				drained = false;
		blocked = dptxport_native_blocked_locked(dcp);
	}
	if (drained && blocked)
		dptxep_tunnel_idle(dcp);
}

static bool dptx_skip_phy(struct apple_epic_service *service)
{
	return dptxport_phy_bypassed() ||
	       READ_ONCE(service->ep->dcp->tunnel_service) == service;
}

static unsigned int neo_max_link_rate = LINK_RATE_HBR2;
module_param(neo_max_link_rate, uint, 0644);
MODULE_PARM_DESC(neo_max_link_rate, "Neo rate-qualification limit (0x0a or 0x14)");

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

u32 dptxport_target(u8 core, u8 atc, u8 die)
{
	return FIELD_PREP(DCPDPTX_REMOTE_PORT_CORE, core) |
	       FIELD_PREP(DCPDPTX_REMOTE_PORT_ATC, atc) |
	       FIELD_PREP(DCPDPTX_REMOTE_PORT_DIE, die) |
	       DCPDPTX_REMOTE_PORT_CONNECTED;
}

int dptxport_validate_target(struct apple_epic_service *service, u32 word, u32 target)
{
	struct dcpdptx_connection_cmd cmd, resp;
	int ret;

	KUNIT_STATIC_STUB_REDIRECT(dptxport_validate_target, service, word, target);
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

int dptxport_connect_target(struct apple_epic_service *service, u32 word, u32 target)
{
	struct dcpdptx_connection_cmd cmd, resp;
	int ret;

	KUNIT_STATIC_STUB_REDIRECT(dptxport_connect_target, service, word, target);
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

static void dptx_invalidate_link(struct apple_epic_service *service, bool reset)
{
	struct dptx_port *dptx = service->cookie;

	guard(spinlock_irqsave)(&service->ep->dcp->link_lock);
	/* Rejecting a setting does not end a pending change sequence. */
	if (reset)
		dptx->changing_link = false;
	dptx->active_link = (struct dptx_link){};
	dptx_forget_idle_link(dptx);
}

void dptxport_reset_link(struct apple_epic_service *service)
{
	dptx_invalidate_link(service, true);
}

int dptxport_request_display(struct apple_epic_service *service)
{
	KUNIT_STATIC_STUB_REDIRECT(dptxport_request_display, service);
	dptxport_reset_link(service);
	return afk_service_call(service, 0, 6, NULL, 0, 16, NULL, 0, 16);
}

int dptxport_release_display(struct apple_epic_service *service)
{
	u16 group = dcp_rs_dptx_release_group(service->ep->dcp->chip_profile);

	KUNIT_STATIC_STUB_REDIRECT(dptxport_release_display, service);
	dptxport_reset_link(service);
	return afk_service_call(service, group, 7, NULL, 0, 16, NULL, 0, 16);
}

int dptxport_set_hpd(struct apple_epic_service *service, bool hpd)
{
	struct dcpdptx_hotplug_cmd cmd, resp;
	int ret;

	KUNIT_STATIC_STUB_REDIRECT(dptxport_set_hpd, service, hpd);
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

	KUNIT_STATIC_STUB_REDIRECT(dptxport_hpd_irq, service);
	return afk_service_call(service, 8, 9, cmd, sizeof(cmd), 16,
				reply, sizeof(reply), 16);
}

/* Opaque baseline ACK: bounded echo, with only the result word cleared. */
static int dptxport_reply_echo(const void *data, size_t data_size,
			      void *reply, size_t reply_size)
{
	memcpy(reply, data, min(reply_size, data_size));
	if (reply_size >= sizeof(__le32))
		memset(reply, 0, sizeof(__le32));
	return 0;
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
static bool dptx_tunnel_limit(struct apple_epic_service *service, struct dptx_link *limit,
			      u64 *claim)
{
	struct apple_dcp *dcp = service->ep->dcp;

	guard(spinlock_irqsave)(&dcp->link_lock);
	if (READ_ONCE(dcp->tunnel_service) != service)
		return false;

	*limit = dcp->tunnel_limit;
	if (claim)
		*claim = dcp->tunnel_cookie;
	return true;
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

	if (dptx_tunnel_limit(service, &limit, NULL)) {
		reply->retcode = cpu_to_le32(!limit.rate);
		reply->link_rate = cpu_to_le32(limit.rate);
		return 0;
	}

	reply->retcode = cpu_to_le32(0);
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

	if (dptx_tunnel_limit(service, &limit, NULL)) {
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

static void dptx_check_stream(struct apple_epic_service *service)
{
	struct apple_dcp *dcp = service->ep->dcp;

	lockdep_assert_held(&dcp->link_lock);
	if (READ_ONCE(dcp->tunnel_service) == service &&
	    READ_ONCE(dcp->tunnel_port) == service->cookie)
		dcp_tunnel_link_changed(dcp);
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
	union phy_configure_opts opts = dptx->phy_ops;
	bool configured_lanes = false;
	bool clock_closed = false;
	u64 claim = 0;
	bool tunnel;
	int ret = 0;
	int retcode = 0;

	if (reply_size < sizeof(*reply) || data_size < sizeof(*request)) {
		dptx_invalidate_link(service, false);
		return -1;
	}

	u64 lane_count = le64_to_cpu(request->lane_count);
	tunnel = dptx_tunnel_limit(service, &limit, &claim);

	if (dptx->lane_count < lane_count)
		dev_err(dcp->dev, "set_active_lane_count: unexpected lane "
			"count:%llu phy: %d\n", lane_count, dptx->lane_count);

	/* Check the current path even if the cached lane count is higher. */
	if ((dcp_typec_assigned(dcp) && lane_count > dptx->lane_count) ||
	    (tunnel && lane_count > limit.lanes)) {
		retcode = 1;
		lane_count = 0;
		goto reply;
	}

	switch (lane_count) {
	case 0 ... 2:
	case 4:
		opts.dp.lanes = lane_count;
		// Use dptx phy index > 3 as indication for dptx-phy or
		// lpdptx-phy and configure the number of lanes for those
		opts.dp.set_lanes = (dcp->dptx_phy > 3);
		break;
	default:
		dev_err(dcp->dev, "set_active_lane_count: invalid lane count:%llu\n", lane_count);
		retcode = 1;
		lane_count = 0;
		break;
	}

	if (retcode)
		goto reply;

	if (tunnel) {
		ret = lane_count ? dptxep_tunnel_clock_valid(service, claim, 0) :
				   dptxep_tunnel_clock_prepare(service, claim);
		if (ret) {
			/* Teardown may ask for zero lanes after closing the source. */
			clock_closed = !lane_count && ret == -ESHUTDOWN;
			retcode = clock_closed ? 0 : 1;
			lane_count = 0;
			ret = 0;
			goto reply;
		}
	}

	if (opts.dp.set_lanes) {
		if (!tunnel && dptx->atcphy && !dptx_skip_phy(service)) {
			ret = phy_configure(dptx->atcphy, &opts);
			if (ret) {
				dev_warn(service->ep->dcp->dev,
					 "DPTXPort: PHY lane count %llu failed: %d\n",
					 lane_count, ret);
				opts.dp.set_lanes = 0;
				retcode = 1;
				lane_count = 0;
				ret = 0;
				goto reply;
			}
		}
		opts.dp.set_lanes = 0;
		configured_lanes = true;
	}

reply:
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (tunnel && !dptxep_tunnel_clock_current(service, claim)) {
			retcode = clock_closed ? 0 : 1;
			lane_count = 0;
		} else {
			if (!retcode) {
				dptx->phy_ops = opts;
				if (configured_lanes)
					dptx->lane_count = lane_count;
			}
			if (retcode || lane_count || !dptx->idle_pending)
				dptx_forget_idle_link(dptx);
			dptx->active_link.lanes = lane_count;
			dptx_check_stream(service);
		}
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
	 * while the tunnel and sink remain present. A lost mode can leave
	 * DRM active while firmware idles the link awaiting a modeset retry.
	 * Save the accepted pair only across a single change to zero lanes and zero rate.
	 */
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		dptx->changing_link = true;
		if (READ_ONCE(dcp->tunnel_service) == service && dcp_tunnel_active(dcp) &&
		    READ_ONCE(dcp->tunnel_port) == dptx &&
		    (!dcp->crtc_active || !dcp->valid_mode) &&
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
		dptx->changing_link = false;
		dptx_check_stream(service);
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
	u64 claim = 0;
	bool tunnel;
	int ret;

	if (reply_size < sizeof(*reply) || data_size < sizeof(*request)) {
		dptx_invalidate_link(service, false);
		return -EINVAL;
	}

	link_rate = le32_to_cpu(request->link_rate);
	tunnel = dptx_tunnel_limit(service, &limit, &claim);
	trace_dptxport_call_set_link_rate(dptx, link_rate);

	if (link_rate && !dptx_8b10b_rate(link_rate)) {
		dev_err(service->ep->dcp->dev,
			"DPTXPort: Unsupported link rate 0x%x requested\n",
			link_rate);
		goto reject;
	}
	if (tunnel && link_rate > limit.rate)
		goto reject;

	if (tunnel && link_rate && dptxep_tunnel_clock_valid(service, claim, link_rate))
		goto reject;

	/* Legacy DP link rate codes are in units of 270 Mb/s. */
	opts.dp.link_rate = link_rate * 270;
	opts.dp.set_rate = 1;
	if (!tunnel && dptx->atcphy && !dptx_skip_phy(service)) {
		ret = phy_configure(dptx->atcphy, &opts);
		if (ret) {
			dev_warn(service->ep->dcp->dev,
				 "DPTXPort: PHY link rate %u failed: %d\n",
				 opts.dp.link_rate, ret);
			goto reject;
		}
	}

	/* A later lane change must not repeat the rate request. */
	scoped_guard(spinlock_irqsave, &service->ep->dcp->link_lock) {
		if (tunnel && !dptxep_tunnel_clock_current(service, claim))
			goto stale;
		dptx->phy_ops.dp.link_rate = opts.dp.link_rate;
		dptx->link_rate = link_rate;
		if (link_rate || !dptx->idle_pending)
			dptx_forget_idle_link(dptx);
		dptx->active_link.rate = link_rate;
		dptx_check_stream(service);
	}

	reply->retcode = cpu_to_le32(0);
	reply->link_rate = cpu_to_le32(link_rate);

	return 0;

reject:
	if (tunnel) {
		struct apple_dcp *dcp = service->ep->dcp;

		scoped_guard(spinlock_irqsave, &dcp->link_lock) {
			if (!dptxep_tunnel_clock_current(service, claim))
				goto stale;
			dptx->active_link = (struct dptx_link){};
			dptx_forget_idle_link(dptx);
			dptx_check_stream(service);
			if (!link_rate) {
				dptx->phy_ops.dp.link_rate = 0;
				dptx->link_rate = 0;
			}
		}
	} else {
		dptx_invalidate_link(service, false);
		/* Keep a zero-rate disconnect idempotent even if the PHY is off. */
		if (!link_rate) {
			dptx->phy_ops.dp.link_rate = 0;
			dptx->link_rate = 0;
		}
	}
stale:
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
	reply->supported = cpu_to_le32(dcp_typec_managed(service->ep->dcp));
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

	dptxport_reply_echo(data, data_size, reply, reply_size);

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

	dptxport_reply_echo(data, data_size, reply, reply_size);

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

#include "dptxep-tunnel-only.c"

VISIBLE_IF_KUNIT int dptxport_call_native(struct apple_epic_service *service, u16 group, u32 idx,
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
		return dptxport_reply_echo(data, data_size, reply, reply_size);
	}
}

VISIBLE_IF_KUNIT int dptxport_call(struct apple_epic_service *service, u16 group, u32 idx,
				 const void *data, size_t data_size,
				 void *reply, size_t reply_size)
{
	struct dptx_port *port = NULL;
	struct apple_dcp *dcp;
	int ret;

	if (!service || !service->ep || !service->ep->dcp)
		return -ESTALE;
	dcp = service->ep->dcp;
	if (!dptxport_tunnel_only(dcp))
		return dptxport_call_native(service, group, idx, data, data_size,
					   reply, reply_size);
	switch (dptxport_callback_begin(service, &port)) {
	case DPTX_DISPATCH_TUNNEL:
		return dptxport_tunnel_only_call(service, group, idx, data, data_size,
						reply, reply_size);
	case DPTX_DISPATCH_NATIVE:
		ret = dptxport_call_native(service, group, idx, data, data_size,
					   reply, reply_size);
		dptxport_callback_end(dcp, port);
		return ret;
	default:
		return -ESTALE;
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
		scoped_guard(spinlock_irqsave, &service->ep->dcp->link_lock) {
			struct apple_dcp *dcp = service->ep->dcp;
			struct dptx_port *port = &dcp->dptxport[unit];

			/* No live endpoint replacement or native return after borrowing. */
			if (port->enabled || port->service)
				return;
			for (int i = 0; i < ARRAY_SIZE(dcp->dptxport); i++)
				if (dcp->dptxport[i].tunnel_dispatch ||
				    dcp->dptxport[i].service == service)
					return;
			port->unit = unit;
			port->service = service;
			port->enabled = true;
			service->cookie = port;
		}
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

	return 0;
}
