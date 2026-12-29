// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Actual host activation/watch/unwind; hardware/RPC/DRM leaves are modeled. */
enum dcp_host_stage {
	HOST_NONE, HOST_TARGET, HOST_CONNECT, HOST_REQUEST, HOST_CLOCK,
	HOST_VALIDATE, HOST_HPD, HOST_RELEASE, HOST_NOTIFY,
};

struct dcp_clock_host {
	/* Modeled provider-domain serialization; never a borrowed TB pointer. */
	struct mutex domain_model;
	struct dptx_loss_watch *original, *replacement;
	enum dcp_host_stage events[32], replace_at;
	unsigned int count, requests, hpds, releases, notifications, drops;
	int request_error, validation_error, release_error;
	bool hpd_callback, replacement_withdraw, expect_hpd_low;
	struct dptx_link replacement_link;
};

static struct dcp_clock_host *dcp_host(struct dcp_clock_fixture *f)
{
	return f->host;
}

static struct dcp_clock_fixture *dcp_host_fixture(struct apple_dcp *dcp)
{
	return container_of(dcp, struct dcp_clock_fixture, dcp);
}

static void dcp_host_record(struct dcp_clock_fixture *f, enum dcp_host_stage stage)
{
	struct dcp_clock_host *h = dcp_host(f);

	KUNIT_ASSERT_LT(f->test, h->count, (unsigned int)ARRAY_SIZE(h->events));
	h->events[h->count++] = stage;
}

static void dcp_host_rpc_context(struct dcp_clock_fixture *f)
{
	struct dcp_clock_host *h = dcp_host(f);

	lockdep_assert_held(&f->dcp.hpd_mutex);
	lockdep_assert_not_held(&f->dcp.link_lock);
	lockdep_assert_not_held(&h->original->clock_mutex);
	lockdep_assert_not_held(&h->domain_model);
	KUNIT_EXPECT_FALSE(f->test, dcp_lifecycle_sleeping());
	KUNIT_EXPECT_FALSE(f->test, irqs_disabled());
}

static void dcp_host_replace(struct dcp_clock_fixture *f, enum dcp_host_stage stage)
{
	struct dcp_clock_host *h = dcp_host(f);
	struct apple_epic_service *s = &f->ep.services[1];
	struct dptx_port *port = &f->dcp.dptxport[0];

	if (h->replace_at != stage)
		return;
	KUNIT_ASSERT_NULL(f->test, h->replacement);
	h->replacement = dcp_clock_test_watch(f, 8);
	KUNIT_ASSERT_NOT_NULL(f->test, h->replacement);
	s->ep = &f->ep;
	s->enabled = true;
	s->cookie = port;
	spin_lock_init(&s->lock);
	h->replacement->service = s;
	h->replacement_link = (struct dptx_link){DP_LINK_BW_5_4, 2};
	guard(spinlock_irqsave)(&f->dcp.link_lock);
	f->dcp.tunnel_cookie = 8;
	f->dcp.tunnel_service = s;
	f->dcp.tunnel_watch = h->replacement;
	f->watch = h->replacement;
	port->service = s;
	port->active_link = h->replacement_link;
	f->dcp.tunnel_port = NULL;
	f->dcp.tunnel_phase = h->replacement_withdraw ?
		DCP_TUNNEL_WITHDRAW : DCP_TUNNEL_CLAIMED;
	/* Same source ID witnesses pending ownership, not merely value. */
	f->dcp.tunnel_pending = 91;
}

static bool dcp_host_can_start(struct apple_dcp *dcp)
{
	lockdep_assert_held(&dcp->hpd_mutex);
	return dptx_tunnel_ready(dcp);
}

static int dcp_host_prepare(struct apple_dcp *dcp, u64 source, u32 *target)
{
	struct dcp_clock_fixture *f = dcp_host_fixture(dcp);

	dcp_host_rpc_context(f);
	KUNIT_EXPECT_EQ(f->test, source, (u64)91);
	KUNIT_EXPECT_EQ(f->test, dcp->tunnel_phase, DCP_TUNNEL_CLAIMED);
	KUNIT_EXPECT_PTR_EQ(f->test, dcp->tunnel_watch, NULL);
	scoped_guard(spinlock_irqsave, &dcp->link_lock)
		dcp->tunnel_watch = dcp_host(f)->original;
	*target = 0x1234;
	return 0;
}

static int dcp_host_target(struct apple_epic_service *s, u32 word, u32 target)
{
	struct dcp_clock_fixture *f = dcp_host_fixture(s->ep->dcp);

	dcp_host_rpc_context(f);
	dcp_host_record(f, HOST_TARGET);
	KUNIT_EXPECT_EQ(f->test, word, (u32)DPTX_TUNNEL_VALIDATE);
	KUNIT_EXPECT_EQ(f->test, target, (u32)0x1234);
	dcp_host_replace(f, HOST_TARGET);
	return 0;
}

static int dcp_host_connect(struct apple_epic_service *s, u32 word, u32 target)
{
	struct dcp_clock_fixture *f = dcp_host_fixture(s->ep->dcp);

	dcp_host_rpc_context(f);
	dcp_host_record(f, HOST_CONNECT);
	KUNIT_EXPECT_EQ(f->test, word, (u32)DPTX_TUNNEL_CONNECT);
	KUNIT_EXPECT_EQ(f->test, target, (u32)0x1234);
	dcp_host_replace(f, HOST_CONNECT);
	return 0;
}

static int dcp_host_request(struct apple_epic_service *s)
{
	struct dcp_clock_fixture *f = dcp_host_fixture(s->ep->dcp);
	struct dcp_clock_host *h = dcp_host(f);

	dcp_host_rpc_context(f);
	dcp_host_record(f, HOST_REQUEST);
	h->requests++;
	KUNIT_EXPECT_EQ(f->test, f->provider_calls, 0U);
	dcp_host_replace(f, HOST_REQUEST);
	return h->request_error;
}

static int dcp_host_provider(u64 source, const struct work_struct *loss)
{
	struct kunit *test = kunit_get_current_test();
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);
	int ret;

	lockdep_assert_held(&f->dcp.hpd_mutex);
	lockdep_assert_not_held(&f->dcp.link_lock);
	KUNIT_EXPECT_FALSE(test, dcp_lifecycle_sleeping());
	KUNIT_EXPECT_EQ(test, h->requests, 1U);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_phase, DCP_TUNNEL_REQUESTED);
	dcp_host_record(f, HOST_CLOCK);
	mutex_lock(&h->domain_model);
	ret = dcp_clock_test_provider(source, loss);
	dcp_host_replace(f, HOST_CLOCK);
	mutex_unlock(&h->domain_model);
	return ret;
}

static int dcp_host_validate(u64 source, const struct work_struct *loss)
{
	struct kunit *test = kunit_get_current_test();
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);

	dcp_host_rpc_context(f);
	dcp_host_record(f, HOST_VALIDATE);
	KUNIT_EXPECT_EQ(test, source, (u64)91);
	KUNIT_EXPECT_PTR_EQ(test, loss, &h->original->work);
	KUNIT_EXPECT_TRUE(test, h->original->clock_ready);
	dcp_host_replace(f, HOST_VALIDATE);
	return h->validation_error;
}

static int dcp_host_hpd(struct apple_epic_service *s, bool on)
{
	struct dcp_clock_fixture *f = dcp_host_fixture(s->ep->dcp);
	struct dcp_clock_host *h = dcp_host(f);

	dcp_host_rpc_context(f);
	dcp_host_record(f, HOST_HPD);
	h->hpds++;
	KUNIT_EXPECT_EQ(f->test, on, !h->expect_hpd_low);
	if (on) {
		KUNIT_EXPECT_TRUE(f->test, h->original->clock_ready);
		KUNIT_EXPECT_TRUE(f->test, f->provider_ready);
	}
	if (on && h->hpd_callback && !mutex_is_locked(&h->original->clock_mutex))
		KUNIT_EXPECT_EQ(f->test, dcp_clock_test_set(f->test,
			DPTX_APCALL_SET_ACTIVE_LANE_COUNT, 0), 0U);
	dcp_host_replace(f, HOST_HPD);
	return 0;
}

static int dcp_host_release(struct apple_epic_service *s)
{
	struct dcp_clock_fixture *f = dcp_host_fixture(s->ep->dcp);
	struct dcp_clock_host *h = dcp_host(f);

	dcp_host_rpc_context(f);
	dcp_host_record(f, HOST_RELEASE);
	h->releases++;
	KUNIT_EXPECT_PTR_EQ(f->test, s, &f->ep.services[0]);
	KUNIT_EXPECT_TRUE(f->test, h->original->clock_closing);
	KUNIT_EXPECT_EQ(f->test, f->dcp.tunnel_phase, DCP_TUNNEL_REQUESTED);
	KUNIT_EXPECT_PTR_EQ(f->test, f->dcp.tunnel_port, NULL);
	dcp_host_replace(f, HOST_RELEASE);
	return h->release_error;
}

static void dcp_host_reset_modes(struct apple_dcp *dcp, struct dptx_port *port)
{
	lockdep_assert_held(&dcp->hpd_mutex);
	dcp->tunnel_port = port;
}

static void dcp_host_notify(struct apple_dcp *dcp)
{
	struct dcp_clock_fixture *f = dcp_host_fixture(dcp);

	dcp_host_rpc_context(f);
	dcp_host_record(f, HOST_NOTIFY);
	dcp_host(f)->notifications++;
	KUNIT_EXPECT_EQ(f->test, dcp->tunnel_phase, DCP_TUNNEL_DRAINING);
	KUNIT_EXPECT_EQ(f->test, dcp->tunnel_retiring, (u64)7);
}

static int dcp_host_change_owner(struct apple_dcp *dcp, u64 claim, u64 source)
{
	struct dcp_clock_fixture *f = dcp_host_fixture(dcp);
	struct dcp_clock_host *h = dcp_host(f);

	if (!source) {
		h->drops++;
		KUNIT_EXPECT_NE(f->test, claim, dcp->tunnel_cookie);
		return -ESTALE;
	}
	KUNIT_EXPECT_EQ(f->test, claim, (u64)7);
	KUNIT_EXPECT_EQ(f->test, source, (u64)91);
	mutex_lock(&dcp->hpd_mutex);
	dcp->tunnel_cookie = claim;
	dcp->tunnel_service = &f->ep.services[0];
	dcp->tunnel_watch = NULL;
	dcp->tunnel_phase = DCP_TUNNEL_CLAIMED;
	mutex_unlock(&dcp->hpd_mutex);
	return 0;
}

static int dcp_host_init(struct kunit *test)
{
	struct dcp_clock_fixture *f;
	struct dcp_clock_host *h;
	int ret = dcp_clock_test_init(test);

	if (ret)
		return ret;
	f = test->priv;
	h = kunit_kzalloc(test, sizeof(*h), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, h);
	f->host = h;
	h->original = f->watch;
	mutex_init(&h->domain_model);
	dcp_private_enable(test);
	f->dcp.tunnel_watch = NULL;
	f->dcp.tunnel_port = NULL;
	f->dcp.tunnel_phase = DCP_TUNNEL_CLAIMED;
	/* Only a non-dereferencing presence predicate sees this token. */
	f->dcp.hdmi_hpd = (void *)h;
	kunit_activate_static_stub(test, dptx_prepare_source, dcp_host_prepare);
	kunit_activate_static_stub(test, dptx_tunnel_can_start, dcp_host_can_start);
	kunit_activate_static_stub(test, dptxport_validate_target, dcp_host_target);
	kunit_activate_static_stub(test, dptxport_connect_target, dcp_host_connect);
	kunit_activate_static_stub(test, dptxport_request_display, dcp_host_request);
	kunit_activate_static_stub(test, dptxport_release_display, dcp_host_release);
	kunit_activate_static_stub(test, dptxport_set_hpd, dcp_host_hpd);
	kunit_activate_static_stub(test, tb_dp_source_clock, dcp_host_provider);
	kunit_activate_static_stub(test, tb_dp_source_validate, dcp_host_validate);
	kunit_activate_static_stub(test, dcp_tunnel_reset_modes, dcp_host_reset_modes);
	kunit_activate_static_stub(test, dcp_tunnel_disconnected, dcp_host_notify);
	kunit_activate_static_stub(test, dptx_tunnel_change_owner, dcp_host_change_owner);
	return 0;
}

static void dcp_host_exit(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);

	if (h->replacement) {
		KUNIT_EXPECT_EQ(test, refcount_read(&h->original->ref.refcount), 1);
		kref_put(&h->original->ref, dptx_watch_free);
	}
	dcp_clock_test_exit(test);
}

static int dcp_host_run(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	int ret;

	dcp_lifecycle_lock();
	mutex_lock(&f->dcp.hpd_mutex);
	ret = dptx_tunnel_activate(&f->dcp, 91);
	mutex_unlock(&f->dcp.hpd_mutex);
	dcp_lifecycle_unlock();
	return ret;
}

static void dcp_host_no_generic(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	KUNIT_EXPECT_EQ(test, f->generic_phy_calls, 0U);
	KUNIT_EXPECT_EQ(test, f->generic_validate_calls, 0U);
	KUNIT_EXPECT_EQ(test, f->generic_mode_calls, 0U);
}

static void dcp_host_deferred_order(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);
	const enum dcp_host_stage expected[] = {HOST_TARGET, HOST_CONNECT,
		HOST_REQUEST, HOST_CLOCK, HOST_VALIDATE, HOST_HPD, HOST_CLOCK};

	h->hpd_callback = true;
	KUNIT_EXPECT_EQ(test, dcp_host_run(test), 0);
	KUNIT_EXPECT_EQ(test, h->count, (unsigned int)ARRAY_SIZE(expected));
	KUNIT_EXPECT_MEMEQ(test, h->events, expected, sizeof(expected));
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1U);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 2U);
	KUNIT_EXPECT_EQ(test, h->hpds, 1U);
	KUNIT_EXPECT_EQ(test, h->releases, 0U);
	dcp_host_no_generic(test);
}

static void dcp_host_early_is_idempotent(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;

	f->consumed = true;
	f->provider_ready = true;
	KUNIT_EXPECT_EQ(test, dcp_host_run(test), 0);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 1U);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 0U);
	KUNIT_EXPECT_TRUE(test, f->watch->clock_ready);
	dcp_host_no_generic(test);
}

static void dcp_host_request_failure(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);

	h->request_error = -EIO;
	KUNIT_EXPECT_EQ(test, dcp_host_run(test), -EIO);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0U);
	KUNIT_EXPECT_EQ(test, h->hpds, 0U);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_phase, DCP_TUNNEL_WITHDRAW);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
}

static void dcp_host_ensure_failure(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);

	f->provider_error = -EIO;
	KUNIT_EXPECT_EQ(test, dcp_host_run(test), -EIO);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1U);
	KUNIT_EXPECT_EQ(test, h->hpds, 0U);
	KUNIT_EXPECT_EQ(test, h->releases, 1U);
	KUNIT_EXPECT_EQ(test, h->notifications, 1U);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_phase, DCP_TUNNEL_DRAINING);
	KUNIT_EXPECT_TRUE(test, f->watch->attempted);
	KUNIT_EXPECT_FALSE(test, f->watch->clock_ready);
	dcp_host_no_generic(test);
}

static void dcp_host_validation_failure(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);

	h->validation_error = -ENOLINK;
	KUNIT_EXPECT_EQ(test, dcp_host_run(test), -ENOLINK);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1U);
	KUNIT_EXPECT_EQ(test, h->hpds, 0U);
	KUNIT_EXPECT_EQ(test, h->releases, 1U);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_phase, DCP_TUNNEL_DRAINING);
}

static void dcp_host_withdraw_failure(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);

	f->provider_error = -ENOLINK;
	h->release_error = -EIO;
	KUNIT_EXPECT_EQ(test, dcp_host_run(test), -EIO);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 1U);
	KUNIT_EXPECT_EQ(test, h->releases, 1U);
	KUNIT_EXPECT_EQ(test, h->hpds, 0U);
	KUNIT_EXPECT_EQ(test, h->notifications, 0U);
	KUNIT_EXPECT_EQ(test, f->watch->result, -EIO);
	KUNIT_EXPECT_TRUE(test, f->watch->attempted);
	KUNIT_EXPECT_TRUE(test, f->watch->clock_closing);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_phase, DCP_TUNNEL_REQUESTED);
	KUNIT_EXPECT_NOT_NULL(test, f->dcp.tunnel_mux);
}

static void dcp_host_replacement(struct kunit *test, enum dcp_host_stage stage)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);

	h->replace_at = stage;
	KUNIT_EXPECT_EQ(test, dcp_host_run(test), -ESTALE);
	KUNIT_ASSERT_NOT_NULL(test, h->replacement);
	KUNIT_EXPECT_PTR_EQ(test, f->dcp.tunnel_watch, h->replacement);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_cookie, (u64)8);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_pending, (u64)91);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_phase, DCP_TUNNEL_CLAIMED);
	KUNIT_EXPECT_FALSE(test, h->replacement->clock_closing);
	KUNIT_EXPECT_FALSE(test, h->replacement->attempted);
	KUNIT_EXPECT_FALSE(test, h->replacement->clock_ready);
	KUNIT_EXPECT_MEMEQ(test, &f->dcp.dptxport[0].active_link,
		&h->replacement_link, sizeof(h->replacement_link));
	KUNIT_EXPECT_EQ(test, h->releases, 0U);
	KUNIT_EXPECT_EQ(test, h->hpds, stage == HOST_HPD ? 1U : 0U);
	KUNIT_EXPECT_EQ(test, f->provider_calls,
		(stage == HOST_CLOCK || stage == HOST_VALIDATE || stage == HOST_HPD) ?
		1U : 0U);
	dcp_host_no_generic(test);
}

static void dcp_host_replace_after_target(struct kunit *test)
{
	dcp_host_replacement(test, HOST_TARGET);
}

static void dcp_host_replace_after_connect(struct kunit *test)
{
	dcp_host_replacement(test, HOST_CONNECT);
}

static void dcp_host_replace_after_request(struct kunit *test)
{
	dcp_host_replacement(test, HOST_REQUEST);
}

static void dcp_host_replace_in_provider(struct kunit *test)
{
	dcp_host_replacement(test, HOST_CLOCK);
}

static void dcp_host_replace_in_validate(struct kunit *test)
{
	dcp_host_replacement(test, HOST_VALIDATE);
}

static void dcp_host_worker_preserves_replacement(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);

	h->replace_at = HOST_REQUEST;
	h->replacement_withdraw = true;
	f->dcp.tunnel_cookie = 6;
	f->dcp.tunnel_pending = 91;
	f->dcp.tunnel_watch = NULL;
	f->dcp.tunnel_service = NULL;
	dptx_start_pending(&f->dcp);
	KUNIT_ASSERT_NOT_NULL(test, h->replacement);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_pending, (u64)91);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_phase, DCP_TUNNEL_WITHDRAW);
	KUNIT_EXPECT_FALSE(test, h->replacement->clock_closing);
	KUNIT_EXPECT_FALSE(test, h->replacement->attempted);
	KUNIT_EXPECT_EQ(test, h->releases, 0U);
	KUNIT_EXPECT_EQ(test, h->hpds, 0U);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0U);
	KUNIT_EXPECT_EQ(test, h->drops, 1U);
}

static void dcp_host_replace_in_hpd(struct kunit *test)
{
	dcp_host_replacement(test, HOST_HPD);
}

static void dcp_host_replace_in_release(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);

	h->replace_at = HOST_RELEASE;
	f->provider_error = -EIO;
	KUNIT_EXPECT_EQ(test, dcp_host_run(test), -ESTALE);
	KUNIT_ASSERT_NOT_NULL(test, h->replacement);
	KUNIT_EXPECT_PTR_EQ(test, f->dcp.tunnel_watch, h->replacement);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_phase, DCP_TUNNEL_CLAIMED);
	KUNIT_EXPECT_FALSE(test, h->replacement->attempted);
	KUNIT_EXPECT_FALSE(test, h->replacement->clock_closing);
	KUNIT_EXPECT_EQ(test, h->releases, 1U);
	KUNIT_EXPECT_EQ(test, h->notifications, 0U);
	KUNIT_EXPECT_EQ(test, h->hpds, 0U);
	KUNIT_EXPECT_EQ(test, refcount_read(&h->original->ref.refcount), 1);
}

static void dcp_host_replace_in_hpd_low(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);
	int ret;

	h->replace_at = HOST_HPD;
	h->expect_hpd_low = true;
	f->dcp.tunnel_watch = h->original;
	f->dcp.tunnel_phase = DCP_TUNNEL_WITHDRAW;
	dcp_lifecycle_lock();
	mutex_lock(&f->dcp.hpd_mutex);
	ret = dptx_tunnel_withdraw(&f->dcp, &f->ep.services[0]);
	mutex_unlock(&f->dcp.hpd_mutex);
	dcp_lifecycle_unlock();
	KUNIT_EXPECT_EQ(test, ret, -ESTALE);
	KUNIT_ASSERT_NOT_NULL(test, h->replacement);
	KUNIT_EXPECT_EQ(test, f->dcp.tunnel_phase, DCP_TUNNEL_CLAIMED);
	KUNIT_EXPECT_FALSE(test, h->replacement->attempted);
	KUNIT_EXPECT_FALSE(test, h->replacement->clock_closing);
	KUNIT_EXPECT_EQ(test, h->hpds, 1U);
	KUNIT_EXPECT_EQ(test, h->notifications, 0U);
	KUNIT_EXPECT_EQ(test, f->provider_calls, 0U);
	KUNIT_EXPECT_EQ(test, refcount_read(&h->original->ref.refcount), 1);
}

static int dcp_host_activation_thread(void *data)
{
	struct dcp_clock_fixture *f = data;

	current->kunit_test = f->test;
	f->callback_result = dcp_host_run(f->test);
	current->kunit_test = NULL;
	complete(&f->callback_done);
	dcp_clock_test_wait_for_join();
	return 0;
}

static void dcp_host_close_drains_with_host_locks(struct kunit *test)
{
	struct dcp_clock_fixture *f = test->priv;
	struct dcp_clock_host *h = dcp_host(f);
	struct task_struct *host, *closer;
	bool entered, marked, host_done, close_done;

	f->provider_gate = true;
	host = kthread_run(dcp_host_activation_thread, f, "dcp-host-clock");
	KUNIT_ASSERT_FALSE(test, IS_ERR(host));
	entered = wait_for_completion_timeout(&f->provider_entered, 2 * HZ);
	if (!entered) {
		complete(&f->provider_release);
		kthread_stop(host);
		KUNIT_FAIL(test, "host provider did not enter");
		return;
	}
	closer = kthread_run(dcp_clock_test_close_thread, f, "dcp-host-close");
	if (IS_ERR(closer)) {
		complete(&f->provider_release);
		kthread_stop(host);
		KUNIT_FAIL(test, "close thread could not start");
		return;
	}
	marked = wait_for_completion_timeout(&f->closing_marked, 2 * HZ);
	KUNIT_EXPECT_FALSE(test, completion_done(&f->close_done));
	complete(&f->provider_release);
	host_done = wait_for_completion_timeout(&f->callback_done, 2 * HZ);
	close_done = wait_for_completion_timeout(&f->close_done, 2 * HZ);
	kthread_stop(host);
	kthread_stop(closer);
	KUNIT_EXPECT_TRUE(test, marked);
	KUNIT_EXPECT_TRUE(test, host_done);
	KUNIT_EXPECT_TRUE(test, close_done);
	KUNIT_EXPECT_EQ(test, f->callback_result, -ESHUTDOWN);
	KUNIT_EXPECT_EQ(test, h->releases, 1U);
	KUNIT_EXPECT_EQ(test, h->notifications, 1U);
	KUNIT_EXPECT_EQ(test, h->hpds, 0U);
	KUNIT_EXPECT_FALSE(test, h->original->clock_ready);
	KUNIT_EXPECT_EQ(test, f->physical_calls, 1U);
}

static struct kunit_case dcp_host_cases[] = {
	KUNIT_CASE(dcp_host_deferred_order),
	KUNIT_CASE(dcp_host_early_is_idempotent),
	KUNIT_CASE(dcp_host_request_failure),
	KUNIT_CASE(dcp_host_ensure_failure),
	KUNIT_CASE(dcp_host_validation_failure),
	KUNIT_CASE(dcp_host_withdraw_failure),
	KUNIT_CASE(dcp_host_replace_after_target),
	KUNIT_CASE(dcp_host_replace_after_connect),
	KUNIT_CASE(dcp_host_replace_after_request),
	KUNIT_CASE(dcp_host_replace_in_provider),
	KUNIT_CASE(dcp_host_replace_in_validate),
	KUNIT_CASE(dcp_host_worker_preserves_replacement),
	KUNIT_CASE(dcp_host_replace_in_hpd),
	KUNIT_CASE(dcp_host_replace_in_release),
	KUNIT_CASE(dcp_host_replace_in_hpd_low),
	KUNIT_CASE(dcp_host_close_drains_with_host_locks),
	{}
};

static struct kunit_suite dcp_host_suite = {
	.name = "apple-dcp-clock-host",
	.init = dcp_host_init,
	.exit = dcp_host_exit,
	.test_cases = dcp_host_cases,
};
kunit_test_suite(dcp_host_suite);
