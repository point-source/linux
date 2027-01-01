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
	bool idle_shutdown = false;
	int ret = 0, code = 0;

	if (size < 32 || reply_size < 32)
		return lanes ? -1 : -EINVAL;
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
		/* WILL_CHANGE saved the accepted pair for this power-down. */
		idle_shutdown = lanes && !value && port->changing_link &&
				port->idle_pending && dptx_link_valid(port->idle_link);
	}
	if (!code) {
		if (lanes && value)
			ret = dptxep_tunnel_clock_valid(service, claim, 0);
		else if (lanes && !idle_shutdown)
			ret = dptxep_tunnel_clock_prepare(service, claim);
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
		} else if (lanes) {
			port->active_link.lanes = 0;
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
	put_unaligned_le32(code, reply);
	if (lanes)
		put_unaligned_le64(code ? 0 : value, reply + 16);
	else
		put_unaligned_le32(code ? 0 : value, reply + 16);
	return 0;
}

static bool dptx_tunnel_cleanup(u32 idx)
{
	return idx == DPTX_APCALL_DEACTIVATE ||
	       idx == DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG ||
	       idx == DPTX_APCALL_DID_CHANGE_LINK_CONFIG;
}

static bool dptx_tunnel_withdraw_reply(u32 idx)
{
	return idx == DPTX_APCALL_SET_TILED_DISPLAY_HINTS ||
	       idx == DPTX_APCALL_INACTIVE_SINK_DETECTED ||
	       idx == DPTX_APCALL_DEVICE_NOT_RESPONDING;
}

/*
 * A captured host claim is rechecked for every cache read/publication. It is
 * not a wire epoch. Only pure baseline reply helpers are shared; generic PHY
 * and Neo hardware handlers are never reachable from this dispatcher.
 */
static noinline int dptxport_tunnel_only_call(struct apple_epic_service *service,
					      u16 group, u32 idx,
					      const void *data, size_t data_size,
					      void *reply, size_t reply_size)
{
	struct apple_dcp *dcp = service->ep->dcp;
	struct dptx_port *port = service->cookie;
	struct dptx_loss_watch *hint_watch = NULL;
	u64 claim, hint_cookie = 0;
	bool settle = false;
	int ret = 0;

	if (port != &dcp->dptxport[0] && port != &dcp->dptxport[1])
		return -ESTALE;
	if (group > 1 ||
	    (group == 1 && of_device_is_compatible(dcp->dev->of_node, "apple,t8140-dcpext")))
		return -ENOSYS;
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (service->cookie != port || port->service != service)
			return -ESTALE;
		if (!group)
			trace_dptxport_apcall(port, idx, data_size);
		if (!group && dptx_tunnel_withdraw_reply(idx)) {
			hint_watch = dcp->tunnel_watch;
			hint_cookie = dcp->tunnel_cookie;
		}
	}
	claim = dptxep_tunnel_callback_claim(service);
	dptxport_tunnel_call_captured(service, claim);

	if (group == 1) {
		guard(spinlock_irqsave)(&dcp->link_lock);
		if (!dptx_tunnel_call_current(service, port, claim))
			return -ESTALE;
		return dptxport_call_group1(idx, data, data_size, reply, reply_size);
	}

	if (idx == DPTX_APCALL_SET_LINK_RATE || idx == DPTX_APCALL_SET_ACTIVE_LANE_COUNT)
		return dptx_tunnel_set(service, port, claim,
				       idx == DPTX_APCALL_SET_ACTIVE_LANE_COUNT,
				       data, data_size, reply, reply_size);

	/* Cleanup may arrive after closing/unpublish, but cannot touch cache. */
	if (!claim && dptx_tunnel_cleanup(idx)) {
		memset(reply, 0, reply_size);
		return 0;
	}
	/* A source can disappear while a modeset still holds the HPD mutex. */
	if (!claim && idx == DPTX_APCALL_DEVICE_NOT_RESPONDING &&
	    !dptxep_tunnel_callback_closing(service, hint_watch, hint_cookie))
		return -ESTALE;

	/* A withdrawal ACK cannot acquire a clock claim or publish state. */
	if (!claim && dptx_tunnel_withdraw_reply(idx)) {
		guard(spinlock_irqsave)(&dcp->link_lock);
		if (service->cookie != port || port->service != service ||
		    port != &dcp->dptxport[0] || dcp->tunnel_service != service ||
		    !hint_watch || dcp->tunnel_watch != hint_watch ||
		    !hint_cookie || dcp->tunnel_cookie != hint_cookie ||
		    (READ_ONCE(dcp->tunnel_phase) != DCP_TUNNEL_WITHDRAW &&
		     !dptxep_tunnel_release_reply_current(service, hint_watch, hint_cookie)))
			return -ESTALE;
		return dptxport_reply_echo(data, data_size, reply, reply_size);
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
			if (reply_size < 32) {
				ret = -EINVAL;
				break;
			}
			if (idx == DPTX_APCALL_GET_MAX_LINK_RATE) {
				put_unaligned_le32(!dcp->tunnel_limit.rate, reply);
				put_unaligned_le32(dcp->tunnel_limit.rate, reply + 16);
			} else if (idx == DPTX_APCALL_GET_LINK_RATE) {
				put_unaligned_le32(0, reply);
				put_unaligned_le32(port->link_rate, reply + 16);
			} else if (idx == DPTX_APCALL_GET_MAX_LANE_COUNT) {
				port->lane_count = dcp->tunnel_limit.lanes;
				put_unaligned_le32(!port->lane_count, reply);
				put_unaligned_le64(port->lane_count, reply + 16);
			}
			break;
		case DPTX_APCALL_GET_SUPPORTS_HPD:
			ret = dptxport_call_get_supports_hpd(service, reply, reply_size);
			break;
		case DPTX_APCALL_GET_SUPPORTS_DOWN_SPREAD:
			ret = dptxport_call_get_supports_downspread(service, reply, reply_size);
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
			ret = dptxport_call_get_max_drive_settings(service, reply, reply_size);
			break;
		case DPTX_APCALL_GET_DRIVE_SETTINGS:
		case DPTX_APCALL_SET_DRIVE_SETTINGS:
			if (data_size < sizeof(struct dptxport_apcall_drive_settings) ||
			    reply_size < sizeof(struct dptxport_apcall_drive_settings)) {
				ret = -EINVAL;
				break;
			}
			memcpy(reply, data, sizeof(struct dptxport_apcall_drive_settings));
			if (idx == DPTX_APCALL_SET_DRIVE_SETTINGS) {
				port->drive_settings[0] = get_unaligned_le32(data + 32);
				port->drive_settings[1] = get_unaligned_le32(data + 40);
				put_unaligned_le32(0, reply);
			} else {
				memset(reply + sizeof(struct dptxport_apcall_drive_settings), 0,
				       reply_size - sizeof(struct dptxport_apcall_drive_settings));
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
		default:
			ret = dptxport_reply_echo(data, data_size, reply, reply_size);
			break;
		}
	}
out:
	if (!ret && settle)
		usleep_range(10000, 10100);
	return ret;
}
