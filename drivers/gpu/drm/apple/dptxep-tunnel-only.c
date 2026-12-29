// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Private clock-placement control. Never dispatch a generic PHY operation. */

static bool dptx_tunnel_call_current(struct apple_epic_service *service,
				     struct dptx_port *port, u64 claim)
{
	struct apple_dcp *dcp = service->ep->dcp;

	lockdep_assert_held(&dcp->link_lock);
	return claim && service->cookie == port && port->service == service &&
	       dptxep_tunnel_clock_current(service, claim);
}

VISIBLE_IF_KUNIT noinline void
dptxport_tunnel_call_captured(struct apple_epic_service *service, u64 claim)
{
	KUNIT_STATIC_STUB_REDIRECT(dptxport_tunnel_call_captured, service, claim);
	/* Retain the exact typed capture boundary in this private image. */
	asm volatile("" : : "r"(service), "r"(claim) : "memory");
}

static int dptx_tunnel_set(struct apple_epic_service *service,
			   struct dptx_port *port, u64 claim, bool lanes,
			 const void *data, size_t size, void *reply, size_t reply_size)
{
	struct apple_dcp *dcp = service->ep->dcp;
	union phy_configure_opts opts;
	u64 value;
	int ret = 0, code = 0;

	if (size < 32 || reply_size < 32)
		return -EINVAL;
	value = lanes ? get_unaligned_le64(data + 16) : get_unaligned_le32(data + 16);
	if (lanes ? (value != 0 && value != 1 && value != 2 && value != 4) :
		    (value && !dptx_8b10b_rate(value)))
		code = 1;
	if (!claim) {
		/* Unpublished or closing cleanup is a logical ACK, not a new owner. */
		code = !!value;
		goto response;
	}
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (!dptx_tunnel_call_current(service, port, claim)) {
			code = !!value;
			goto response;
		}
		if (lanes ? value > dcp->tunnel_limit.lanes : value > dcp->tunnel_limit.rate)
			code = 1;
		opts = port->phy_ops;
	}
	if (!code) {
		if (lanes)
			ret = value ? dptxep_tunnel_clock_valid(service, claim, 0) :
				      dptxep_tunnel_clock_prepare(service, claim);
		else if (value)
			ret = dptxep_tunnel_clock_valid(service, claim, value);
		code = !!ret;
	}
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (!dptx_tunnel_call_current(service, port, claim)) {
			code = !!value;
			goto response;
		}
		if (!code) {
			if (lanes) {
				opts.dp.lanes = value;
				opts.dp.set_lanes = 0;
				port->phy_ops = opts;
				if (dcp->dptx_phy > 3)
					port->lane_count = value;
				port->active_link.lanes = value;
			} else {
				port->phy_ops.dp.link_rate = value * 270;
				port->link_rate = value;
				port->active_link.rate = value;
			}
		} else {
			port->active_link = (struct dptx_link){};
		}
		if (code || value || !port->idle_pending)
			dptx_forget_idle_link(port);
		dptx_check_stream(service);
		if (!code && lanes && value)
			complete(&port->linkcfg_completion);
	}
response:
	memset(reply, 0, reply_size);
	put_unaligned_le32(code, reply);
	if (!code) {
		if (lanes)
			put_unaligned_le64(value, reply + 16);
		else
			put_unaligned_le32(value, reply + 16);
	}
	return 0;
}

static bool dptx_tunnel_cleanup(u32 idx)
{
	return idx == DPTX_APCALL_DEACTIVATE ||
	       idx == DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG ||
	       idx == DPTX_APCALL_DID_CHANGE_LINK_CONFIG;
}

/*
 * A captured host claim is rechecked for every cache read/publication. It is
 * not a wire epoch. No legacy/Neo callback is reachable from this dispatcher.
 */
static noinline int dptxport_tunnel_only_call(struct apple_epic_service *service,
					      u16 group, u32 idx,
					    const void *data, size_t data_size,
					    void *reply, size_t reply_size)
{
	struct apple_dcp *dcp = service->ep->dcp;
	struct dptx_port *port = service->cookie;
	u64 claim;
	bool settle = false;
	int ret = 0;

	if (port != &dcp->dptxport[0] && port != &dcp->dptxport[1])
		return -ESTALE;
	if (group)
		return -ENOSYS;
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (service->cookie != port || port->service != service)
			return -ESTALE;
		trace_dptxport_apcall(port, idx, data_size);
	}
	claim = dptxep_tunnel_callback_claim(service);
	dptxport_tunnel_call_captured(service, claim);

	if (idx == DPTX_APCALL_SET_LINK_RATE || idx == DPTX_APCALL_SET_ACTIVE_LANE_COUNT)
		return dptx_tunnel_set(service, port, claim,
				       idx == DPTX_APCALL_SET_ACTIVE_LANE_COUNT,
				       data, data_size, reply, reply_size);

	/* Cleanup may arrive after closing/unpublish, but cannot touch cache. */
	if (!claim && dptx_tunnel_cleanup(idx)) {
		memset(reply, 0, reply_size);
		return 0;
	}
	if (!claim)
		return -ESTALE;

	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (!dptx_tunnel_call_current(service, port, claim)) {
			ret = dptx_tunnel_cleanup(idx) ? 0 : -ESTALE;
			if (!ret)
				memset(reply, 0, reply_size);
			goto out;
		}
		switch (idx) {
		case DPTX_APCALL_GET_MAX_LINK_RATE:
		case DPTX_APCALL_GET_LINK_RATE:
		case DPTX_APCALL_GET_MAX_LANE_COUNT:
		case DPTX_APCALL_GET_SUPPORTS_HPD:
		case DPTX_APCALL_GET_SUPPORTS_DOWN_SPREAD:
			if (reply_size < 32) {
				ret = -EINVAL;
				break;
			}
			memset(reply, 0, reply_size);
			if (idx == DPTX_APCALL_GET_MAX_LINK_RATE) {
				put_unaligned_le32(!dcp->tunnel_limit.rate, reply);
				put_unaligned_le32(dcp->tunnel_limit.rate, reply + 16);
			} else if (idx == DPTX_APCALL_GET_LINK_RATE) {
				put_unaligned_le32(port->link_rate, reply + 16);
			} else if (idx == DPTX_APCALL_GET_MAX_LANE_COUNT) {
				port->lane_count = dcp->tunnel_limit.lanes;
				put_unaligned_le32(!port->lane_count, reply);
				put_unaligned_le64(port->lane_count, reply + 16);
			} else if (idx == DPTX_APCALL_GET_SUPPORTS_HPD) {
				put_unaligned_le32(dcp_typec_managed(dcp), reply + 16);
			}
			break;
		case DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG:
			port->changing_link = true;
			if (dcp_tunnel_active(dcp) && dcp->tunnel_port == port &&
			    (!dcp->crtc_active || !dcp->valid_mode) &&
			    dcp->connector && READ_ONCE(dcp->connector->connected) &&
			    port->active_link.rate && port->active_link.lanes &&
			    !port->idle_pending) {
				port->idle_link = port->active_link;
				port->idle_pending = true;
			} else {
				dptx_forget_idle_link(port);
			}
			port->phy_ops.dp.set_lanes = 0;
			port->phy_ops.dp.set_rate = 0;
			port->phy_ops.dp.set_voltages = 0;
			port->neo_drive_valid = false;
			break;
		case DPTX_APCALL_DID_CHANGE_LINK_CONFIG:
			if (port->idle_pending && !port->active_link.lanes &&
			    !port->active_link.rate)
				port->idle_pending = false;
			else
				dptx_forget_idle_link(port);
			port->changing_link = false;
			dptx_check_stream(service);
			settle = true;
			break;
		case DPTX_APCALL_GET_MAX_DRIVE_SETTINGS:
			if (reply_size < sizeof(struct dptxport_apcall_max_drive_settings)) {
				ret = -EINVAL;
				break;
			}
			memset(reply, 0, reply_size);
			put_unaligned_le32(3, reply + 16);
			put_unaligned_le32(3, reply + 20);
			break;
		case DPTX_APCALL_GET_DRIVE_SETTINGS:
		case DPTX_APCALL_SET_DRIVE_SETTINGS:
			if (data_size < sizeof(struct dptxport_apcall_drive_settings) ||
			    reply_size < sizeof(struct dptxport_apcall_drive_settings)) {
				ret = -EINVAL;
				break;
			}
			memcpy(reply, data, sizeof(struct dptxport_apcall_drive_settings));
			memset(reply + sizeof(struct dptxport_apcall_drive_settings), 0,
			       reply_size - sizeof(struct dptxport_apcall_drive_settings));
			if (idx == DPTX_APCALL_SET_DRIVE_SETTINGS) {
				port->drive_settings[0] = get_unaligned_le32(data + 32);
				port->drive_settings[1] = get_unaligned_le32(data + 40);
				put_unaligned_le32(0, reply);
			} else {
				put_unaligned_le32(port->lane_count, reply);
				put_unaligned_le32(port->drive_settings[0], reply + 32);
				put_unaligned_le32(0, reply + 36);
				put_unaligned_le32(port->drive_settings[1], reply + 40);
			}
			break;
		case DPTX_APCALL_DEACTIVATE:
			port->changing_link = false;
			port->active_link = (struct dptx_link){};
			dptx_forget_idle_link(port);
			fallthrough;
		case DPTX_APCALL_ACTIVATE:
		case DPTX_APCALL_GET_DOWN_SPREAD:
		case DPTX_APCALL_SET_DOWN_SPREAD:
			memset(reply, 0, reply_size);
			memcpy(reply, data, min(data_size, reply_size));
			if (reply_size >= sizeof(__le32))
				put_unaligned_le32(0, reply);
			break;
		default:
			ret = -ENOSYS;
			break;
		}
	}
out:
	if (!ret && settle)
		usleep_range(10000, 10100);
	return ret;
}
