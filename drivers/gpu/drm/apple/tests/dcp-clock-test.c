// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Included by tunnel.c: real watch/claim/close code, no firmware or PHY. */
#include <kunit/device.h>
#include <kunit/static_stub.h>
#include <kunit/test.h>
#include <linux/atomic.h>
#include <linux/delay.h>
#include <linux/jiffies.h>
#include <linux/kthread.h>
#include <linux/unaligned.h>
#include <drm/display/drm_dp.h>

struct dcp_clock_fixture {
	struct kunit *test;
	void *host;
	struct apple_dcp dcp;
	struct apple_dcp_afkep ep;
	struct dptx_loss_watch *watch;
	struct phy generic_phy;
	unsigned int generic_phy_calls, generic_validate_calls, generic_mode_calls;
	bool admission_enabled, replace_after_capture;
	bool native_gate;
	unsigned int native_phy_entries;
	atomic_t native_kicks;
	struct completion native_entered[2], native_release[2];
	u64 captured_claim;
	unsigned int parity_rows;
	struct completion provider_entered, provider_release, closing_marked;
	struct completion callback_done, close_done;
	unsigned int provider_calls, physical_calls, current_calls, frees;
	bool consumed, provider_ready, source_current, provider_gate, change_claim;
	int provider_error, callback_result;
};

static int dcp_clock_test_phy_configure(struct phy *phy, union phy_configure_opts *opts)
{
	struct dcp_clock_fixture *f = container_of(phy, struct dcp_clock_fixture, generic_phy);

	f->generic_phy_calls++;
	if (f->native_gate) {
		unsigned int slot = f->native_phy_entries++;

		KUNIT_EXPECT_FALSE(f->test, irqs_disabled());
		lockdep_assert_not_held(&f->dcp.link_lock);
		lockdep_assert_not_held(&f->dcp.hpd_mutex);
		if (slot < ARRAY_SIZE(f->native_entered)) {
			complete(&f->native_entered[slot]);
			if (!wait_for_completion_timeout(&f->native_release[slot], 5 * HZ))
				return -ETIMEDOUT;
		}
	}
	return 0;
}

static int dcp_clock_test_phy_validate(struct phy *phy, enum phy_mode mode,
				       int submode, union phy_configure_opts *opts)
{
	struct dcp_clock_fixture *f = container_of(phy, struct dcp_clock_fixture, generic_phy);

	f->generic_validate_calls++;
	return 0;
}

static int dcp_clock_test_phy_mode(struct phy *phy, enum phy_mode mode, int submode)
{
	struct dcp_clock_fixture *f = container_of(phy, struct dcp_clock_fixture, generic_phy);

	f->generic_mode_calls++;
	return 0;
}

static bool dcp_clock_test_admission(struct apple_dcp *dcp)
{
	struct dcp_clock_fixture *f = container_of(dcp, struct dcp_clock_fixture, dcp);

	/* This policy stub admits host claims; it never classifies callbacks. */
	return f->admission_enabled;
}

static void dcp_clock_test_captured(struct apple_epic_service *service, u64 claim)
{
	struct dcp_clock_fixture *f = container_of(service->ep->dcp,
						 struct dcp_clock_fixture, dcp);

	f->captured_claim = claim;
	if (claim && f->replace_after_capture) {
		guard(spinlock_irqsave)(&f->dcp.link_lock);
		f->dcp.tunnel_cookie++;
	}
}

static const struct phy_ops dcp_clock_test_phy_ops = {
	.configure = dcp_clock_test_phy_configure,
	.validate = dcp_clock_test_phy_validate,
	.set_mode = dcp_clock_test_phy_mode,
};

static void dcp_clock_test_work(struct work_struct *work) {}

static void dcp_clock_test_tunnel_work(struct work_struct *work)
{
	struct apple_dcp *dcp = container_of(work, struct apple_dcp, tunnel_work);
	struct dcp_clock_fixture *f = container_of(dcp, struct dcp_clock_fixture, dcp);

	atomic_inc(&f->native_kicks);
}

static void dcp_clock_test_free(struct kref *ref)
{
	struct kunit *test = kunit_get_current_test();
	struct dcp_clock_fixture *f = test->priv;
	struct dptx_loss_watch *watch = container_of(ref, struct dptx_loss_watch, ref);

	f->frees++;
	kfree(watch);
}

static struct dptx_loss_watch *dcp_clock_test_watch(struct dcp_clock_fixture *f, u64 claim)
{
	struct dptx_loss_watch *watch = kzalloc(sizeof(*watch), GFP_KERNEL);

	if (!watch)
		return NULL;
	kref_init(&watch->ref);
	mutex_init(&watch->clock_mutex);
	INIT_WORK(&watch->work, dcp_clock_test_work);
	INIT_WORK(&watch->irq, dcp_clock_test_work);
	watch->dcp = &f->dcp;
	watch->service = &f->ep.services[0];
	watch->source = 91;
	watch->claim = claim;
	watch->clock_on_callback = true;
	watch->clock_rate = DP_LINK_BW_8_1;
	return watch;
}

static int dcp_clock_test_provider(u64 id, const struct work_struct *loss)
{
	struct kunit *test = kunit_get_current_test();
	struct dcp_clock_fixture *f = test->priv;
	struct dptx_loss_watch *watch = container_of(loss, struct dptx_loss_watch, work);

	f->provider_calls++;
	KUNIT_EXPECT_EQ(test, id, (u64)91);
	KUNIT_EXPECT_PTR_EQ(test, watch->dcp, &f->dcp);
	KUNIT_EXPECT_FALSE(test, irqs_disabled());
	lockdep_assert_held(&watch->clock_mutex);
	if (f->consumed)
		return f->provider_ready ? 0 : -EALREADY;
	f->consumed = true;
	f->physical_calls++;
	if (f->provider_gate) {
		complete(&f->provider_entered);
		if (!wait_for_completion_timeout(&f->provider_release, 2 * HZ))
			return -ETIMEDOUT;
	}
	if (f->change_claim) {
		guard(spinlock_irqsave)(&f->dcp.link_lock);
		f->dcp.tunnel_cookie++;
	}
	if (f->provider_error)
		return f->provider_error;
	f->provider_ready = true;
	return 0;
}

static bool dcp_clock_test_source_current(u64 id, const struct work_struct *loss)
{
	struct kunit *test = kunit_get_current_test();
	struct dcp_clock_fixture *f = test->priv;

	f->current_calls++;
	KUNIT_EXPECT_EQ(test, id, (u64)91);
	/* A pinned old callback may safely query its now-retired token. */
	return f->source_current && f->watch && loss == &f->watch->work;
}

static void dcp_clock_test_closing(struct dptx_loss_watch *watch)
{
	struct kunit *test = kunit_get_current_test();
	struct dcp_clock_fixture *f = test->priv;

	KUNIT_EXPECT_TRUE(test, watch->clock_closing);
	KUNIT_EXPECT_FALSE(test, irqs_disabled());
	complete(&f->closing_marked);
}

static void dcp_clock_test_wait_for_join(void)
{
	while (!kthread_should_stop()) {
		set_current_state(TASK_INTERRUPTIBLE);
		if (!kthread_should_stop())
			schedule();
	}
	__set_current_state(TASK_RUNNING);
}

static int dcp_clock_test_callback_thread(void *data)
{
	struct dcp_clock_fixture *f = data;

	current->kunit_test = f->test;
	f->callback_result = dptxep_tunnel_clock_prepare(&f->ep.services[0], 7);
	current->kunit_test = NULL;
	complete(&f->callback_done);
	dcp_clock_test_wait_for_join();
	return 0;
}

static int dcp_clock_test_close_thread(void *data)
{
	struct dcp_clock_fixture *f = data;

	current->kunit_test = f->test;
	dptx_clock_close(&f->dcp);
	current->kunit_test = NULL;
	complete(&f->close_done);
	dcp_clock_test_wait_for_join();
	return 0;
}

static int dcp_clock_test_init(struct kunit *test)
{
	struct dcp_clock_fixture *f = kunit_kzalloc(test, sizeof(*f), GFP_KERNEL);
	struct apple_epic_service *service;
	struct dptx_port *port;

	KUNIT_ASSERT_NOT_NULL(test, f);
	test->priv = f;
	f->test = test;
	f->dcp.dev = kunit_device_register(test, "apple-dcp-clock");
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, f->dcp.dev);
	spin_lock_init(&f->dcp.link_lock);
	mutex_init(&f->generic_phy.mutex);
	f->generic_phy.ops = &dcp_clock_test_phy_ops;
	mutex_init(&f->dcp.hpd_mutex);
	f->dcp.active = true;
	f->dcp.tunnel_cookie = 7;
	/* Identity predicate only; route/mux operations are never called. */
	f->dcp.tunnel_mux = (struct mux_control *)f;
	f->dcp.tunnel_limit = (struct dptx_link){DP_LINK_BW_8_1, 4};
	f->ep.dcp = &f->dcp;
	f->dcp.dptxep = &f->ep;
	service = &f->ep.services[0];
	service->ep = &f->ep;
	service->enabled = true;
	service->torndown = false;
	service->unit = 0;
	spin_lock_init(&service->lock);
	port = &f->dcp.dptxport[0];
	port->service = service;
	port->enabled = true;
	port->unit = 0;
	/* The existing clock cases model an accepted current tunnel service. */
	port->tunnel_dispatch = true;
	port->lane_count = 4;
	init_completion(&port->linkcfg_completion);
	service->cookie = port;
	f->dcp.tunnel_service = service;
	f->dcp.tunnel_port = port;
	f->watch = dcp_clock_test_watch(f, 7);
	KUNIT_ASSERT_NOT_NULL(test, f->watch);
	f->dcp.tunnel_watch = f->watch;
	f->source_current = true;
	init_completion(&f->provider_entered);
	init_completion(&f->provider_release);
	init_completion(&f->closing_marked);
	init_completion(&f->callback_done);
	init_completion(&f->close_done);
	for (unsigned int i = 0; i < ARRAY_SIZE(f->native_entered); i++) {
		init_completion(&f->native_entered[i]);
		init_completion(&f->native_release[i]);
	}
	atomic_set(&f->native_kicks, 0);
	INIT_WORK(&f->dcp.tunnel_work, dcp_clock_test_tunnel_work);
	kunit_activate_static_stub(test, dptxport_tunnel_only, dcp_clock_test_admission);
	kunit_activate_static_stub(test, dptxport_tunnel_call_captured, dcp_clock_test_captured);
	kunit_activate_static_stub(test, tb_dp_source_clock, dcp_clock_test_provider);
	kunit_activate_static_stub(test, tb_dp_source_is_current, dcp_clock_test_source_current);
	kunit_activate_static_stub(test, dptx_watch_free, dcp_clock_test_free);
	kunit_activate_static_stub(test, dptx_clock_closing, dcp_clock_test_closing);
	return 0;
}

static void dcp_clock_test_exit(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dptx_loss_watch *watch;

	cancel_work_sync(&f->dcp.tunnel_work);
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock) {
		watch = f->dcp.tunnel_watch;
		f->dcp.tunnel_watch = NULL;
	}
	if (watch) {
		KUNIT_EXPECT_EQ(test, refcount_read(&watch->ref.refcount), 1);
		kref_put(&watch->ref, dptx_watch_free);
	}
}

static noinline_for_stack u32 dcp_clock_test_set(struct kunit *test, u32 command, u32 value)
{
	struct dcp_clock_fixture *f = test->priv;
	__le64 request[4] = {[2] = cpu_to_le64(value)}, reply[4] = {};

	KUNIT_EXPECT_EQ(test, dptxport_call(&f->ep.services[0], 0, command,
					    request, sizeof(request), reply, sizeof(reply)), 0);
	return le64_to_cpu(reply[0]);
}

static void dcp_clock_initial_and_idempotent(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 4), 1);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, 0), 0);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 0);
	KUNIT_EXPECT_TRUE(test, f->watch->clock_ready);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 0);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 2);
	KUNIT_EXPECT_EQ(test,
			dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_8_1), 0);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 4), 0);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].active_link.rate, DP_LINK_BW_8_1);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].active_link.lanes, 4);
	KUNIT_EXPECT_FALSE(test, f->dcp.valid_mode);
	KUNIT_EXPECT_FALSE(test, f->dcp.crtc_active);
}

static void dcp_clock_failed_attempt_stays_unready(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	f->provider_error = -EIO;
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 1);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
	f->provider_error = 0;
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 1);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 4), 1);
	KUNIT_EXPECT_EQ(test,
			dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_8_1), 1);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
}

static void dcp_clock_incompatible_rate(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	KUNIT_ASSERT_EQ(test, dptxep_tunnel_clock_prepare(&f->ep.services[0], 7), 0);
	KUNIT_EXPECT_EQ(test, dptxep_tunnel_clock_valid(&f->ep.services[0], 7, DP_LINK_BW_5_4),
			-EOPNOTSUPP);
	KUNIT_EXPECT_EQ(test,
			dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_5_4), 1);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].phy_ops.dp.link_rate, 0);
	KUNIT_EXPECT_EQ(test,
			dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_8_1), 0);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].phy_ops.dp.link_rate, 8100);
	f->source_current = false;
	KUNIT_EXPECT_EQ(test, dptxep_tunnel_clock_valid(&f->ep.services[0], 7, DP_LINK_BW_8_1),
			-ESTALE);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1);
}

static void dcp_clock_invalid_callback_has_no_provider(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	u8 request[32] = {}, reply[32] = {};
	int ret;

	ret = dptxport_call(&f->ep.services[0], 0, DPTX_APCALL_SET_ACTIVE_LANE_COUNT,
			   request, 0, reply, sizeof(reply));
	KUNIT_EXPECT_NE(test, ret, 0);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 3), 1);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
}

static void dcp_clock_closing_zero_is_logical_ack(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	f->watch->clock_closing = true;
	f->dcp.dptxport[0].active_link = (struct dptx_link){DP_LINK_BW_8_1, 4};
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 0);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].active_link.lanes, 4);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
}

static void dcp_clock_changed_claim_cannot_publish(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	f->change_claim = true;
	f->dcp.dptxport[0].phy_ops.dp.lanes = 2;
	f->dcp.dptxport[0].active_link.lanes = 4;
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 1);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_cookie, (u64)8);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].phy_ops.dp.lanes, 2);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].active_link.lanes, 4);
}

static void dcp_clock_unpublish_preserves_callback_ref(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dptx_loss_watch *old = f->watch, *replacement;
	struct task_struct *task;
	unsigned long entered;

	replacement = dcp_clock_test_watch(f, 8);
	KUNIT_ASSERT_NOT_NULL(test, replacement);
	f->provider_gate = true;
	task = kthread_run(dcp_clock_test_callback_thread, f, "dcp-clock-callback");
	if (IS_ERR(task)) {
		kref_put(&replacement->ref, dptx_watch_free);
		KUNIT_FAIL(test, "cannot start clock callback");
		return;
	}
	entered = wait_for_completion_timeout(&f->provider_entered, HZ);
	KUNIT_EXPECT_NE(test, entered, 0);
	if (entered) {
		KUNIT_EXPECT_EQ(test, refcount_read(&old->ref.refcount), 2);
		scoped_guard(spinlock_irqsave, &f->dcp.link_lock)
			f->dcp.tunnel_watch = NULL;
		kref_put(&old->ref, dptx_watch_free);
		KUNIT_EXPECT_EQ(test, refcount_read(&old->ref.refcount), 1);
		f->watch = replacement;
		scoped_guard(spinlock_irqsave, &f->dcp.link_lock) {
			f->dcp.tunnel_cookie = 8;
			f->dcp.tunnel_watch = f->watch;
		}
	} else {
		kref_put(&replacement->ref, dptx_watch_free);
	}
	complete_all(&f->provider_release);
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&f->callback_done, 3 * HZ), 0);
	kthread_stop(task);
	KUNIT_EXPECT_EQ(test, f->callback_result, -ESTALE);
	KUNIT_EXPECT_EQ(test, f->frees, 1);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
}

static void dcp_clock_close_drains_without_outer_locks(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct task_struct *callback, *closer = NULL;
	unsigned long entered;

	f->provider_gate = true;
	dcp_lifecycle_lock();
	mutex_lock(&f->dcp.hpd_mutex);
	callback = kthread_run(dcp_clock_test_callback_thread, f, "dcp-clock-callback");
	if (IS_ERR(callback)) {
		mutex_unlock(&f->dcp.hpd_mutex);
		dcp_lifecycle_unlock();
		KUNIT_FAIL(test, "cannot start clock callback");
		return;
	}
	entered = wait_for_completion_timeout(&f->provider_entered, HZ);
	/* Reaching the provider proves callback progress without either outer lock. */
	mutex_unlock(&f->dcp.hpd_mutex);
	dcp_lifecycle_unlock();
	KUNIT_EXPECT_NE(test, entered, 0);
	if (entered) {
		closer = kthread_run(dcp_clock_test_close_thread, f, "dcp-clock-close");
		KUNIT_EXPECT_NOT_ERR_OR_NULL(test, closer);
		if (!IS_ERR(closer)) {
			KUNIT_EXPECT_NE(test,
					wait_for_completion_timeout(&f->closing_marked, HZ), 0);
			KUNIT_EXPECT_FALSE(test, completion_done(&f->close_done));
		}
	}
	complete_all(&f->provider_release);
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&f->callback_done, 3 * HZ), 0);
	kthread_stop(callback);
	if (closer && !IS_ERR(closer)) {
		KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&f->close_done, 3 * HZ), 0);
		kthread_stop(closer);
	}
	KUNIT_EXPECT_EQ(test, f->callback_result, -ESHUTDOWN);
	KUNIT_EXPECT_TRUE(test, f->watch->clock_closing);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
	KUNIT_EXPECT_EQ(test, refcount_read(&f->watch->ref.refcount), 1);
}

static int dcp_clock_test_teardown_after_validate(struct apple_epic_service *service,
						  u64 claim, u32 rate)
{
	struct apple_dcp *dcp = service->ep->dcp;

	/* Model close immediately after readiness validation, before configure. */
	guard(spinlock_irqsave)(&dcp->link_lock);
	dcp->tunnel_service = NULL;
	return 0;
}

static void dcp_clock_captured_tunnel_never_uses_generic_phy(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dptx_port *port = &f->dcp.dptxport[0];

	f->dcp.dptx_phy = 4; /* Select the generic set-lanes path if it is admitted. */
	port->atcphy = &f->generic_phy;
	port->phy_ops.dp.lanes = 2;
	port->phy_ops.dp.link_rate = 5400;
	kunit_activate_static_stub(test, dptxep_tunnel_clock_valid,
				   dcp_clock_test_teardown_after_validate);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 4), 1);
	KUNIT_EXPECT_EQ(test, f->generic_phy_calls, 0);
	KUNIT_EXPECT_EQ(test, port->phy_ops.dp.lanes, 2);
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock)
		f->dcp.tunnel_service = port->service;
	KUNIT_EXPECT_EQ(test,
			dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_8_1), 1);
	KUNIT_EXPECT_EQ(test, f->generic_phy_calls, 0);
	KUNIT_EXPECT_EQ(test, port->phy_ops.dp.link_rate, 5400);
}

static void dcp_clock_provider_return_after_retirement(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	/* The provider finished, but the subscription disappeared before return. */
	f->source_current = false;
	KUNIT_EXPECT_EQ(test, dptxep_tunnel_clock_prepare(&f->ep.services[0], 7), -ESTALE);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1);
}

struct dcp_private_cache {
	union phy_configure_opts opts;
	struct dptx_link active, idle;
	u32 lanes, rate, drive[2], neo[4][3];
	bool changing, idle_pending, neo_valid;
};

static void dcp_private_snapshot(struct dcp_clock_fixture *f, struct dcp_private_cache *cache)
{
	struct dptx_port *port = &f->dcp.dptxport[0];

	memset(cache, 0, sizeof(*cache));
	guard(spinlock_irqsave)(&f->dcp.link_lock);
	cache->opts = port->phy_ops;
	cache->active = port->active_link;
	cache->idle = port->idle_link;
	cache->lanes = port->lane_count;
	cache->rate = port->link_rate;
	memcpy(cache->drive, port->drive_settings, sizeof(cache->drive));
	memcpy(cache->neo, port->neo_drive, sizeof(cache->neo));
	cache->changing = port->changing_link;
	cache->idle_pending = port->idle_pending;
	cache->neo_valid = port->neo_drive_valid;
}

static void dcp_private_seed(struct dcp_clock_fixture *f)
{
	struct dptx_port *port = &f->dcp.dptxport[0];

	guard(spinlock_irqsave)(&f->dcp.link_lock);
	port->phy_ops.dp.lanes = 2;
	port->phy_ops.dp.link_rate = 5400;
	port->phy_ops.dp.set_rate = 1;
	port->phy_ops.dp.set_lanes = 1;
	port->phy_ops.dp.set_voltages = 1;
	port->active_link = (struct dptx_link){DP_LINK_BW_8_1, 4};
	port->idle_link = (struct dptx_link){DP_LINK_BW_5_4, 2};
	port->lane_count = 4;
	port->link_rate = DP_LINK_BW_5_4;
	port->drive_settings[0] = 0x31;
	port->drive_settings[1] = 0x72;
	memset(port->neo_drive, 0x5a, sizeof(port->neo_drive));
	port->changing_link = true;
	port->idle_pending = true;
	port->neo_drive_valid = true;
}

static void dcp_private_enable(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	f->admission_enabled = true;
	f->dcp.phy = &f->generic_phy;
	f->dcp.dptx_phy = 4;
	f->dcp.dptxport[0].atcphy = &f->generic_phy;
	KUNIT_ASSERT_FALSE(test, dptxport_phy_bypassed());
}

static noinline_for_stack void dcp_private_no_generic(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	KUNIT_EXPECT_EQ(test, f->generic_phy_calls, 0);
	KUNIT_EXPECT_EQ(test, f->generic_validate_calls, 0);
	KUNIT_EXPECT_EQ(test, f->generic_mode_calls, 0);
}

static noinline_for_stack int dcp_private_call(struct kunit *test, u16 group, u32 idx,
			    u64 value, size_t size)
{
	struct dcp_clock_fixture *f = test->priv;
	u8 request[80] = {}, reply[80] = {};

	put_unaligned_le64(value, request + 16);
	return dptxport_call(&f->ep.services[0], group, idx, request, size,
			     reply, sizeof(reply));
}

static void dcp_private_no_owner_dispatch(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dptx_loss_watch *old = f->watch;
	struct dcp_private_cache before, after;

	dcp_private_enable(test);
	dcp_private_seed(f);
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock) {
		f->dcp.tunnel_watch = NULL;
		f->dcp.tunnel_service = NULL;
	}
	f->watch = NULL;
	kref_put(&old->ref, dptx_watch_free);
	dcp_private_snapshot(f, &before);
	for (u32 idx = 0; idx <= DPTX_APCALL_DEVICE_NOT_STARTED; idx++) {
		dcp_private_call(test, 0, idx,
				 idx == DPTX_APCALL_SET_ACTIVE_LANE_COUNT ? 4 : DP_LINK_BW_8_1, 80);
		dcp_private_snapshot(f, &after);
		KUNIT_EXPECT_MEMEQ(test, &after, &before, sizeof(before));
	}
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, 0), 0);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 0);
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 1, 3, 0, 80), -ESTALE);
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 0, DPTX_APCALL_SET_LINK_RATE, 0, 0), -EINVAL);
	dcp_private_snapshot(f, &after);
	KUNIT_EXPECT_MEMEQ(test, &after, &before, sizeof(before));
	KUNIT_EXPECT_FALSE(test, completion_done(&f->dcp.dptxport[0].linkcfg_completion));
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0);
	dcp_private_no_generic(test);
}

static void dcp_private_current_and_opaque_dispatch(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	u32 reads[] = {DPTX_APCALL_GET_MAX_LINK_RATE, DPTX_APCALL_GET_LINK_RATE,
		DPTX_APCALL_GET_MAX_LANE_COUNT,
		DPTX_APCALL_GET_MAX_DRIVE_SETTINGS, DPTX_APCALL_GET_DRIVE_SETTINGS,
		DPTX_APCALL_GET_SUPPORTS_HPD, DPTX_APCALL_GET_SUPPORTS_DOWN_SPREAD};
	static const char compatible[] = "apple,t8140-dcpext";
	struct property property = {.name = "compatible", .length = sizeof(compatible),
		.value = (void *)compatible};
	struct device_node node = {.name = "dcpext", .properties = &property};
	int ret;

	dcp_private_enable(test);
	/* requestDisplay callbacks can precede setHPD/mode-port publication. */
	f->dcp.tunnel_port = NULL;
	f->dcp.tunnel_hpd = DCP_TUNNEL_HPD_OFF;
	KUNIT_EXPECT_FALSE(test, f->dcp.crtc_active);
	KUNIT_EXPECT_FALSE(test, f->dcp.valid_mode);
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 0, DPTX_APCALL_GET_MAX_LINK_RATE, 0, 80), 0);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 0);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 0);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 0);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1);
	KUNIT_EXPECT_EQ(test,
			dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_8_1), 0);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 4), 0);
	for (u32 i = 0; i < ARRAY_SIZE(reads); i++)
		KUNIT_EXPECT_EQ(test, dcp_private_call(test, 0, reads[i], 0, 80), 0);
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 0, DPTX_APCALL_SET_DRIVE_SETTINGS, 0, 80), 0);
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 0, DPTX_APCALL_ACTIVATE, 0, 80), 0);
	ret = dcp_private_call(test, 0, DPTX_APCALL_GET_ACTIVE_LANE_COUNT, 0, 80);
	KUNIT_EXPECT_EQ(test, ret, 0);
	f->dcp.dev->of_node = &node;
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 1, 3, 0, 80), -ENOSYS);
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 1, 4, 0, 80), -ENOSYS);
	f->dcp.dev->of_node = NULL;
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].active_link.rate, DP_LINK_BW_8_1);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].active_link.lanes, 4);
	dcp_private_no_generic(test);
}

static void dcp_private_closing_is_stateless(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_private_cache before, after;

	dcp_private_enable(test);
	dcp_private_seed(f);
	f->watch->clock_closing = true;
	dcp_private_snapshot(f, &before);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, 0), 0);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 0);
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 0, DPTX_APCALL_DEACTIVATE, 0, 80), 0);
	KUNIT_EXPECT_EQ(test,
			dcp_private_call(test, 0, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0, 80), 0);
	KUNIT_EXPECT_EQ(test,
			dcp_private_call(test, 0, DPTX_APCALL_DID_CHANGE_LINK_CONFIG, 0, 80), 0);
	KUNIT_EXPECT_EQ(test,
			dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_8_1), 1);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 4), 1);
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 0, DPTX_APCALL_ACTIVATE, 0, 80), -ESTALE);
	dcp_private_snapshot(f, &after);
	KUNIT_EXPECT_MEMEQ(test, &after, &before, sizeof(before));
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0);
	dcp_private_no_generic(test);
}

static void dcp_private_replaced_capture_cannot_publish(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_private_cache before, after;
	u32 commands[] = {DPTX_APCALL_GET_MAX_LANE_COUNT, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG,
		DPTX_APCALL_DID_CHANGE_LINK_CONFIG, DPTX_APCALL_SET_DRIVE_SETTINGS,
		DPTX_APCALL_DEACTIVATE, DPTX_APCALL_SET_LINK_RATE,
		DPTX_APCALL_SET_ACTIVE_LANE_COUNT};

	dcp_private_enable(test);
	f->replace_after_capture = true;
	for (u32 i = 0; i < ARRAY_SIZE(commands); i++) {
		scoped_guard(spinlock_irqsave, &f->dcp.link_lock)
			f->dcp.tunnel_cookie = 7;
		dcp_private_seed(f);
		dcp_private_snapshot(f, &before);
		if (commands[i] == DPTX_APCALL_SET_LINK_RATE ||
		    commands[i] == DPTX_APCALL_SET_ACTIVE_LANE_COUNT) {
			u32 value = commands[i] == DPTX_APCALL_SET_ACTIVE_LANE_COUNT ?
				    4 : DP_LINK_BW_8_1;

			KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, commands[i], value), 1);
		} else {
			int expected = commands[i] == DPTX_APCALL_GET_MAX_LANE_COUNT ||
				       commands[i] == DPTX_APCALL_SET_DRIVE_SETTINGS ? -ESTALE : 0;

			int ret = dcp_private_call(test, 0, commands[i], 0, 80);

			KUNIT_EXPECT_EQ(test, ret, expected);
		}
		KUNIT_EXPECT_EQ(test, f->captured_claim, (u64)7);
		KUNIT_EXPECT_EQ(test, f->dcp.tunnel_cookie, (u64)8);
		dcp_private_snapshot(f, &after);
		KUNIT_EXPECT_MEMEQ(test, &after, &before, sizeof(before));
	}
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0);
	dcp_private_no_generic(test);
}

static void dcp_private_malformed_and_cookie_reject(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct apple_epic_service *service = &f->ep.services[0];
	struct dcp_private_cache before, after;
	int ret;

	dcp_private_enable(test);
	dcp_private_seed(f);
	dcp_private_snapshot(f, &before);
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 0, DPTX_APCALL_SET_LINK_RATE, 0, 0), -EINVAL);
	ret = dcp_private_call(test, 0, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0, 0);
	KUNIT_EXPECT_EQ(test, ret, -1);
	KUNIT_EXPECT_EQ(test,
			dcp_private_call(test, 0, DPTX_APCALL_SET_DRIVE_SETTINGS, 0, 0), -EINVAL);
	service->cookie = NULL;
	KUNIT_EXPECT_EQ(test,
			dcp_private_call(test, 0, DPTX_APCALL_GET_MAX_LINK_RATE, 0, 80), -ESTALE);
	service->cookie = &f->dcp.dptxport[1];
	KUNIT_EXPECT_EQ(test, dcp_private_call(test, 0, DPTX_APCALL_ACTIVATE, 0, 80), -ESTALE);
	service->cookie = &f->dcp.dptxport[0];
	dcp_private_snapshot(f, &after);
	KUNIT_EXPECT_MEMEQ(test, &after, &before, sizeof(before));
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0);
	dcp_private_no_generic(test);
}

static void dcp_private_clock_failure_is_consumed(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	dcp_private_enable(test);
	f->provider_error = -EIO;
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 1);
	f->provider_error = 0;
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 1);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 4), 1);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1);
	dcp_private_no_generic(test);
}

static void dcp_private_clock_return_after_replacement(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_private_cache before, after;

	dcp_private_enable(test);
	dcp_private_seed(f);
	/* Exercise provider replacement, not the seeded idle-shutdown ACK. */
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock)
		f->dcp.dptxport[0].idle_pending = false;
	dcp_private_snapshot(f, &before);
	f->change_claim = true;
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 0);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
	dcp_private_snapshot(f, &after);
	KUNIT_EXPECT_MEMEQ(test, &after, &before, sizeof(before));
	dcp_private_no_generic(test);
}

static void dcp_private_exact_configured_rate(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	dcp_private_enable(test);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 0);
	KUNIT_EXPECT_EQ(test,
			dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_5_4), 1);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].phy_ops.dp.link_rate, 0);
	KUNIT_EXPECT_EQ(test, dcp_clock_test_set(test, DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 8), 1);
	KUNIT_EXPECT_EQ(test,
			dcp_clock_test_set(test, DPTX_APCALL_SET_LINK_RATE, DP_LINK_BW_8_1), 0);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].phy_ops.dp.link_rate, 8100);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1);
	dcp_private_no_generic(test);
}

static void dcp_private_idle_budget_needs_mode_port(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct apple_connector *connector = kunit_kzalloc(test, sizeof(*connector), GFP_KERNEL);
	struct dptx_port *port = &f->dcp.dptxport[0];
	int ret;

	KUNIT_ASSERT_NOT_NULL(test, connector);
	dcp_private_enable(test);
	f->dcp.connector = connector;
	connector->connected = true;
	f->dcp.tunnel_hpd = DCP_TUNNEL_HPD_ASSERTED;
	f->dcp.tunnel_port = NULL;
	dcp_private_seed(f);
	port->idle_pending = false;
	ret = dcp_private_call(test, 0, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0, 80);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_FALSE(test, port->idle_pending);
	KUNIT_EXPECT_EQ(test, port->idle_link.rate, 0);
	f->dcp.tunnel_port = port;
	ret = dcp_private_call(test, 0, DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, 0, 80);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, port->idle_pending);
	KUNIT_EXPECT_EQ(test, port->idle_link.rate, DP_LINK_BW_8_1);
	dcp_private_no_generic(test);
}

/* Actual old/new dispatchers, with synthetic frames and nonzero reply tails. */
static const size_t dcp_parity_lengths[] = {
	0, 1, 3, 4, 15, 16, 19, 20, 31, 32, 33, 44, 45, 64, 80,
};

static void dcp_parity_restore(struct dcp_clock_fixture *f,
			       const struct dcp_private_cache *cache)
{
	struct dptx_port *port = &f->dcp.dptxport[0];

	guard(spinlock_irqsave)(&f->dcp.link_lock);
	port->phy_ops = cache->opts;
	port->active_link = cache->active;
	port->idle_link = cache->idle;
	port->lane_count = cache->lanes;
	port->link_rate = cache->rate;
	memcpy(port->drive_settings, cache->drive, sizeof(cache->drive));
	memcpy(port->neo_drive, cache->neo, sizeof(cache->neo));
	port->changing_link = cache->changing;
	port->idle_pending = cache->idle_pending;
	port->neo_drive_valid = cache->neo_valid;
	reinit_completion(&port->linkcfg_completion);
}

enum dcp_parity_effect {
	DCP_PARITY_STATELESS,
	DCP_PARITY_CURRENT_CACHE,
	DCP_PARITY_MALFORMED_NO_CACHE,
};

static bool dcp_parity_compare(struct kunit *test, u16 group, u32 idx,
			       size_t in_len, size_t out_len, unsigned int pattern,
			       enum dcp_parity_effect effect, bool scalar, u64 value)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_private_cache before, legacy_cache, private_cache;
	u8 request[96], saved[96], seed[96], legacy[96], restricted[96];
	int old_ret, new_ret;
	bool legacy_done, private_done;

	f->parity_rows++;
	for (u32 i = 0; i < sizeof(request); i++) {
		request[i] = (i * 37 + pattern * 73 + 19) & 0xff;
		seed[i] = (i * 11 + pattern * 41 + 0xa5) & 0xff;
	}
	if (scalar)
		put_unaligned_le64(value, request + 16);
	memcpy(saved, request, sizeof(saved));
	memcpy(legacy, seed, sizeof(seed));
	memcpy(restricted, seed, sizeof(seed));
	dcp_private_seed(f);
	if (!group && idx == DPTX_APCALL_GET_MAX_LANE_COUNT)
		f->dcp.dptxport[0].lane_count = 2;
	dcp_private_snapshot(f, &before);
	reinit_completion(&f->dcp.dptxport[0].linkcfg_completion);
	/* Codec reference only: do not reclassify a sticky service as native. */
	old_ret = dptxport_call_native(&f->ep.services[0], group, idx,
				 request, in_len, legacy, out_len);
	legacy_done = completion_done(&f->dcp.dptxport[0].linkcfg_completion);
	dcp_private_snapshot(f, &legacy_cache);
	dcp_parity_restore(f, &before);
	new_ret = dptxport_call(&f->ep.services[0], group, idx,
				 request, in_len, restricted, out_len);
	private_done = completion_done(&f->dcp.dptxport[0].linkcfg_completion);
	dcp_private_snapshot(f, &private_cache);
	if (old_ret != new_ret || memcmp(legacy, restricted, sizeof(legacy)) ||
	    memcmp(request, saved, sizeof(saved)) ||
	    memcmp(legacy + out_len, seed + out_len, sizeof(seed) - out_len) ||
	    memcmp(restricted + out_len, seed + out_len, sizeof(seed) - out_len)) {
		KUNIT_FAIL(test, "wire parity group=%u idx=%u in=%zu out=%zu pattern=%u old=%d new=%d",
			   group, idx, in_len, out_len, pattern, old_ret, new_ret);
		return false;
	}
	if (effect == DCP_PARITY_STATELESS &&
	    (memcmp(&legacy_cache, &before, sizeof(before)) ||
	     memcmp(&private_cache, &before, sizeof(before)) || legacy_done || private_done)) {
		KUNIT_FAIL(test, "stateless mutation group=%u idx=%u in=%zu out=%zu", group, idx,
			   in_len, out_len);
		return false;
	}
	if (effect == DCP_PARITY_CURRENT_CACHE &&
	    (memcmp(&legacy_cache, &private_cache, sizeof(before)) || legacy_done != private_done)) {
		KUNIT_FAIL(test, "current cache parity group=%u idx=%u in=%zu out=%zu", group, idx,
			   in_len, out_len);
		return false;
	}
	if (effect == DCP_PARITY_MALFORMED_NO_CACHE &&
	    (memcmp(&private_cache, &before, sizeof(before)) || private_done)) {
		KUNIT_FAIL(test, "malformed private mutation idx=%u in=%zu out=%zu", idx,
			   in_len, out_len);
		return false;
	}
	return true;
}

static void dcp_parity_prepare(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	dcp_private_enable(test);
	/* A valid current source whose physical ensure operation is already done. */
	f->watch->clock_ready = true;
	f->consumed = true;
	f->provider_ready = true;
}

static void dcp_parity_finish(struct kunit *test, u32 expected, u32 provider_calls)
{
	struct dcp_clock_fixture *f = test->priv;

	kunit_info(test, "PARITY_MATRIX comparisons=%u expected=%u lengths=%zu canary=16",
		   f->parity_rows, expected, ARRAY_SIZE(dcp_parity_lengths));
	KUNIT_EXPECT_EQ(test, f->parity_rows, expected);
	KUNIT_EXPECT_EQ(test, f->provider_calls, provider_calls);
	dcp_private_no_generic(test);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 0);
	KUNIT_EXPECT_EQ(test, refcount_read(&f->watch->ref.refcount), 1);
}

static void dcp_private_default_reply_parity(struct kunit *test)
{
	static const u32 commands[] = {
		DPTX_APCALL_ACTIVATE, DPTX_APCALL_GET_ACTIVE_LANE_COUNT,
		DPTX_APCALL_GET_DOWN_SPREAD, DPTX_APCALL_SET_DOWN_SPREAD,
		16, 17, 19, 20, 21, 22, 23, 24, 25, 26, 27, 31, 255, 0x10000, U32_MAX,
	};

	dcp_parity_prepare(test);
	for (u32 c = 0; c < ARRAY_SIZE(commands); c++)
		for (u32 i = 0; i < ARRAY_SIZE(dcp_parity_lengths); i++)
			for (u32 o = 0; o < ARRAY_SIZE(dcp_parity_lengths); o++)
				for (u32 p = 0; p < 2; p++)
					if (!dcp_parity_compare(test, 0, commands[c],
						dcp_parity_lengths[i], dcp_parity_lengths[o], p,
						DCP_PARITY_STATELESS, false, 0))
						return;
	dcp_parity_finish(test, 8550, 0);
}

static void dcp_private_group_reply_parity(struct kunit *test)
{
	static const u16 groups[] = {1, 2, 8, U16_MAX};
	static const u32 commands[] = {0, 1, 2, 3, 4, 26, U32_MAX};

	dcp_parity_prepare(test);
	for (u32 g = 0; g < ARRAY_SIZE(groups); g++)
		for (u32 c = 0; c < ARRAY_SIZE(commands); c++)
			for (u32 i = 0; i < ARRAY_SIZE(dcp_parity_lengths); i++)
				for (u32 o = 0; o < ARRAY_SIZE(dcp_parity_lengths); o++)
					for (u32 p = 0; p < 2; p++)
						if (!dcp_parity_compare(test, groups[g], commands[c],
							dcp_parity_lengths[i], dcp_parity_lengths[o], p,
							DCP_PARITY_STATELESS, false, 0))
							return;
	dcp_parity_finish(test, 12600, 0);
}

static void dcp_private_getter_reply_parity(struct kunit *test)
{
	static const u32 commands[] = {
		DPTX_APCALL_GET_MAX_DRIVE_SETTINGS, DPTX_APCALL_GET_MAX_LINK_RATE,
		DPTX_APCALL_GET_LINK_RATE, DPTX_APCALL_GET_MAX_LANE_COUNT,
		DPTX_APCALL_GET_SUPPORTS_DOWN_SPREAD, DPTX_APCALL_GET_SUPPORTS_HPD,
	};

	dcp_parity_prepare(test);
	for (u32 c = 0; c < ARRAY_SIZE(commands); c++)
		for (u32 i = 0; i < ARRAY_SIZE(dcp_parity_lengths); i++)
			for (u32 o = 0; o < ARRAY_SIZE(dcp_parity_lengths); o++)
				for (u32 p = 0; p < 2; p++)
					if (!dcp_parity_compare(test, 0, commands[c],
						dcp_parity_lengths[i], dcp_parity_lengths[o], p,
						DCP_PARITY_CURRENT_CACHE, false, 0))
						return;
	dcp_parity_finish(test, 2700, 0);
}

static void dcp_private_drive_reply_parity(struct kunit *test)
{
	static const u32 commands[] = {DPTX_APCALL_SET_DRIVE_SETTINGS,
		DPTX_APCALL_GET_DRIVE_SETTINGS};

	dcp_parity_prepare(test);
	for (u32 c = 0; c < ARRAY_SIZE(commands); c++)
		for (u32 i = 0; i < ARRAY_SIZE(dcp_parity_lengths); i++)
			for (u32 o = 0; o < ARRAY_SIZE(dcp_parity_lengths); o++)
				for (u32 p = 0; p < 2; p++)
					if (!dcp_parity_compare(test, 0, commands[c],
						dcp_parity_lengths[i], dcp_parity_lengths[o], p,
						DCP_PARITY_CURRENT_CACHE, false, 0))
						return;
	dcp_parity_finish(test, 900, 0);
}

static void dcp_private_set_reply_parity(struct kunit *test)
{
	static const u32 commands[] = {DPTX_APCALL_SET_LINK_RATE,
		DPTX_APCALL_SET_ACTIVE_LANE_COUNT};
	static const u64 rates[] = {0, DP_LINK_BW_1_62, DP_LINK_BW_2_7,
		DP_LINK_BW_5_4, DP_LINK_BW_8_1, 31, 255};
	static const u64 lanes[] = {0, 1, 2, 4, 3, 8};

	dcp_parity_prepare(test);
	for (u32 c = 0; c < ARRAY_SIZE(commands); c++) {
		const u64 *values = c ? lanes : rates;
		u32 nvalues = c ? ARRAY_SIZE(lanes) : ARRAY_SIZE(rates);

		for (u32 v = 0; v < nvalues; v++)
			for (u32 i = 0; i < ARRAY_SIZE(dcp_parity_lengths); i++)
				for (u32 o = 0; o < ARRAY_SIZE(dcp_parity_lengths); o++) {
					if (dcp_parity_lengths[i] < 32 || dcp_parity_lengths[o] < 32)
						continue;
					if (!dcp_parity_compare(test, 0, commands[c],
						dcp_parity_lengths[i], dcp_parity_lengths[o], 1,
						DCP_PARITY_CURRENT_CACHE, true, values[v]))
						return;
				}
	}
	/*
	 * Six valid lengths per side give 36 zero-lane pairs. Legacy prepares
	 * each; the seeded private idle shutdown skips prepare. Other matrix
	 * values use zero-rate, validation or rejection paths, not the provider.
	 */
	dcp_parity_finish(test, 468, 36);
}

static void dcp_private_malformed_reply_parity(struct kunit *test)
{
	static const u32 commands[] = {DPTX_APCALL_SET_LINK_RATE,
		DPTX_APCALL_SET_ACTIVE_LANE_COUNT};

	dcp_parity_prepare(test);
	for (u32 c = 0; c < ARRAY_SIZE(commands); c++)
		for (u32 i = 0; i < ARRAY_SIZE(dcp_parity_lengths); i++)
			for (u32 o = 0; o < ARRAY_SIZE(dcp_parity_lengths); o++) {
				if (dcp_parity_lengths[i] >= 32 && dcp_parity_lengths[o] >= 32)
					continue;
				if (!dcp_parity_compare(test, 0, commands[c], dcp_parity_lengths[i],
					dcp_parity_lengths[o], 1, DCP_PARITY_MALFORMED_NO_CACHE, true, 0))
					return;
			}
	dcp_parity_finish(test, 378, 0);
}

static void dcp_private_opaque_owner_policy(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_private_cache before, after;
	static const u16 groups[] = {0, 1};
	static const u32 commands[] = {0, 10, 11, 14, 15, 16, 17, 19, 20, 24, 25, 26,
		U32_MAX, 3, 4};

	dcp_private_enable(test);
	f->replace_after_capture = true;
	for (u32 g = 0; g < ARRAY_SIZE(groups); g++)
		for (u32 c = 0; c < ARRAY_SIZE(commands); c++) {
			f->dcp.tunnel_cookie = 7;
			dcp_private_seed(f);
			f->dcp.dptxport[0].lane_count = 2;
			dcp_private_snapshot(f, &before);
			KUNIT_EXPECT_NE(test, dcp_private_call(test, groups[g], commands[c], 0, 80), 0);
			dcp_private_snapshot(f, &after);
			KUNIT_EXPECT_MEMEQ(test, &before, &after, sizeof(before));
		}
	f->replace_after_capture = false;
	f->dcp.tunnel_service = NULL;
	for (u32 g = 0; g < ARRAY_SIZE(groups); g++)
		for (u32 c = 0; c < ARRAY_SIZE(commands); c++) {
			dcp_private_snapshot(f, &before);
			KUNIT_EXPECT_NE(test, dcp_private_call(test, groups[g], commands[c], 0, 80), 0);
			dcp_private_snapshot(f, &after);
			KUNIT_EXPECT_MEMEQ(test, &before, &after, sizeof(before));
		}
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0);
	dcp_private_no_generic(test);
}

static void dcp_private_sequence_reply_parity(struct kunit *test)
{
	static const u32 commands[] = {DPTX_APCALL_DEACTIVATE,
		DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG, DPTX_APCALL_DID_CHANGE_LINK_CONFIG};

	dcp_parity_prepare(test);
	for (u32 c = 0; c < ARRAY_SIZE(commands); c++)
		for (u32 i = 0; i < ARRAY_SIZE(dcp_parity_lengths); i++)
			for (u32 o = 0; o < ARRAY_SIZE(dcp_parity_lengths); o++)
				for (u32 p = 0; p < 2; p++)
					if (!dcp_parity_compare(test, 0, commands[c],
						dcp_parity_lengths[i], dcp_parity_lengths[o], p,
						DCP_PARITY_CURRENT_CACHE, false, 0))
						return;
	dcp_parity_finish(test, 1350, 0);
}

static void dcp_private_neo_group_is_excluded(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_private_cache before, after;
	static const u32 commands[] = {0, 1, 2, 3, 4, 26, U32_MAX};
	static const char compatible[] = "apple,t8140-dcpext";
	struct property property = {.name = "compatible", .length = sizeof(compatible),
		.value = (void *)compatible};
	struct device_node node = {.name = "dcpext", .properties = &property};
	struct {
		u8 request[96], saved[96], reply[96], seed[96];
	} *buffers = kunit_kmalloc(test, sizeof(*buffers), GFP_KERNEL);
	u32 rows = 0;

	KUNIT_ASSERT_NOT_NULL(test, buffers);
	dcp_private_enable(test);
	dcp_private_seed(f);
	dcp_private_snapshot(f, &before);
	memset(buffers->request, 0x5e, sizeof(buffers->request));
	memcpy(buffers->saved, buffers->request, sizeof(buffers->saved));
	memset(buffers->seed, 0xa5, sizeof(buffers->seed));
	f->dcp.dev->of_node = &node;
	for (u32 c = 0; c < ARRAY_SIZE(commands); c++)
		for (u32 i = 0; i < ARRAY_SIZE(dcp_parity_lengths); i++)
			for (u32 o = 0; o < ARRAY_SIZE(dcp_parity_lengths); o++) {
				memcpy(buffers->reply, buffers->seed, sizeof(buffers->reply));
				KUNIT_EXPECT_EQ(test, dptxport_call(&f->ep.services[0], 1, commands[c],
					buffers->request, dcp_parity_lengths[i], buffers->reply, dcp_parity_lengths[o]), -ENOSYS);
				KUNIT_EXPECT_MEMEQ(test, buffers->reply, buffers->seed, sizeof(buffers->reply));
				KUNIT_EXPECT_MEMEQ(test, buffers->request, buffers->saved, sizeof(buffers->saved));
				rows++;
			}
	f->dcp.dev->of_node = NULL;
	dcp_private_snapshot(f, &after);
	KUNIT_EXPECT_MEMEQ(test, &before, &after, sizeof(before));
	KUNIT_EXPECT_EQ(test, rows, 1575);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0);
	dcp_private_no_generic(test);
	kunit_info(test, "NEO_EXCLUSION comparisons=%u expected=1575", rows);
}

/* Accepted bindings only; no production classifier or callback lease is stubbed. */
static void dcp_dispatch_bind(struct dcp_clock_fixture *f, unsigned int unit)
{
	struct apple_epic_service *service = &f->ep.services[unit];
	struct dptx_port *port = &f->dcp.dptxport[unit];

	service->ep = &f->ep;
	service->enabled = true;
	service->torndown = false;
	service->unit = unit;
	service->cookie = port;
	spin_lock_init(&service->lock);
	port->unit = unit;
	port->enabled = true;
	port->service = service;
	port->atcphy = &f->generic_phy;
	init_completion(&port->enable_completion);
	init_completion(&port->linkcfg_completion);
}

static struct dcp_clock_fixture *dcp_dispatch_native_fixture(struct kunit *test)
{
	struct dcp_clock_fixture *f = kunit_kzalloc(test, sizeof(*f), GFP_KERNEL);

	if (!f)
		return NULL;
	f->test = test;
	f->dcp.dev = kunit_device_register(test, "apple-dcp-native-dispatch");
	if (IS_ERR_OR_NULL(f->dcp.dev))
		return NULL;
	spin_lock_init(&f->dcp.link_lock);
	mutex_init(&f->dcp.hpd_mutex);
	mutex_init(&f->generic_phy.mutex);
	f->generic_phy.ops = &dcp_clock_test_phy_ops;
	f->dcp.active = true;
	f->ep.dcp = &f->dcp;
	f->dcp.dptxep = &f->ep;
	f->dcp.phy = &f->generic_phy;
	f->dcp.dptx_phy = 4;
	f->admission_enabled = true;
	for (unsigned int i = 0; i < ARRAY_SIZE(f->native_entered); i++) {
		init_completion(&f->native_entered[i]);
		init_completion(&f->native_release[i]);
	}
	atomic_set(&f->native_kicks, 0);
	INIT_WORK(&f->dcp.tunnel_work, dcp_clock_test_tunnel_work);
	dcp_dispatch_bind(f, 0);
	dcp_dispatch_bind(f, 1);
	return f;
}

static int dcp_dispatch_connect_check(struct dcp_clock_fixture *f, u32 unit)
{
	guard(spinlock_irqsave)(&f->dcp.link_lock);
	return dptxport_native_connect_check_locked(&f->dcp, unit);
}

static void dcp_dispatch_rejected(struct kunit *test, struct apple_epic_service *service)
{
	u8 request[32] = {}, reply[32], before[32];

	put_unaligned_le32(DP_LINK_BW_5_4, request + 16);
	memset(reply, 0xa5, sizeof(reply));
	memcpy(before, reply, sizeof(before));
	KUNIT_EXPECT_EQ(test, dptxport_call(service, 0, DPTX_APCALL_SET_LINK_RATE,
			request, sizeof(request), reply, sizeof(reply)), -ESTALE);
	KUNIT_EXPECT_MEMEQ(test, reply, before, sizeof(reply));
}

static void dcp_dispatch_binding_and_sticky_reuse(struct kunit *test)
{
	struct dcp_clock_fixture *f = dcp_dispatch_native_fixture(test);
	struct apple_epic_service *service;
	struct apple_dcp_afkep *foreign;
	struct dcp_private_cache before, after;
	__le64 request[4] = {}, reply[4] = {};
	int ret = -EINPROGRESS;

	KUNIT_ASSERT_NOT_NULL(test, f);
	service = &f->ep.services[0];
	foreign = kunit_kzalloc(test, sizeof(*foreign), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, foreign);
	foreign->dcp = &f->dcp;
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 0), 0);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 1), 0);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, ARRAY_SIZE(f->dcp.dptxport)), -EINVAL);
	service->enabled = false;
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 0), -ESTALE);
	dcp_dispatch_rejected(test, service);
	service->enabled = true;
	service->torndown = true;
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 0), -ESTALE);
	dcp_dispatch_rejected(test, service);
	service->torndown = false;
	service->ep = foreign;
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 0), -ESTALE);
	dcp_dispatch_rejected(test, service);
	service->ep = &f->ep;
	service->cookie = (void *)1;
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 0), -ESTALE);
	dcp_dispatch_rejected(test, service);
	service->cookie = &f->dcp.dptxport[0];
	/* Claiming another accepted native port cannot select the tunnel route. */
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock)
		ret = dptxport_tunnel_claim_locked(&f->dcp, &f->ep.services[1], 91);
	KUNIT_EXPECT_EQ(test, ret, -ESTALE);
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock)
		ret = dptxport_tunnel_claim_locked(&f->dcp, service, 91);
	KUNIT_ASSERT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 0), -EBUSY);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 1), -EBUSY);
	dcp_dispatch_rejected(test, &f->ep.services[1]);
	/* Unpublished ownership does not return this sticky service to native. */
	dcp_private_seed(f);
	dcp_private_snapshot(f, &before);
	KUNIT_EXPECT_EQ(test, dptxport_call(service, 0, DPTX_APCALL_SET_ACTIVE_LANE_COUNT,
		request, sizeof(request), reply, sizeof(reply)), 0);
	KUNIT_EXPECT_EQ(test, get_unaligned_le32(reply), 0U);
	request[2] = cpu_to_le64(4);
	KUNIT_EXPECT_EQ(test, dptxport_call(service, 0, DPTX_APCALL_SET_ACTIVE_LANE_COUNT,
		request, sizeof(request), reply, sizeof(reply)), 0);
	KUNIT_EXPECT_EQ(test, get_unaligned_le32(reply), 1U);
	dcp_private_snapshot(f, &after);
	KUNIT_EXPECT_MEMEQ(test, &after, &before, sizeof(before));
	/*
	 * Fault-inject a second sticky slot: this tests address quarantine, not
	 * support for admitting a real tunnel on port1 or a native handoff.
	 */
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock) {
		f->dcp.dptxport[1].tunnel_dispatch = true;
		f->dcp.dptxport[1].service = service;
		service->cookie = &f->dcp.dptxport[1];
	}
	dcp_dispatch_rejected(test, service);
	dcp_private_snapshot(f, &after);
	KUNIT_EXPECT_MEMEQ(test, &after, &before, sizeof(before));
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].native_callbacks, 0U);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[1].native_callbacks, 0U);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0U);
	KUNIT_EXPECT_EQ(test, ((struct dcp_clock_fixture *)test->priv)->provider_calls, 0U);
	KUNIT_EXPECT_EQ(test, f->generic_phy_calls, 0U);
	KUNIT_EXPECT_EQ(test, f->generic_validate_calls, 0U);
	KUNIT_EXPECT_EQ(test, f->generic_mode_calls, 0U);
	cancel_work_sync(&f->dcp.tunnel_work);
}

struct dcp_native_call {
	struct dcp_clock_fixture *f;
	struct completion done;
	int result;
};

static int dcp_dispatch_native_thread(void *data)
{
	struct dcp_native_call *call = data;
	__le64 request[4] = {[2] = cpu_to_le64(DP_LINK_BW_5_4)}, reply[4] = {};

	current->kunit_test = call->f->test;
	call->result = dptxport_call(&call->f->ep.services[1], 0,
		DPTX_APCALL_SET_LINK_RATE, request, sizeof(request), reply, sizeof(reply));
	current->kunit_test = NULL;
	complete_all(&call->done);
	dcp_clock_test_wait_for_join();
	return 0;
}

static unsigned int dcp_dispatch_native_count(struct dcp_clock_fixture *f)
{
	unsigned int count = 0;

	guard(spinlock_irqsave)(&f->dcp.link_lock);
	for (unsigned int i = 0; i < ARRAY_SIZE(f->dcp.dptxport); i++)
		count += f->dcp.dptxport[i].native_callbacks;
	return count;
}

static void dcp_dispatch_other_port_native_drain(struct kunit *test)
{
	struct dcp_clock_fixture *f = dcp_dispatch_native_fixture(test);
	struct dcp_native_call calls[3];
	struct task_struct *tasks[3] = {};
	unsigned long end, first, second;
	bool have_two;
	int ret = -EINPROGRESS;

	KUNIT_ASSERT_NOT_NULL(test, f);
	f->native_gate = true;
	f->dcp.tunnel_pending = 91;
	for (unsigned int i = 0; i < ARRAY_SIZE(calls); i++) {
		calls[i].f = f;
		calls[i].result = -EINPROGRESS;
		init_completion(&calls[i].done);
	}
	/* Existing callbacks must reach their PHY leaf while host locks are held. */
	dcp_lifecycle_lock();
	mutex_lock(&f->dcp.hpd_mutex);
	tasks[0] = kthread_run(dcp_dispatch_native_thread, &calls[0], "dcp-native-first");
	first = IS_ERR(tasks[0]) ? 0 : wait_for_completion_timeout(&f->native_entered[0], HZ);
	mutex_unlock(&f->dcp.hpd_mutex);
	dcp_lifecycle_unlock();
	KUNIT_EXPECT_FALSE(test, IS_ERR(tasks[0]));
	KUNIT_EXPECT_NE(test, first, 0);
	if (!first)
		goto out;
	tasks[1] = kthread_run(dcp_dispatch_native_thread, &calls[1], "dcp-native-second");
	KUNIT_EXPECT_FALSE(test, IS_ERR(tasks[1]));
	if (IS_ERR(tasks[1]))
		goto out;
	end = jiffies + HZ;
	while (dcp_dispatch_native_count(f) != 2 && time_before(jiffies, end))
		usleep_range(1000, 2000);
	have_two = dcp_dispatch_native_count(f) == 2;
	KUNIT_EXPECT_TRUE(test, have_two);
	if (!have_two)
		goto out;
	dcp_lifecycle_lock();
	mutex_lock(&f->dcp.hpd_mutex);
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock)
		ret = dptxport_tunnel_claim_locked(&f->dcp, &f->ep.services[0], 91);
	mutex_unlock(&f->dcp.hpd_mutex);
	dcp_lifecycle_unlock();
	KUNIT_EXPECT_EQ(test, ret, -EAGAIN);
	KUNIT_EXPECT_FALSE(test, f->dcp.dptxport[0].tunnel_dispatch);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].tunnel_reserving, (u64)91);
	KUNIT_EXPECT_PTR_EQ(test, f->dcp.tunnel_service, NULL);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 1), -EBUSY);
	/* Admission must reject before waiting behind the held native PHY. */
	tasks[2] = kthread_run(dcp_dispatch_native_thread, &calls[2], "dcp-native-reject");
	KUNIT_EXPECT_FALSE(test, IS_ERR(tasks[2]));
	if (!IS_ERR(tasks[2])) {
		KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&calls[2].done, HZ), 0);
		KUNIT_EXPECT_EQ(test, calls[2].result, -ESTALE);
	}
	complete_all(&f->native_release[0]);
	second = wait_for_completion_timeout(&f->native_entered[1], HZ);
	KUNIT_EXPECT_NE(test, second, 0);
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&calls[0].done, HZ), 0);
	flush_work(&f->dcp.tunnel_work);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_native_count(f), 1U);
	KUNIT_EXPECT_EQ(test, atomic_read(&f->native_kicks), 0);
	complete_all(&f->native_release[1]);
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&calls[1].done, HZ), 0);
	flush_work(&f->dcp.tunnel_work);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_native_count(f), 0U);
	KUNIT_EXPECT_EQ(test, atomic_read(&f->native_kicks), 1);
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock)
		ret = dptxport_tunnel_claim_locked(&f->dcp, &f->ep.services[0], 91);
	KUNIT_EXPECT_EQ(test, ret, 0);
out:
	for (unsigned int i = 0; i < ARRAY_SIZE(f->native_release); i++)
		complete_all(&f->native_release[i]);
	for (unsigned int i = 0; i < ARRAY_SIZE(tasks); i++) {
		if (tasks[i] && !IS_ERR(tasks[i])) {
			KUNIT_EXPECT_NE(test,
				wait_for_completion_timeout(&calls[i].done, 3 * HZ), 0);
			kthread_stop(tasks[i]);
		}
	}
	flush_work(&f->dcp.tunnel_work);
	cancel_work_sync(&f->dcp.tunnel_work);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_native_count(f), 0U);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0U);
	KUNIT_EXPECT_EQ(test, ((struct dcp_clock_fixture *)test->priv)->provider_calls, 0U);
	if (first && tasks[1] && !IS_ERR(tasks[1])) {
		KUNIT_EXPECT_EQ(test, calls[0].result, 0);
		KUNIT_EXPECT_EQ(test, calls[1].result, 0);
		KUNIT_EXPECT_EQ(test, f->generic_phy_calls, 2U);
	}
}

static void dcp_dispatch_cancel_unpublished_reservation(struct kunit *test)
{
	struct dcp_clock_fixture *f = dcp_dispatch_native_fixture(test);
	struct dcp_native_call call;
	struct task_struct *task;
	bool canceled;
	int ret;

	KUNIT_ASSERT_NOT_NULL(test, f);
	f->native_gate = true;
	f->dcp.tunnel_pending = 91;
	call.f = f;
	call.result = -EINPROGRESS;
	init_completion(&call.done);
	task = kthread_run(dcp_dispatch_native_thread, &call, "dcp-native-cancel");
	KUNIT_ASSERT_FALSE(test, IS_ERR(task));
	if (!wait_for_completion_timeout(&f->native_entered[0], HZ)) {
		KUNIT_FAIL(test, "native callback did not enter its PHY leaf");
		goto out;
	}
	dcp_lifecycle_lock();
	mutex_lock(&f->dcp.hpd_mutex);
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock)
		ret = dptxport_tunnel_claim_locked(&f->dcp, &f->ep.services[0], 91);
	mutex_unlock(&f->dcp.hpd_mutex);
	dcp_lifecycle_unlock();
	KUNIT_EXPECT_EQ(test, ret, -EAGAIN);
	KUNIT_EXPECT_FALSE(test, f->dcp.dptxport[0].tunnel_dispatch);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 0), -EBUSY);
	dcp_dispatch_rejected(test, &f->ep.services[0]);
	dcp_dispatch_rejected(test, &f->ep.services[1]);

	/* A newer source inherits the still-closed gate. Old cleanup is inert. */
	dptx_offer_source(&f->dcp, 92);
	flush_work(&f->dcp.tunnel_work);
	KUNIT_EXPECT_EQ(test, f->dcp.dptxport[0].tunnel_reserving, (u64)92);
	mutex_lock(&f->dcp.hpd_mutex);
	scoped_guard(spinlock_irqsave, &f->dcp.link_lock) {
		canceled = dptxport_tunnel_cancel_locked(&f->dcp, 91);
		KUNIT_EXPECT_FALSE(test, canceled);
		canceled = dptxport_tunnel_cancel_locked(&f->dcp, 92);
		KUNIT_EXPECT_TRUE(test, canceled);
	}
	mutex_unlock(&f->dcp.hpd_mutex);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_native_count(f), 1U);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 0), 0);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(f, 1), 0);
out:
	complete_all(&f->native_release[0]);
	KUNIT_EXPECT_NE(test, wait_for_completion_timeout(&call.done, 3 * HZ), 0);
	kthread_stop(task);
	flush_work(&f->dcp.tunnel_work);
	cancel_work_sync(&f->dcp.tunnel_work);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_native_count(f), 0U);
	KUNIT_EXPECT_FALSE(test, f->dcp.dptxport[0].tunnel_dispatch);
	KUNIT_EXPECT_PTR_EQ(test, f->dcp.tunnel_service, NULL);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0U);
}

static void dcp_dispatch_sibling_native_and_error_unwind(struct kunit *test)
{
	struct dcp_clock_fixture *tunnel = test->priv;
	struct dcp_clock_fixture *native = dcp_dispatch_native_fixture(test);
	struct dcp_private_cache before, after;
	__le64 request[4] = {[2] = cpu_to_le64(DP_LINK_BW_5_4)}, reply[4] = {};
	int ret;

	KUNIT_ASSERT_NOT_NULL(test, native);
	tunnel->admission_enabled = true;
	native->admission_enabled = true;
	dcp_private_seed(tunnel);
	dcp_private_snapshot(tunnel, &before);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_connect_check(native, 0), 0);
	ret = dptxport_call(&native->ep.services[0], 0, DPTX_APCALL_SET_LINK_RATE,
			   request, sizeof(request), reply, sizeof(reply));
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, get_unaligned_le32(reply), 0U);
	KUNIT_EXPECT_EQ(test, native->generic_phy_calls, 1U);
	KUNIT_EXPECT_EQ(test, native->dcp.dptxport[0].link_rate, (u32)DP_LINK_BW_5_4);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_native_count(native), 0U);
	/* An early native handler error must release the same real lease. */
	ret = dptxport_call(&native->ep.services[0], 0, DPTX_APCALL_SET_LINK_RATE,
			   request, 0, reply, sizeof(reply));
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
	KUNIT_EXPECT_EQ(test, dcp_dispatch_native_count(native), 0U);
	KUNIT_EXPECT_EQ(test, native->generic_phy_calls, 1U);
	KUNIT_EXPECT_EQ(test, atomic_read(&native->native_kicks), 0);
	dcp_private_snapshot(tunnel, &after);
	KUNIT_EXPECT_MEMEQ(test, &after, &before, sizeof(before));
	KUNIT_EXPECT_EQ(test, tunnel->provider_calls, 0U);
	dcp_private_no_generic(test);
	cancel_work_sync(&native->dcp.tunnel_work);
}

static struct kunit_case dcp_clock_cases[] = {
	KUNIT_CASE(dcp_dispatch_binding_and_sticky_reuse),
	KUNIT_CASE(dcp_dispatch_other_port_native_drain),
	KUNIT_CASE(dcp_dispatch_cancel_unpublished_reservation),
	KUNIT_CASE(dcp_dispatch_sibling_native_and_error_unwind),
	KUNIT_CASE(dcp_private_sequence_reply_parity),
	KUNIT_CASE(dcp_private_neo_group_is_excluded),
	KUNIT_CASE(dcp_private_default_reply_parity),
	KUNIT_CASE(dcp_private_group_reply_parity),
	KUNIT_CASE(dcp_private_getter_reply_parity),
	KUNIT_CASE(dcp_private_drive_reply_parity),
	KUNIT_CASE(dcp_private_set_reply_parity),
	KUNIT_CASE(dcp_private_malformed_reply_parity),
	KUNIT_CASE(dcp_private_opaque_owner_policy),
	KUNIT_CASE(dcp_private_idle_budget_needs_mode_port),
	KUNIT_CASE(dcp_private_no_owner_dispatch),
	KUNIT_CASE(dcp_private_current_and_opaque_dispatch),
	KUNIT_CASE(dcp_private_closing_is_stateless),
	KUNIT_CASE(dcp_private_replaced_capture_cannot_publish),
	KUNIT_CASE(dcp_private_malformed_and_cookie_reject),
	KUNIT_CASE(dcp_private_clock_failure_is_consumed),
	KUNIT_CASE(dcp_private_clock_return_after_replacement),
	KUNIT_CASE(dcp_private_exact_configured_rate),
	KUNIT_CASE(dcp_clock_provider_return_after_retirement),
	KUNIT_CASE(dcp_clock_captured_tunnel_never_uses_generic_phy),
	KUNIT_CASE(dcp_clock_initial_and_idempotent),
	KUNIT_CASE(dcp_clock_failed_attempt_stays_unready),
	KUNIT_CASE(dcp_clock_incompatible_rate),
	KUNIT_CASE(dcp_clock_invalid_callback_has_no_provider),
	KUNIT_CASE(dcp_clock_closing_zero_is_logical_ack),
	KUNIT_CASE(dcp_clock_changed_claim_cannot_publish),
	KUNIT_CASE(dcp_clock_unpublish_preserves_callback_ref),
	KUNIT_CASE(dcp_clock_close_drains_without_outer_locks),
	{}
};

static struct kunit_suite dcp_clock_suite = {
	.name = "apple-dcp-clock",
	.init = dcp_clock_test_init,
	.exit = dcp_clock_test_exit,
	.test_cases = dcp_clock_cases,
};

kunit_test_suite(dcp_clock_suite);
