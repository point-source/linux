// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* USB4 DisplayPort source ownership for the Apple display controller. */

#include <dt-bindings/phy/phy.h>
#include <kunit/visibility.h>
#include <kunit/static_stub.h>
#include <linux/bitfield.h>
#include <linux/device.h>
#include <linux/gpio/consumer.h>
#include <linux/kref.h>
#include <linux/mux/apple-display-crossbar.h>
#include <linux/mux/consumer.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/soc/apple/dp-graph.h>
#include <linux/thunderbolt.h>
#include <linux/workqueue.h>

#include "afk.h"
#include "dcp.h"
#include "dptxep.h"
#include "retirement.h"

static void dptx_clock_close(struct apple_dcp *dcp);

/* Deselect releases the mux lock even on error. Never repeat it. */
int dptxep_release_route(struct apple_dcp *dcp)
{
	struct mux_control *mux = dcp->tunnel_mux;
	int ret;

	KUNIT_STATIC_STUB_REDIRECT(dptxep_release_route, dcp);
	lockdep_assert_held(&dcp->hpd_mutex);
	dptx_clock_close(dcp);
	if (IS_ERR_OR_NULL(mux))
		return PTR_ERR_OR_ZERO(mux);

	scoped_guard(spinlock_irqsave, &dcp->link_lock)
		dcp->tunnel_limit = (struct dptx_link){};
	ret = mux_control_deselect(mux);
	mux_control_put(mux);
	dcp->tunnel_mux = ret ? ERR_PTR(ret) : NULL;
	return ret;
}

/* Caller holds the lifecycle and HPD locks and has checked its subscription. */
VISIBLE_IF_KUNIT int __maybe_unused
dptxep_tunnel_hpd_irq(struct apple_dcp *dcp, u64 claim, struct apple_epic_service *service)
{
	lockdep_assert_held(&dcp->hpd_mutex);
	if (!claim || claim != dcp->tunnel_cookie || dcp->tunnel_retiring ||
	    !service || service != dcp->tunnel_service || service != dcp->dptxport[0].service ||
	    service->cookie != &dcp->dptxport[0] || !service->enabled || service->torndown ||
	    !dcp->dptxport[0].enabled || !dcp->active || dcp->unbinding || dcp->crashed ||
	    dcp->hdmi_phy_active || dcp->xbar_selected || dptxport_phy_bypassed() ||
	    dcp_lifecycle_sleeping() || dcp_retirement_is_retired(dcp) ||
	    dcp_retirement_failed(dcp) || dcp->tunnel_phase != DCP_TUNNEL_WITHDRAW ||
	    !dcp_tunnel_active(dcp))
		return -ESTALE;

	/* Status requests can precede the first valid mode or follow a lost mode. */
	return dptxport_hpd_irq(service);
}

#if IS_REACHABLE(CONFIG_USB4) && IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
static void dptx_set_tunnel_hpd(struct apple_dcp *dcp, bool on)
{
	lockdep_assert_held(&dcp->hpd_mutex);

	guard(spinlock_irqsave)(&dcp->link_lock);
	if (!on) {
		dcp->tunnel_stream = (struct dptx_stream){};
		dcp->tunnel_probe = (struct dptx_probe){};
	}
	WRITE_ONCE(dcp->tunnel_hpd, on ? DCP_TUNNEL_HPD_ASSERTED : DCP_TUNNEL_HPD_OFF);
	if (on)
		dcp_tunnel_link_changed(dcp);
}

struct dptx_loss_watch {
	struct kref ref;
	/* Drain provider work before route close. */
	struct mutex clock_mutex;
	struct work_struct work;
	struct work_struct irq;
	struct apple_dcp *dcp;
	struct apple_epic_service *service;
	u64 source;
	u64 claim;
	bool attempted;
	int result;
	/* Written with hpd_mutex + link_lock; callbacks read with link_lock. */
	bool display_release_attempted;
	int display_release_result;
	/* Protected by link_lock; identity fields above are immutable. */
	bool clock_closing;
	bool clock_on_callback;
	bool clock_ready;
	u8 clock_rate;
};

static void dptx_watch_free(struct kref *ref)
{
	struct dptx_loss_watch *watch = container_of(ref, struct dptx_loss_watch, ref);

	KUNIT_STATIC_STUB_REDIRECT(dptx_watch_free, ref);
	kfree(watch);
}

static void dptx_clock_closing(struct dptx_loss_watch *watch)
{
	KUNIT_STATIC_STUB_REDIRECT(dptx_clock_closing, watch);
}

/* Provider callbacks need neither lifecycle nor HPD locks while being drained. */
static void dptx_clock_close(struct apple_dcp *dcp)
{
	struct dptx_loss_watch *watch;

	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		watch = dcp->tunnel_watch;
		if (!watch)
			return;
		watch->clock_closing = true;
		kref_get(&watch->ref);
	}
	dptx_clock_closing(watch);
	/* No accepted clock operation may outlive route deselection. */
	mutex_lock(&watch->clock_mutex);
	mutex_unlock(&watch->clock_mutex);
	kref_put(&watch->ref, dptx_watch_free);
}

/* Cleanup may still own a closing watch; readiness is checked separately. */
static bool dptx_attempt_owned(struct apple_dcp *dcp,
			       struct apple_epic_service *service, u64 claim)
{
	guard(spinlock_irqsave)(&dcp->link_lock);
	return claim && service && dcp->tunnel_cookie == claim &&
	       dcp->tunnel_service == service && dcp->dptxport[0].service == service &&
	       service->cookie == &dcp->dptxport[0];
}

static bool dptx_clock_owned(struct apple_epic_service *service, u64 claim)
{
	struct apple_dcp *dcp = service->ep->dcp;
	struct dptx_loss_watch *watch = dcp->tunnel_watch;

	lockdep_assert_held(&dcp->link_lock);
	return claim && watch && watch->claim == claim && dcp->tunnel_cookie == claim &&
	       dcp->tunnel_service == service && watch->service == service &&
	       dcp->dptxport[0].service == service && service->cookie == &dcp->dptxport[0];
}

bool dptxep_tunnel_clock_current(struct apple_epic_service *service, u64 claim)
{
	struct apple_dcp *dcp = service->ep->dcp;

	KUNIT_STATIC_STUB_REDIRECT(dptxep_tunnel_clock_current, service, claim);
	lockdep_assert_held(&dcp->link_lock);
	return dptx_clock_owned(service, claim) && !dcp->tunnel_watch->clock_closing &&
	       service->enabled && !service->torndown && dcp->dptxport[0].enabled &&
	       READ_ONCE(dcp->active) && !READ_ONCE(dcp->unbinding) &&
	       !READ_ONCE(dcp->crashed) && !IS_ERR_OR_NULL(READ_ONCE(dcp->tunnel_mux));
}

static int dptx_clock_status(struct apple_epic_service *service, u64 claim)
{
	struct apple_dcp *dcp = service->ep->dcp;

	lockdep_assert_held(&dcp->link_lock);
	if (!dptx_clock_owned(service, claim))
		return -ESTALE;
	if (dcp->tunnel_watch->clock_closing)
		return -ESHUTDOWN;
	return dptxep_tunnel_clock_current(service, claim) ? 0 : -ESTALE;
}

static struct dptx_loss_watch *dptx_clock_watch_get(struct apple_epic_service *service,
						    u64 claim)
{
	struct apple_dcp *dcp = service->ep->dcp;
	struct dptx_loss_watch *watch;

	guard(spinlock_irqsave)(&dcp->link_lock);
	if (!dptx_clock_owned(service, claim))
		return NULL;
	watch = dcp->tunnel_watch;
	kref_get(&watch->ref);
	return watch;
}

/* A host-current subscription snapshot, not a firmware message epoch. */
noinline u64 dptxep_tunnel_callback_claim(struct apple_epic_service *service)
{
	struct apple_dcp *dcp = service->ep->dcp;
	struct dptx_loss_watch *watch;
	u64 claim;

	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		claim = dcp->tunnel_cookie;
		if (!dptxep_tunnel_clock_current(service, claim))
			return 0;
		watch = dcp->tunnel_watch;
		kref_get(&watch->ref);
	}
	if (!tb_dp_source_is_current(watch->source, &watch->work))
		claim = 0;
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (dcp->tunnel_watch != watch ||
		    !dptxep_tunnel_clock_current(service, claim))
			claim = 0;
	}
	kref_put(&watch->ref, dptx_watch_free);
	return claim;
}

/* Only the exact still-owned established release may ACK closing hints. */
bool dptxep_tunnel_release_reply_current(struct apple_epic_service *service,
				       const struct dptx_loss_watch *expected, u64 claim)
{
	struct apple_dcp *dcp = service->ep->dcp;

	lockdep_assert_held(&dcp->link_lock);
	return expected && dcp->tunnel_watch == expected &&
	       dptx_clock_owned(service, claim) &&
	       READ_ONCE(dcp->tunnel_phase) == DCP_TUNNEL_DRAINING &&
	       READ_ONCE(dcp->tunnel_retiring) == claim && expected->clock_closing &&
	       expected->display_release_attempted &&
	       expected->display_release_result == -EINPROGRESS &&
	       READ_ONCE(service->enabled) && !READ_ONCE(service->torndown) &&
	       READ_ONCE(dcp->dptxport[0].enabled) && READ_ONCE(dcp->active) &&
	       !READ_ONCE(dcp->unbinding) && !READ_ONCE(dcp->crashed) &&
	       !IS_ERR_OR_NULL(READ_ONCE(dcp->tunnel_mux));
}

/*
 * WITHDRAW also names a live, withdrawable route. Require actual closing or
 * source retirement before accepting its informational error notification.
 * The loss worker may still be waiting for a modeset to release HPD.
 */
bool dptxep_tunnel_callback_closing(struct apple_epic_service *service,
				     const struct dptx_loss_watch *expected, u64 claim)
{
	struct apple_dcp *dcp = service->ep->dcp;
	struct dptx_loss_watch *watch;
	bool closing;

	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (!expected || dcp->tunnel_watch != expected ||
		    !dptx_clock_owned(service, claim) ||
		    (READ_ONCE(dcp->tunnel_phase) != DCP_TUNNEL_WITHDRAW &&
		     !dptxep_tunnel_release_reply_current(service, expected, claim)))
			return false;
		watch = dcp->tunnel_watch;
		kref_get(&watch->ref);
		closing = watch->clock_closing;
	}
	/* Never nest the provider's source lock inside the display link lock. */
	if (!closing)
		closing = !tb_dp_source_is_current(watch->source, &watch->work);
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		closing = closing && dcp->tunnel_watch == watch &&
			  dptx_clock_owned(service, claim) &&
			  (READ_ONCE(dcp->tunnel_phase) == DCP_TUNNEL_WITHDRAW ||
			   dptxep_tunnel_release_reply_current(service, watch, claim));
	}
	kref_put(&watch->ref, dptx_watch_free);
	return closing;
}

/* AFK can call while requestDisplay holds the lifecycle and HPD mutexes. */
int dptxep_tunnel_clock_prepare(struct apple_epic_service *service, u64 claim)
{
	struct apple_dcp *dcp = service->ep->dcp;
	struct dptx_loss_watch *watch;
	int ret;

	KUNIT_STATIC_STUB_REDIRECT(dptxep_tunnel_clock_prepare, service, claim);
	watch = dptx_clock_watch_get(service, claim);
	if (!watch)
		return -ESTALE;
	mutex_lock(&watch->clock_mutex);
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		ret = dptx_clock_status(service, claim);
		if (ret)
			goto unlock;
	}
	if (watch->clock_on_callback) {
		ret = tb_dp_source_clock(watch->source, &watch->work);
		/* Source retirement can precede its loss work obtaining HPD. */
		if (!ret && !tb_dp_source_is_current(watch->source, &watch->work))
			ret = -ESTALE;
	} else {
		ret = tb_dp_source_is_current(watch->source, &watch->work) ? 0 : -ESTALE;
	}

	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		int status = dptx_clock_status(service, claim);

		if (status)
			ret = status;
		else
			watch->clock_ready = !ret;
	}
unlock:
	mutex_unlock(&watch->clock_mutex);
	kref_put(&watch->ref, dptx_watch_free);
	return ret;
}

int dptxep_tunnel_clock_valid(struct apple_epic_service *service, u64 claim, u32 rate)
{
	struct apple_dcp *dcp = service->ep->dcp;
	struct dptx_loss_watch *watch;
	int ret = 0;

	KUNIT_STATIC_STUB_REDIRECT(dptxep_tunnel_clock_valid, service, claim, rate);
	watch = dptx_clock_watch_get(service, claim);
	if (!watch)
		return -ESTALE;
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (!dptxep_tunnel_clock_current(service, claim))
			ret = -ESTALE;
		else if (!watch->clock_ready)
			ret = -EAGAIN;
		else if (watch->clock_on_callback && rate && rate != watch->clock_rate)
			ret = -EOPNOTSUPP;
	}
	if (!ret && !tb_dp_source_is_current(watch->source, &watch->work))
		ret = -ESTALE;
	kref_put(&watch->ref, dptx_watch_free);
	return ret;
}

static int dptx_tunnel_hpd(struct apple_dcp *dcp, struct apple_epic_service *service,
			   bool on, u64 claim)
{
	int ret;

	lockdep_assert_held(&dcp->hpd_mutex);
	if (!dptx_attempt_owned(dcp, service, claim))
		return -ESTALE;
	if (dcp->tunnel_phase != (on ? DCP_TUNNEL_REQUESTED : DCP_TUNNEL_WITHDRAW))
		return -EINVAL;
	if (!on)
		dptx_set_tunnel_hpd(dcp, false);

	/* TimingElements may arrive before the HPD call returns. */
	if (on)
		dcp_tunnel_reset_modes(dcp, service->cookie);
	ret = dptxport_set_hpd(service, on);
	if (!dptx_attempt_owned(dcp, service, claim))
		return -ESTALE;
	if (ret || !on)
		dptxport_reset_link(service);
	if (ret && on)
		dcp_tunnel_reset_modes(dcp, NULL);
	/* Even a failed assertion needs a confirmed low before reuse. */
	dcp->tunnel_phase = on || ret ? DCP_TUNNEL_WITHDRAW : DCP_TUNNEL_DRAINING;
	if (!ret && on)
		dptx_set_tunnel_hpd(dcp, true);
	dev_dbg(dcp->dev, "DP tunnel setHPD(%d) returned %d\n", on, ret);
	return ret;
}

/* Caller holds the lifecycle and HPD locks, in that order. */
static bool dptx_tunnel_ready(struct apple_dcp *dcp)
{
	lockdep_assert_held(&dcp->hpd_mutex);
	return dcp->dptxport[0].enabled && dcp->active && !dcp->unbinding &&
	       !dcp->crashed && !dcp_lifecycle_sleeping() && !dcp_retirement_is_retired(dcp) &&
	       !dcp_retirement_failed(dcp) && !dptxport_phy_bypassed() &&
	       dcp->hdmi_hpd && !dcp->hdmi_phy_active && !dcp->xbar_selected;
}

static bool dptx_tunnel_can_start(struct apple_dcp *dcp)
{
	KUNIT_STATIC_STUB_REDIRECT(dptx_tunnel_can_start, dcp);
	return dptx_tunnel_ready(dcp) && gpiod_get_value_cansleep(dcp->hdmi_hpd) == 0;
}

/* Keep the old route owned until this one display-release attempt succeeds. */
static int dptx_release_display_once(struct apple_dcp *dcp,
				     struct apple_epic_service *service, u64 claim)
{
	struct dptx_loss_watch *watch = dcp->tunnel_watch;
	int ret;

	lockdep_assert_held(&dcp->hpd_mutex);
	if (!watch || !dptx_attempt_owned(dcp, service, claim) ||
	    watch->claim != claim || watch->service != service)
		return -ESTALE;
	if (!watch->clock_closing)
		return -EBUSY;
	if (watch->display_release_attempted)
		return watch->display_release_result;

	/* Publish before the RPC: even an error may have reached firmware. */
	kref_get(&watch->ref);
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		watch->display_release_attempted = true;
		watch->display_release_result = -EINPROGRESS;
	}
	ret = dptxport_release_display(service);
	if (!dptx_attempt_owned(dcp, service, claim) || dcp->tunnel_watch != watch)
		ret = -ESTALE;
	scoped_guard(spinlock_irqsave, &dcp->link_lock)
		watch->display_release_result = ret;
	kref_put(&watch->ref, dptx_watch_free);
	return ret;
}

/* Failed activation and source loss can both request withdrawal. */
static int dptx_tunnel_withdraw(struct apple_dcp *dcp, struct apple_epic_service *service)
{
	struct dptx_loss_watch *watch = dcp->tunnel_watch;
	u64 claim = dcp->tunnel_cookie;
	int ret;

	lockdep_assert_held(&dcp->hpd_mutex);
	if (!watch)
		return -EINVAL;
	if (!dptx_attempt_owned(dcp, service, claim) || watch->claim != claim ||
	    watch->service != service)
		return -ESTALE;
	if (watch->attempted)
		return watch->result;

	/* A new HDMI sink cannot prevent withdrawal of the selected old route. */
	if (!dptx_tunnel_ready(dcp) || IS_ERR_OR_NULL(dcp->tunnel_mux) ||
	    dcp->dptxport[0].connected)
		return -ENODEV;

	/* Retain the original watch across the release/HPD firmware boundary. */
	kref_get(&watch->ref);
	dptx_clock_close(dcp);
	if (dcp->tunnel_phase == DCP_TUNNEL_REQUESTED && !dcp->tunnel_port) {
		/* The request completed but HPD was never asserted. */
		ret = dptx_release_display_once(dcp, service, claim);
		if (!dptx_attempt_owned(dcp, service, claim) || dcp->tunnel_watch != watch) {
			ret = -ESTALE;
			goto out;
		}
		if (!ret)
			dcp->tunnel_phase = DCP_TUNNEL_DRAINING;
	} else if (dcp->tunnel_phase == DCP_TUNNEL_WITHDRAW &&
		   (!dcp->tunnel_port || dcp->tunnel_port == service->cookie)) {
		ret = dptx_tunnel_hpd(dcp, service, false, claim);
	} else {
		ret = -EINVAL;
		goto out;
	}
	if (!dptx_attempt_owned(dcp, service, claim) || dcp->tunnel_watch != watch) {
		ret = -ESTALE;
		goto out;
	}
	watch->attempted = true;
	watch->result = ret;
	if (!ret) {
		/* A connected callback need not have a matching low on failure. */
		WRITE_ONCE(dcp->tunnel_retiring, watch->claim);
		dcp_tunnel_disconnected(dcp);
	}
out:
	kref_put(&watch->ref, dptx_watch_free);
	return ret;
}

/* Use the same named PHY as native DP, without requiring a bound provider. */
static struct device_node *dptx_tunnel_phy(struct device_node *np)
{
	struct of_phandle_args phy;
	const struct property *prop;
	const char *name;
	int count, i = 0, index = -1;

	count = of_property_count_strings(np, "phy-names");
	if (count <= 0 || count != of_count_phandle_with_args(np, "phys", "#phy-cells"))
		return NULL;

	of_property_for_each_string(np, "phy-names", prop, name) {
		if (!strcmp(name, "dp-phy")) {
			if (index >= 0)
				return NULL;
			index = i;
		}
		i++;
	}
	if (index < 0 || of_parse_phandle_with_args(np, "phys", "#phy-cells", index, &phy))
		return NULL;

	/* The same CIO4 provider also exposes USB2 and USB3. */
	if (phy.args_count == 1 && phy.args[0] == PHY_TYPE_DP)
		return phy.np;

	of_node_put(phy.np);
	return NULL;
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
	direct = apple_dp_graph_peer(connector, 3, 0);
	if (!of_device_is_compatible(direct, "apple,dcpext"))
		return NULL;
	if (of_property_count_u32_elems(direct, "apple,typec-connector") != 1)
		return NULL;
	port = of_parse_phandle(direct, "apple,typec-connector", 0);
	phy = dptx_tunnel_phy(direct);
	lanes = apple_dp_graph_peer(connector, 1, 0);
	if (port != connector || !lanes || phy != lanes)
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

static bool dptx_source_current(struct apple_dcp *dcp,
				struct apple_epic_service *service, u64 claim)
{
	struct dptx_loss_watch *watch = dcp->tunnel_watch;

	lockdep_assert_held(&dcp->hpd_mutex);
	return dptx_attempt_owned(dcp, service, claim) &&
	       !IS_ERR_OR_NULL(dcp->tunnel_mux) && watch &&
	       watch->service == service && watch->claim == claim && !watch->attempted &&
	       !watch->clock_closing && service->enabled && !service->torndown &&
	       dptx_tunnel_can_start(dcp) &&
	       tb_dp_source_is_current(watch->source, &watch->work);
}

static int dptx_validate_source(struct apple_dcp *dcp,
				struct apple_epic_service *service, u64 claim)
{
	struct dptx_loss_watch *watch = dcp->tunnel_watch;
	int ret;

	if (!dptx_source_current(dcp, service, claim))
		return -ESTALE;

	ret = tb_dp_source_validate(watch->source, &watch->work);
	if (ret)
		return ret;

	/* The domain can disappear as soon as the check drops its lock. */
	return dptx_source_current(dcp, service, claim) ? 0 : -ESTALE;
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

	if (!dptx_tunnel_withdraw(dcp, service))
		dptxep_tunnel_idle(dcp);
	if (watch->attempted)
		dev_info(dcp->dev, "DP source loss: withdrawal returned %d\n", watch->result);
out:
	mutex_unlock(&dcp->hpd_mutex);
	dcp_lifecycle_unlock();
}

/* No register access or domain lock is held across the firmware call. */
static void dptx_source_irq(struct work_struct *work)
{
	struct dptx_loss_watch *watch = container_of(work, struct dptx_loss_watch, irq);
	struct apple_dcp *dcp = watch->dcp;
	int ret;

	dcp_lifecycle_lock();
	mutex_lock(&dcp->hpd_mutex);
	if (dcp->tunnel_watch != watch || watch->attempted ||
	    !tb_dp_source_is_current(watch->source, &watch->work))
		goto out;

	ret = dptxep_tunnel_hpd_irq(dcp, watch->claim, watch->service);
	if (ret)
		dev_warn(dcp->dev, "DP input HPD-IRQ notification failed: %d\n", ret);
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

	KUNIT_STATIC_STUB_REDIRECT(dptx_prepare_source, dcp, id, target);
	lockdep_assert_held(&dcp->hpd_mutex);
	if (!dcp->xbar)
		return -EOPNOTSUPP;
	if (dcp->tunnel_watch || dcp->tunnel_mux || dcp->tunnel_phase != DCP_TUNNEL_CLAIMED ||
	    dcp->tunnel_port || dcp->hdmi_phy_active || dcp->xbar_selected)
		return -EBUSY;

	watch = kzalloc_obj(*watch);
	if (!watch)
		return -ENOMEM;
	kref_init(&watch->ref);
	mutex_init(&watch->clock_mutex);
	INIT_WORK(&watch->work, dptx_source_lost);
	INIT_WORK(&watch->irq, dptx_source_irq);
	watch->dcp = dcp;
	watch->service = dcp->tunnel_service;
	watch->claim = dcp->tunnel_cookie;
	watch->source = id;
	/* A queued unplug must take hpd_mutex before examining this watch. */
	ret = tb_dp_source_prepare(id, &watch->work, &watch->irq, &route);
	if (ret) {
		kref_put(&watch->ref, dptx_watch_free);
		return ret;
	}
	watch->clock_on_callback = route.clock_on_callback;
	watch->clock_rate = route.max_rate / 270;
	watch->clock_ready = !route.clock_on_callback;
	/* Even a failed selection must drain the registered work at release. */
	scoped_guard(spinlock_irqsave, &dcp->link_lock)
		dcp->tunnel_watch = watch;
	mux = dptx_tunnel_mux(dcp->xbar, &route, target);
	fwnode_handle_put(route.connector);
	if (IS_ERR(mux))
		return PTR_ERR(mux);

	if (route.max_rate % 270 || !dptx_8b10b_rate(route.max_rate / 270) ||
	    !dptx_lane_count_valid(route.max_lanes))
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
		tb_dp_source_unwatch(watch->source, &watch->work, &watch->irq);
		kref_put(&watch->ref, dptx_watch_free);
	}
}

/*
 * A nonzero source claims the fixed output before validation. Zero
 * releases the matching claim once the old scanout has stopped.
 * Caller holds the CRTC, lifecycle and HPD locks, in that order.
 */
static int dptx_tunnel_claim(struct apple_dcp *dcp, u64 cookie, u64 source)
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
	    READ_ONCE(dcp->connector->connected) || (source && dcp->dptxport[0].connected))
		return source && !retired && !dcp->tunnel_service ? -EAGAIN : -EBUSY;

	if (!source) {
		if (dcp->tunnel_service != service || cookie != dcp->tunnel_cookie)
			return -ESTALE;
		if (dcp->tunnel_phase != DCP_TUNNEL_CLAIMED &&
		    dcp->tunnel_phase != DCP_TUNNEL_DRAINING)
			return -EBUSY;
		/* Scanout has drained; release the request before the old mux. */
		if (dcp->tunnel_phase == DCP_TUNNEL_DRAINING) {
			ret = dptx_release_display_once(dcp, service, cookie);
			if (ret)
				return ret;
		}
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
	if (dcp->tunnel_service || dcp->tunnel_mux || dptxport_phy_bypassed() ||
	    dcp->hdmi_phy_active || dcp->xbar_selected || dcp->hdmi_release_failed)
		return -EBUSY;
	/* The final HDMI sample will kick an unprepared offer. */
	if (READ_ONCE(dcp->hdmi_hpd_debouncing))
		return retired ? -EBUSY : -EAGAIN;
	if (gpiod_get_value_cansleep(dcp->hdmi_hpd) != 0)
		return -EBUSY;
	for (int i = 0; i < ARRAY_SIZE(dcp->dptxport); i++)
		if (dcp->dptxport[i].connected)
			return -EBUSY;

	if (cookie <= dcp->tunnel_cookie || dcp->tunnel_pending != source)
		return -ESTALE;
	if (!dcp_typec_tunnel_available_locked(dcp))
		return -EAGAIN;
	if (retired)
		return -EHOSTDOWN;
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		if (dptxport_tunnel_only(dcp)) {
			ret = dptxport_tunnel_claim_locked(dcp, service, source);
			if (ret)
				return ret;
		}
		dcp->tunnel_phase = DCP_TUNNEL_CLAIMED;
		dcp->tunnel_cookie = cookie;
		dcp->tunnel_limit = (struct dptx_link){};
		WRITE_ONCE(dcp->tunnel_service, service);
	}
	return 0;
}

static int dptx_tunnel_change_owner(struct apple_dcp *dcp, u64 cookie, u64 source)
{
	struct dptx_loss_watch *watch = NULL;
	int ret;

	KUNIT_STATIC_STUB_REDIRECT(dptx_tunnel_change_owner, dcp, cookie, source);
	if (!dcp->crtc || !cookie)
		return -EINVAL;

	ret = drm_modeset_lock(&dcp->crtc->base.mutex, NULL);
	if (ret)
		return ret;
	dcp_lifecycle_lock();
	mutex_lock(&dcp->hpd_mutex);
	ret = dptx_tunnel_claim(dcp, cookie, source);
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
			ret = dptx_tunnel_claim(dcp, cookie, source);
	}
	if (!ret && !source) {
		scoped_guard(spinlock_irqsave, &dcp->link_lock) {
			watch = dcp->tunnel_watch;
			if (watch)
				watch->clock_closing = true;
			dcp->tunnel_watch = NULL;
		}
	}
	mutex_unlock(&dcp->hpd_mutex);
	drm_modeset_unlock(&dcp->crtc->base.mutex);
	/* Native connection can wait for link configuration. */
	if (!ret && !source)
		dcp_tunnel_released_locked(dcp);
	dcp_lifecycle_unlock();
	dptx_unwatch_source(watch);
	return ret;
}

static void dptx_start_pending(struct apple_dcp *dcp);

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
		ret = dptx_tunnel_change_owner(dcp, cookie, 0);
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

void dptxep_fini_tunnel(struct apple_dcp *dcp)
{
	struct dptx_loss_watch *watch;

	/* Disconnect and commit callbacks can still run during shutdown. */
	disable_work_sync(&dcp->tunnel_work);
	mutex_lock(&dcp->hpd_mutex);
	scoped_guard(spinlock_irqsave, &dcp->link_lock) {
		watch = dcp->tunnel_watch;
		if (watch)
			watch->clock_closing = true;
		dcp->tunnel_watch = NULL;
		dptxport_tunnel_cancel_locked(dcp, dcp->dptxport[0].tunnel_reserving);
	}
	mutex_unlock(&dcp->hpd_mutex);
	dptx_unwatch_source(watch);
}

/* Observed DPTX request arguments are independent of USB4 port numbers. */
#define DPTX_TUNNEL_VALIDATE	0x2101
#define DPTX_TUNNEL_CONNECT	0x170a2101

static int dptx_tunnel_request(struct apple_dcp *dcp, struct apple_epic_service *service,
			       u32 target, u64 claim)
{
	int ret;

	lockdep_assert_held(&dcp->hpd_mutex);
	if (!dptx_source_current(dcp, service, claim))
		return -ESTALE;

	dptx_set_tunnel_hpd(dcp, false);
	ret = dptxport_validate_target(service, DPTX_TUNNEL_VALIDATE, target);
	if (ret)
		return ret;
	if (!dptx_source_current(dcp, service, claim))
		return -ESTALE;

	ret = dptxport_connect_target(service, DPTX_TUNNEL_CONNECT, target);
	if (ret)
		return ret;
	if (!dptx_source_current(dcp, service, claim))
		return -ESTALE;

	ret = dptxport_request_display(service);
	if (!dptx_attempt_owned(dcp, service, claim))
		return -ESTALE;
	dcp->tunnel_phase = ret ? DCP_TUNNEL_WITHDRAW : DCP_TUNNEL_REQUESTED;
	dev_dbg(dcp->dev, "DP tunnel requestDisplay returned %d\n", ret);
	return ret;
}

static int dptx_tunnel_activate(struct apple_dcp *dcp, u64 id)
{
	struct apple_epic_service *service = dcp->tunnel_service;
	u64 claim = dcp->tunnel_cookie;
	u32 target;
	int ret;

	if (!dptx_attempt_owned(dcp, service, claim))
		return -ESTALE;
	ret = dptx_prepare_source(dcp, id, &target);
	if (ret)
		return ret;

	ret = dptx_tunnel_request(dcp, service, target, claim);
	if (ret) {
		/* Never unwind a replacement which appeared during an RPC. */
		if (!dptx_attempt_owned(dcp, service, claim))
			return ret;
		/* Once requestDisplay has run even an error needs withdrawal. */
		if (dcp->tunnel_phase == DCP_TUNNEL_CLAIMED)
			return dptxep_release_route(dcp) ?: ret;
		return ret;
	}

	/* Bootstrap the source after setup, without waiting for a SET0 callback. */
	ret = dptxep_tunnel_clock_prepare(service, claim);
	if (!ret)
		ret = dptx_validate_source(dcp, service, claim);
	if (ret) {
		if (!dptx_attempt_owned(dcp, service, claim))
			return ret;
		/* No HPD was sent. Share the unwind with any pending loss work. */
		return dptx_tunnel_withdraw(dcp, service) ?: ret;
	}

	return dptx_tunnel_hpd(dcp, service, true, claim);
}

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

	scoped_guard(mutex, &dcp->hpd_mutex) {
		WRITE_ONCE(dcp->tunnel_pending, max(dcp->tunnel_pending, id));
		/* Transfer only the unowned gate; an old cancellation cannot open it. */
		scoped_guard(spinlock_irqsave, &dcp->link_lock)
			if (dcp->dptxport[0].tunnel_reserving)
				dcp->dptxport[0].tunnel_reserving = dcp->tunnel_pending;
	}
	queue_work(system_freezable_wq, &dcp->tunnel_work);
}

static bool dptx_offer_current(struct apple_dcp *dcp, u64 id)
{
	KUNIT_STATIC_STUB_REDIRECT(dptx_offer_current, dcp, id);
	return tb_dp_source_can_prepare(id);
}

static void dptx_retry_native(struct apple_dcp *dcp)
{
	KUNIT_STATIC_STUB_REDIRECT(dptx_retry_native, dcp);
	dcp_native_retry_locked(dcp);
}

static void dptx_cancel_pending(struct apple_dcp *dcp, u64 id)
{
	bool canceled = false;

	dcp_lifecycle_lock();
	/* The source registry can be unavailable while system sleep defers offers. */
	if (dcp_lifecycle_sleeping()) {
		dcp_lifecycle_unlock();
		return;
	}
	scoped_guard(mutex, &dcp->hpd_mutex) {
		if (dcp->tunnel_pending == id) {
			WRITE_ONCE(dcp->tunnel_pending, 0);
			scoped_guard(spinlock_irqsave, &dcp->link_lock)
				canceled = dptxport_tunnel_cancel_locked(dcp, id);
		}
	}
	/* Replay a native HPD edge only after the transient admission gate opens. */
	if (canceled)
		dptx_retry_native(dcp);
	dcp_lifecycle_unlock();
}

static void dptx_start_pending(struct apple_dcp *dcp)
{
	struct apple_epic_service *service;
	struct dptx_loss_watch *watch;
	u64 cookie, id;
	bool sleeping;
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

		/* Sleep can defer the same source across two distinct claims. */
		cookie = dcp->tunnel_cookie + 1;
	}

	/* This snapshot can reject an old offer; preparation still rechecks it. */
	dcp_lifecycle_lock();
	sleeping = dcp_lifecycle_sleeping();
	dcp_lifecycle_unlock();
	if (sleeping)
		ret = -EAGAIN;
	else if (dptxport_tunnel_only(dcp) && !dptx_offer_current(dcp, id))
		ret = -ESTALE;
	else
		ret = dptx_tunnel_change_owner(dcp, cookie, id);
	if (ret) {
		/* Sleep, native disable and display limits can defer an offer. */
		if (ret != -EAGAIN)
			dptx_cancel_pending(dcp, id);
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
		if (ret && dcp->tunnel_phase == DCP_TUNNEL_WITHDRAW &&
		    dptx_attempt_owned(dcp, service, cookie))
			dptx_tunnel_withdraw(dcp, service);
	}
	/* Sleep can also start after the claim, before preparation. */
	if (!dcp_lifecycle_sleeping() && dcp->tunnel_pending == id &&
	    dptx_attempt_owned(dcp, service, cookie))
		WRITE_ONCE(dcp->tunnel_pending, 0);
	/* Failures before the display request need no withdrawal. */
	if (ret && service && dcp->tunnel_cookie == cookie && dcp->tunnel_service == service &&
	    dcp->tunnel_phase == DCP_TUNNEL_CLAIMED)
		WRITE_ONCE(dcp->tunnel_retiring, cookie);
	mutex_unlock(&dcp->hpd_mutex);
	dcp_lifecycle_unlock();

	if (ret) {
		dev_dbg(dcp->dev, "DP source activation failed: %d\n", ret);
		/* Also covers failure before a loss watch could be installed. */
		ret = dptx_tunnel_change_owner(dcp, cookie, 0);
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
	direct = apple_dp_graph_peer(connector, 3, 0);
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

void dptxep_register_inputs(struct drm_device *drm)
{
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
}

/*
 * Only an asserted and watched USB4 path owns the shared HDMI connector
 * across sleep. Check the existing subscription even while new requests
 * are blocked. A current claim never implies a new hotplug assertion.
 */
u64 dptxep_retained_claim(struct apple_dcp *dcp)
{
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
}

/* Avoid restoring a saved scanout to a path removed during suspend. */
bool dptxep_tunnel_lost(struct platform_device *pdev)
{
	struct apple_dcp *dcp = platform_get_drvdata(pdev);

	guard(mutex)(&dcp->hpd_mutex);
	return dptx_watch_lost(dcp);
}

/* A shared slot became available. Only retry registered, unclaimed offers. */
void dptxep_retry_pending_locked(void)
{
	struct apple_dcp *dcp;

	list_for_each_entry(dcp, &dptx_tunnel_outputs, tunnel_node) {
		if (READ_ONCE(dcp->tunnel_pending) && !READ_ONCE(dcp->tunnel_service))
			queue_work(system_freezable_wq, &dcp->tunnel_work);
	}
}

/*
 * The connection manager silently retires DP paths at suspend. Work can
 * also run between the freezer and the PM notifier in either direction.
 * Only recheck sources that still belong to this driver. An aborted
 * suspend may have left a working input completely unchanged.
 */
void dptxep_resume_inputs(void)
{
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
}

void dptxep_unregister_inputs(struct drm_device *drm)
{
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
		scoped_guard(mutex, &dcp->hpd_mutex) {
			WRITE_ONCE(dcp->tunnel_pending, 0);
			scoped_guard(spinlock_irqsave, &dcp->link_lock)
				dptxport_tunnel_cancel_locked(dcp,
							      dcp->dptxport[0].tunnel_reserving);
		}
		flush_work(&dcp->tunnel_work);
	}
}

#if IS_ENABLED(CONFIG_DRM_APPLE_KUNIT_TEST)
#include "tests/dcp-clock-test.c"
#include "tests/dcp-clock-host-test.c"
#endif

#else
static void dptx_clock_close(struct apple_dcp *dcp)
{
}

u64 dptxep_tunnel_callback_claim(struct apple_epic_service *service)
{
	return 0;
}

bool dptxep_tunnel_release_reply_current(struct apple_epic_service *service,
				       const struct dptx_loss_watch *expected, u64 claim)
{
	return false;
}

bool dptxep_tunnel_callback_closing(struct apple_epic_service *service,
				     const struct dptx_loss_watch *expected, u64 claim)
{
	return false;
}

int dptxep_tunnel_clock_prepare(struct apple_epic_service *service, u64 claim)
{
	return -EOPNOTSUPP;
}

int dptxep_tunnel_clock_valid(struct apple_epic_service *service, u64 claim, u32 rate)
{
	return -EOPNOTSUPP;
}

bool dptxep_tunnel_clock_current(struct apple_epic_service *service, u64 claim)
{
	return false;
}

void dptxep_init_tunnel(struct apple_dcp *dcp)
{
}

void dptxep_fini_tunnel(struct apple_dcp *dcp)
{
}

void dptxep_tunnel_idle(struct apple_dcp *dcp)
{
}

void dptxep_register_inputs(struct drm_device *drm)
{
}

void dptxep_unregister_inputs(struct drm_device *drm)
{
}

void dptxep_retry_pending_locked(void)
{
}

void dptxep_resume_inputs(void)
{
}

bool dptxep_tunnel_lost(struct platform_device *pdev)
{
	return false;
}

u64 dptxep_retained_claim(struct apple_dcp *dcp)
{
	return 0;
}
#endif
