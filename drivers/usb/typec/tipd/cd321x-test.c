// SPDX-License-Identifier: GPL-2.0
/*
 * CD321x transition tests. Assisted-By: LLM.
 * Included by core.c so every test runs the actual static helpers and worker.
 * Only device/API leaves are redirected; no register, PHY, or timer is used.
 */
#include <kunit/device.h>
#include <kunit/test.h>

#define CD321X_TEST_CALLS 32

struct cd321x_test_ctx {
	struct cd321x cd;
	enum usb_role role;
	int role_ret[CD321X_TEST_CALLS];
	int mux_ret[CD321X_TEST_CALLS];
	int cio_ret[CD321X_TEST_CALLS];
	int orientation_ret[CD321X_TEST_CALLS];
	int role_calls;
	int mux_calls;
	int cio_calls;
	int orientation_calls;
	enum typec_orientation accepted_orientation;
	enum typec_orientation orientation[CD321X_TEST_CALLS];
	int properties;
	int removes;
	int adds;
	int identities;
	int changed;
	int add_error;
	unsigned long mux_mode[CD321X_TEST_CALLS];
	u32 dp_status[CD321X_TEST_CALLS];
	struct typec_thunderbolt_switch_data cio[CD321X_TEST_CALLS];
	char order[CD321X_TEST_CALLS];
	int order_len;
	unsigned long dp_token;
	unsigned long tbt_token;
	unsigned long partner_token;
};

static struct cd321x_test_ctx *cd321x_test_ctx(struct tps6598x *tps)
{
	return container_of(container_of(tps, struct cd321x, tps),
			    struct cd321x_test_ctx, cd);
}

static void cd321x_test_record(struct cd321x_test_ctx *ctx, char call)
{
	if (ctx->order_len < ARRAY_SIZE(ctx->order))
		ctx->order[ctx->order_len++] = call;
}

static enum usb_role cd321x_test_role_get(struct tps6598x *tps)
{
	return cd321x_test_ctx(tps)->role;
}

static int cd321x_test_role_set(struct tps6598x *tps, enum usb_role role)
{
	struct cd321x_test_ctx *ctx = cd321x_test_ctx(tps);
	int i = ctx->role_calls++;
	int ret = i < CD321X_TEST_CALLS ? ctx->role_ret[i] : -E2BIG;

	cd321x_test_record(ctx, role == USB_ROLE_NONE ? 'n' :
			   role == USB_ROLE_HOST ? 'h' : 'd');
	if (!ret)
		ctx->role = role;
	return ret;
}

static int cd321x_test_mux(struct cd321x *cd, struct typec_mux_state *state)
{
	struct cd321x_test_ctx *ctx = cd321x_test_ctx(&cd->tps);
	int i = ctx->mux_calls++;

	cd321x_test_record(ctx, 'm');
	if (i >= CD321X_TEST_CALLS)
		return -E2BIG;
	ctx->mux_mode[i] = state->mode;
	/* Copy the payload during the call: the real driver uses stack storage. */
	if (state->alt == cd->port_altmode_dp && state->data)
		ctx->dp_status[i] = ((struct typec_displayport_data *)state->data)->status;
	return ctx->mux_ret[i];
}

static int cd321x_test_orientation(struct tps6598x *tps,
				   enum typec_orientation orientation)
{
	struct cd321x_test_ctx *ctx = cd321x_test_ctx(tps);
	int i = ctx->orientation_calls++;
	int ret;

	cd321x_test_record(ctx, 'r');
	if (i >= CD321X_TEST_CALLS)
		return -E2BIG;
	ctx->orientation[i] = orientation;
	ret = ctx->orientation_ret[i];
	if (!ret)
		ctx->accepted_orientation = orientation;
	return ret;
}

static int cd321x_test_mux_count(struct cd321x_test_ctx *ctx, unsigned long mode)
{
	int count = 0;
	int i;

	for (i = 0; i < min(ctx->mux_calls, CD321X_TEST_CALLS); i++)
		if (ctx->mux_mode[i] == mode)
			count++;
	return count;
}

static int cd321x_test_cio(struct cd321x *cd,
			   const struct typec_thunderbolt_switch_data *data)
{
	struct cd321x_test_ctx *ctx = cd321x_test_ctx(&cd->tps);
	int i = ctx->cio_calls++;

	cd321x_test_record(ctx, data->state == TYPEC_THUNDERBOLT_SWITCH_OFF ? 'o' : 'c');
	if (i >= CD321X_TEST_CALLS)
		return -E2BIG;
	ctx->cio[i] = *data;
	return ctx->cio_ret[i];
}

static void cd321x_test_properties(struct tps6598x *tps,
				   const struct cd321x_status *st,
				   enum typec_pwr_opmode opmode)
{
	cd321x_test_ctx(tps)->properties++;
}

static void cd321x_test_remove(struct tps6598x *tps)
{
	cd321x_test_ctx(tps)->removes++;
	cd321x_test_record(cd321x_test_ctx(tps), 'u');
}

static struct typec_partner *
cd321x_test_add(struct tps6598x *tps, struct typec_partner_desc *desc)
{
	struct cd321x_test_ctx *ctx = cd321x_test_ctx(tps);

	ctx->adds++;
	if (ctx->add_error)
		return ERR_PTR(ctx->add_error);
	return (struct typec_partner *)&ctx->partner_token;
}

static void cd321x_test_identity(struct tps6598x *tps)
{
	cd321x_test_ctx(tps)->identities++;
}

static void cd321x_test_changed(struct tps6598x *tps)
{
	cd321x_test_ctx(tps)->changed++;
}

static int cd321x_test_init(struct kunit *test)
{
	struct cd321x_test_ctx *ctx;

	ctx = kunit_kzalloc(test, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;
	ctx->cd.tps.dev = kunit_device_register(test, "cd321x-transition-test");
	if (IS_ERR(ctx->cd.tps.dev))
		return PTR_ERR(ctx->cd.tps.dev);
	mutex_init(&ctx->cd.tps.lock);
	INIT_DELAYED_WORK(&ctx->cd.update_work, cd321x_update_work);
	ctx->role = USB_ROLE_HOST;
	ctx->cd.port_altmode_dp = (struct typec_altmode *)&ctx->dp_token;
	ctx->cd.port_altmode_tbt = (struct typec_altmode *)&ctx->tbt_token;
	ctx->cd.tbt_switch = (struct typec_thunderbolt_switch *)&ctx->tbt_token;
	test->priv = ctx;
	kunit_activate_static_stub(test, cd321x_role_get, cd321x_test_role_get);
	kunit_activate_static_stub(test, cd321x_role_set, cd321x_test_role_set);
	kunit_activate_static_stub(test, cd321x_mux_call, cd321x_test_mux);
	kunit_activate_static_stub(test, cd321x_cio_call, cd321x_test_cio);
	kunit_activate_static_stub(test, cd321x_orientation_set, cd321x_test_orientation);
	kunit_activate_static_stub(test, cd321x_properties, cd321x_test_properties);
	kunit_activate_static_stub(test, cd321x_partner_remove, cd321x_test_remove);
	kunit_activate_static_stub(test, cd321x_partner_add, cd321x_test_add);
	kunit_activate_static_stub(test, cd321x_partner_identity, cd321x_test_identity);
	kunit_activate_static_stub(test, cd321x_changed, cd321x_test_changed);
	return 0;
}

static struct cd321x_status cd321x_test_usb4(void)
{
	struct cd321x_status st = {
		.status = TPS_STATUS_PLUG_PRESENT,
		.pwr_status = FIELD_PREP(TPS_POWER_STATUS_TYPEC_CURRENT_MASK,
					TYPEC_PWR_MODE_PD),
		.data_status = TPS_DATA_STATUS_DATA_CONNECTION |
			TPS_DATA_STATUS_USB2_CONNECTION | CD321X_DATA_STATUS_USB4_CONNECTION,
	};

	return st;
}

static struct cd321x_status cd321x_test_dp(void)
{
	struct cd321x_status st = cd321x_test_usb4();

	st.data_status = TPS_DATA_STATUS_DATA_CONNECTION | TPS_DATA_STATUS_USB2_CONNECTION |
		TPS_DATA_STATUS_DP_CONNECTION | CD321X_DATA_STATUS_HPD_LEVEL |
		FIELD_PREP(TPS_DATA_STATUS_DP_PIN_ASSIGNMENT_MASK, 1); /* assignment C */
	return st;
}

static struct cd321x_apply_result
cd321x_test_apply(struct cd321x_test_ctx *ctx, const struct cd321x_status *st)
{
	struct cd321x_apply_result result;

	mutex_lock(&ctx->cd.tps.lock);
	result = cd321x_typec_update_mode(&ctx->cd.tps, st);
	mutex_unlock(&ctx->cd.tps.lock);
	return result;
}

static void cd321x_test_none_failure(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();
	struct cd321x_apply_result r;

	/* An injected API error, not a claim that the per-port provider emits it. */
	ctx->role_ret[0] = -EIO;
	r = cd321x_test_apply(ctx, &st);
	KUNIT_EXPECT_EQ(test, r.error, -EIO);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 0);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 0);
	KUNIT_EXPECT_FALSE(test, r.usb2_fallback);
	KUNIT_EXPECT_FALSE(test, ctx->cd.applied_valid);
}

static void cd321x_test_off_failure(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();
	struct cd321x_apply_result r;

	ctx->cio_ret[0] = -EBUSY;
	r = cd321x_test_apply(ctx, &st);
	KUNIT_EXPECT_EQ(test, r.error, -EBUSY);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_NONE);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 0);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 1);
	KUNIT_EXPECT_FALSE(test, r.usb2_fallback);
}

static void cd321x_test_mux_failure_fallback(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();
	struct cd321x_apply_result r;

	ctx->mux_ret[0] = -EINVAL;
	r = cd321x_test_apply(ctx, &st);
	KUNIT_EXPECT_EQ(test, r.error, -EINVAL);
	KUNIT_EXPECT_TRUE(test, r.usb2_fallback);
	KUNIT_EXPECT_EQ(test, r.cleanup_error, 0);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 2); /* OFF, cleanup OFF; no start */
	KUNIT_EXPECT_MEMEQ(test, ctx->order, "normormm", 8);
	KUNIT_EXPECT_EQ(test, ctx->mux_mode[1], (unsigned long)TYPEC_STATE_SAFE);
	KUNIT_EXPECT_EQ(test, ctx->mux_mode[2], (unsigned long)TYPEC_MODE_USB2);
	KUNIT_EXPECT_TRUE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->cd.state.mode, (unsigned long)TYPEC_MODE_USB2);
	KUNIT_EXPECT_PTR_EQ(test, ctx->cd.state.data, NULL);
}

static void cd321x_test_start_failure_retry(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();
	struct cd321x_apply_result r;

	ctx->cio_ret[1] = -ETIMEDOUT;
	r = cd321x_test_apply(ctx, &st);
	KUNIT_EXPECT_EQ(test, r.error, -ETIMEDOUT);
	KUNIT_EXPECT_TRUE(test, r.usb2_fallback);
	KUNIT_EXPECT_MEMEQ(test, ctx->order, "normcormm", 9);
	KUNIT_EXPECT_NE(test, ctx->cd.state.mode, (unsigned long)TYPEC_MODE_USB4);
	/* An identical ordinary PD snapshot must attempt the requested target. */
	r = cd321x_test_apply(ctx, &st);
	KUNIT_EXPECT_EQ(test, r.error, 0);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 5);
	KUNIT_EXPECT_EQ(test, ctx->cd.state.mode, (unsigned long)TYPEC_MODE_USB4);
	KUNIT_EXPECT_PTR_EQ(test, ctx->cd.state.data, NULL);
}

static void cd321x_test_cleanup_failure(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();
	struct cd321x_apply_result r;

	ctx->cio_ret[1] = -EIO;
	ctx->cio_ret[2] = -EBUSY;
	r = cd321x_test_apply(ctx, &st);
	KUNIT_EXPECT_EQ(test, r.error, -EIO);
	KUNIT_EXPECT_EQ(test, r.cleanup_error, -EBUSY);
	KUNIT_EXPECT_FALSE(test, r.usb2_fallback);
	KUNIT_EXPECT_FALSE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 1);
}

static void cd321x_test_fallback_mux_error(struct kunit *test, int failed_call)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();
	struct cd321x_apply_result r;

	ctx->cio_ret[1] = -EIO;
	ctx->mux_ret[failed_call] = -EINVAL;
	r = cd321x_test_apply(ctx, &st);
	KUNIT_EXPECT_EQ(test, r.error, -EIO);
	KUNIT_EXPECT_EQ(test, r.cleanup_error, -EINVAL);
	KUNIT_EXPECT_FALSE(test, r.usb2_fallback);
	KUNIT_EXPECT_FALSE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, failed_call + 1);
}

static void cd321x_test_fallback_safe_failure(struct kunit *test)
{
	cd321x_test_fallback_mux_error(test, 1);
}

static void cd321x_test_fallback_usb2_failure(struct kunit *test)
{
	cd321x_test_fallback_mux_error(test, 2);
}

static void cd321x_test_no_host_usb2(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();
	struct cd321x_apply_result r;

	ctx->cd.tbt_switch = NULL;
	r = cd321x_test_apply(ctx, &st);
	KUNIT_EXPECT_EQ(test, r.error, 0);
	KUNIT_EXPECT_EQ(test, ctx->cd.state.mode, (unsigned long)TYPEC_MODE_USB2);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 1);
	KUNIT_EXPECT_EQ(test, ctx->cio[0].state, TYPEC_THUNDERBOLT_SWITCH_OFF);
}

static void cd321x_test_usb4_cache_key(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 1);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 2);
	st.usb4_status.eudo = cpu_to_le32(1);
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 2);
	st.data_status |= TPS_DATA_STATUS_ACTIVE_LINK_TRAIN;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 3);
	st.status |= TPS_STATUS_PLUG_UPSIDE_DOWN;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 4);
}

static void cd321x_test_tbt_cache_key(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	st.data_status &= ~CD321X_DATA_STATUS_USB4_CONNECTION;
	st.data_status |= TPS_DATA_STATUS_TBT_CONNECTION;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 1);
	st.intel_vid_status.enter_vdo = cpu_to_le16(1);
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	st.intel_vid_status.device_mode = cpu_to_le16(1);
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	st.data_status |= TPS_DATA_STATUS_ACTIVE_CABLE;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 4);
}

static void cd321x_test_dp_fast_update(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_dp();

	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	ctx->role = USB_ROLE_HOST;
	st.data_status |= CD321X_DATA_STATUS_HPD_IRQ;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_EQ(test, ctx->role_calls, 1);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 1);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 2);
	KUNIT_EXPECT_TRUE(test, ctx->dp_status[1] & DP_STATUS_IRQ_HPD);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_HOST);
	KUNIT_EXPECT_EQ(test, ctx->orientation_calls, 1);
}

static void cd321x_test_irq_failed_then_low_replay(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_dp();

	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	ctx->mux_ret[1] = -EIO;
	st.data_status |= CD321X_DATA_STATUS_HPD_IRQ;
	KUNIT_EXPECT_EQ(test, cd321x_test_apply(ctx, &st).error, -EIO);
	KUNIT_EXPECT_TRUE(test, ctx->cd.hpd_irq_pending);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_asserted);
	st.data_status &= ~CD321X_DATA_STATUS_HPD_IRQ;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_TRUE(test, ctx->dp_status[2] & DP_STATUS_IRQ_HPD);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_pending);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_asserted);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 1);
}

static void cd321x_test_irq_high_dedup_rearm(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_dp();

	st.data_status |= CD321X_DATA_STATUS_HPD_IRQ;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_FALSE(test, ctx->dp_status[1] & DP_STATUS_IRQ_HPD);
	st.data_status &= ~CD321X_DATA_STATUS_HPD_IRQ;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	st.data_status |= CD321X_DATA_STATUS_HPD_IRQ;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_TRUE(test, ctx->dp_status[3] & DP_STATUS_IRQ_HPD);
}

static void cd321x_test_irq_failed_high_retry(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_dp();

	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	ctx->mux_ret[1] = -EIO;
	st.data_status |= CD321X_DATA_STATUS_HPD_IRQ;
	KUNIT_EXPECT_EQ(test, cd321x_test_apply(ctx, &st).error, -EIO);
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_TRUE(test, ctx->dp_status[2] & DP_STATUS_IRQ_HPD);
	KUNIT_EXPECT_TRUE(test, ctx->cd.hpd_irq_asserted);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_pending);
}

static void cd321x_test_hpd_low_clears(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_dp();

	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	ctx->mux_ret[1] = -EIO;
	st.data_status |= CD321X_DATA_STATUS_HPD_IRQ;
	KUNIT_EXPECT_EQ(test, cd321x_test_apply(ctx, &st).error, -EIO);
	st.data_status &= ~CD321X_DATA_STATUS_HPD_LEVEL;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_FALSE(test, ctx->dp_status[2] & DP_STATUS_IRQ_HPD);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_pending);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_asserted);
}

static void cd321x_test_dp_fallback_keeps_irq(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_dp();
	struct cd321x_apply_result r;

	ctx->mux_ret[0] = -EIO;
	st.data_status |= CD321X_DATA_STATUS_HPD_IRQ;
	r = cd321x_test_apply(ctx, &st);
	KUNIT_EXPECT_TRUE(test, r.usb2_fallback);
	KUNIT_EXPECT_TRUE(test, ctx->cd.hpd_irq_pending);
	st.data_status &= ~CD321X_DATA_STATUS_HPD_IRQ;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_TRUE(test, ctx->dp_status[3] & DP_STATUS_IRQ_HPD);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_pending);
}

static void cd321x_test_set_partner(struct cd321x_test_ctx *ctx)
{
	ctx->cd.tps.partner = (struct typec_partner *)&ctx->partner_token;
}

static void cd321x_test_work(struct cd321x_test_ctx *ctx,
			     const struct cd321x_status *st)
{
	ctx->cd.update_status = *st;
	/* Deliberately execute the real worker; do not schedule asynchronous IO. */
	cd321x_update_work(&ctx->cd.update_work.work);
}

static void cd321x_test_partner_change_without_edge(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	cd321x_test_set_partner(ctx);
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	ctx->role = USB_ROLE_HOST;
	ctx->order_len = 0;
	st.partner_identity.id_header = 1;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_MEMEQ(test, ctx->order, "normuormch", 10);
	KUNIT_EXPECT_EQ(test, ctx->removes, 1);
	KUNIT_EXPECT_EQ(test, ctx->adds, 1);
	KUNIT_EXPECT_EQ(test, cd321x_test_mux_count(ctx, TYPEC_STATE_SAFE), 1);
	KUNIT_EXPECT_EQ(test, ctx->cd.cur_partner_identity.id_header, 1U);
	KUNIT_EXPECT_FALSE(test, ctx->cd.reset_pending);
}

static void cd321x_test_reset_failure_latched(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	cd321x_test_set_partner(ctx);
	st.status_changed = TPS_STATUS_PLUG_PRESENT;
	ctx->cio_ret[0] = -EBUSY;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_TRUE(test, ctx->cd.reset_pending);
	KUNIT_EXPECT_EQ(test, ctx->cd.update_status.status_changed, 0U);
	KUNIT_EXPECT_EQ(test, ctx->removes, 0);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 0);
	/* Reuse the consumed snapshot: no plug edge remains, reset must retry. */
	st = ctx->cd.update_status;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_FALSE(test, ctx->cd.reset_pending);
	KUNIT_EXPECT_EQ(test, ctx->removes, 1);
	KUNIT_EXPECT_EQ(test, ctx->adds, 1);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_HOST);
}

static void cd321x_test_worker_none_failure(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	cd321x_test_set_partner(ctx);
	st.status_changed = TPS_STATUS_PLUG_PRESENT;
	ctx->role_ret[0] = -EIO;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_TRUE(test, ctx->cd.reset_pending);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 0);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 0);
	KUNIT_EXPECT_EQ(test, ctx->removes, 0);
	KUNIT_EXPECT_EQ(test, ctx->properties, 0);
	KUNIT_EXPECT_EQ(test, cd321x_test_mux_count(ctx, TYPEC_STATE_SAFE), 0);
}

static void cd321x_test_partner_register_rollback(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	ctx->cd.cur_partner_identity.id_header = 1;
	st.partner_identity.id_header = 2;
	ctx->add_error = -ENOMEM;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_EQ(test, ctx->cd.cur_partner_identity.id_header, 1U);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 0);
	KUNIT_EXPECT_EQ(test, ctx->identities, 0);
	ctx->add_error = 0;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_EQ(test, ctx->cd.cur_partner_identity.id_header, 2U);
	KUNIT_EXPECT_EQ(test, ctx->adds, 2);
	KUNIT_EXPECT_EQ(test, ctx->identities, 1);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 1);
}

static void cd321x_test_role_restore_retry(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	cd321x_test_set_partner(ctx);
	ctx->role_ret[1] = -EIO;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_NONE);
	KUNIT_EXPECT_TRUE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->changed, 0);
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_HOST);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 1);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 2);
	KUNIT_EXPECT_EQ(test, ctx->changed, 1);
}

static void cd321x_test_no_usb_bits_no_host(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	cd321x_test_set_partner(ctx);
	st.data_status &= ~TPS_DATA_STATUS_USB2_CONNECTION;
	ctx->cio_ret[1] = -EIO;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_NONE);
	KUNIT_EXPECT_EQ(test, ctx->cd.state.mode, (unsigned long)TYPEC_MODE_USB2);
}

static void cd321x_test_device_role_fallback(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	cd321x_test_set_partner(ctx);
	st.data_status |= TPS_DATA_STATUS_USB_DATA_ROLE;
	ctx->cio_ret[1] = -EIO;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_DEVICE);
	KUNIT_EXPECT_EQ(test, ctx->cd.state.mode, (unsigned long)TYPEC_MODE_USB2);
}

static void cd321x_test_disconnect(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = {};

	cd321x_test_set_partner(ctx);
	ctx->cd.hpd_irq_pending = true;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_MEMEQ(test, ctx->order, "normu", 5);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_NONE);
	KUNIT_EXPECT_PTR_EQ(test, ctx->cd.tps.partner, NULL);
	KUNIT_EXPECT_EQ(test, ctx->cd.state.mode, (unsigned long)TYPEC_STATE_SAFE);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_pending);
	KUNIT_EXPECT_EQ(test, ctx->adds, 0);
	KUNIT_EXPECT_EQ(test, cd321x_test_mux_count(ctx, TYPEC_STATE_SAFE), 1);
}

static void cd321x_test_invalid_pin(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_dp();

	st.data_status |= TPS_DATA_STATUS_DP_PIN_ASSIGNMENT_MASK;
	st.data_status |= TPS_DATA_STATUS_USB3_CONNECTION; /* assignment 7 is invalid */
	KUNIT_EXPECT_EQ(test, cd321x_test_apply(ctx, &st).error, -EINVAL);
	KUNIT_EXPECT_EQ(test, ctx->role_calls, 0);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 0);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 0);
}

static void cd321x_test_orientation_failure_retry(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();
	struct cd321x_apply_result r;

	ctx->orientation_ret[0] = -EIO;
	r = cd321x_test_apply(ctx, &st);
	KUNIT_EXPECT_EQ(test, r.error, -EIO);
	KUNIT_EXPECT_FALSE(test, r.usb2_fallback);
	KUNIT_EXPECT_FALSE(test, r.orientation_set);
	KUNIT_EXPECT_MEMEQ(test, ctx->order, "nor", 3);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 0);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 1);
	KUNIT_EXPECT_FALSE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->accepted_orientation, TYPEC_ORIENTATION_NONE);
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_EQ(test, ctx->orientation_calls, 2);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 1);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 3);
	KUNIT_EXPECT_TRUE(test, ctx->cd.applied_valid);
}

static void cd321x_test_worker_orientation_retry(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	cd321x_test_set_partner(ctx);
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	ctx->role = USB_ROLE_HOST;
	ctx->orientation_ret[1] = -EIO;
	ctx->order_len = 0;
	st.status |= TPS_STATUS_PLUG_UPSIDE_DOWN;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_MEMEQ(test, ctx->order, "nor", 3);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_NONE);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 1);
	KUNIT_EXPECT_FALSE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->cd.applied_cio.orientation, TYPEC_ORIENTATION_NORMAL);
	KUNIT_EXPECT_EQ(test, ctx->accepted_orientation, TYPEC_ORIENTATION_NORMAL);
	KUNIT_EXPECT_EQ(test, ctx->changed, 0);
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_EQ(test, ctx->orientation_calls, 3);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 2);
	KUNIT_EXPECT_EQ(test, ctx->cio_calls, 5);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_HOST);
	KUNIT_EXPECT_TRUE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->cd.applied_cio.orientation, TYPEC_ORIENTATION_REVERSE);
	KUNIT_EXPECT_EQ(test, ctx->changed, 1);
}

static void cd321x_test_worker_safe_failure_retry(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	cd321x_test_set_partner(ctx);
	ctx->cd.hpd_irq_pending = true;
	ctx->cd.hpd_irq_asserted = true;
	ctx->mux_ret[0] = -EIO;
	st.status_changed = TPS_STATUS_PLUG_PRESENT;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_MEMEQ(test, ctx->order, "norm", 4);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 1); /* one real SAFE request */
	KUNIT_EXPECT_EQ(test, cd321x_test_mux_count(ctx, TYPEC_STATE_SAFE), 1);
	KUNIT_EXPECT_TRUE(test, ctx->cd.reset_pending);
	KUNIT_EXPECT_TRUE(test, ctx->cd.hpd_irq_pending);
	KUNIT_EXPECT_TRUE(test, ctx->cd.hpd_irq_asserted);
	KUNIT_EXPECT_FALSE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->removes, 0);
	KUNIT_EXPECT_EQ(test, ctx->adds, 0);
	KUNIT_EXPECT_EQ(test, ctx->properties, 0);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_NONE);
	st = ctx->cd.update_status; /* consumed edge must not suppress the retry */
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_FALSE(test, ctx->cd.reset_pending);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_pending);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_asserted);
	KUNIT_EXPECT_EQ(test, cd321x_test_mux_count(ctx, TYPEC_STATE_SAFE), 2);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 3); /* failed SAFE, SAFE, USB4; no duplicate */
	KUNIT_EXPECT_EQ(test, ctx->removes, 1);
	KUNIT_EXPECT_EQ(test, ctx->adds, 1);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_HOST);
}

static void cd321x_test_reset_orientation_failure_retry(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	cd321x_test_set_partner(ctx);
	ctx->cd.hpd_irq_pending = true;
	ctx->orientation_ret[0] = -EIO;
	st.status_changed = TPS_STATUS_PLUG_PRESENT;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_TRUE(test, ctx->cd.reset_pending);
	KUNIT_EXPECT_TRUE(test, ctx->cd.hpd_irq_pending);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 0);
	KUNIT_EXPECT_EQ(test, ctx->removes, 0);
	KUNIT_EXPECT_EQ(test, ctx->adds, 0);
	KUNIT_EXPECT_PTR_EQ(test, ctx->cd.tps.partner,
			    (struct typec_partner *)&ctx->partner_token);
	st = ctx->cd.update_status;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_FALSE(test, ctx->cd.reset_pending);
	KUNIT_EXPECT_EQ(test, cd321x_test_mux_count(ctx, TYPEC_STATE_SAFE), 1);
	KUNIT_EXPECT_EQ(test, ctx->removes, 1);
	KUNIT_EXPECT_EQ(test, ctx->orientation_calls, 3);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_HOST);
}

static void cd321x_test_disconnect_orientation_retry(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = {};

	cd321x_test_set_partner(ctx);
	ctx->orientation_ret[0] = -EIO;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_TRUE(test, ctx->cd.reset_pending);
	KUNIT_EXPECT_EQ(test, ctx->orientation[0], TYPEC_ORIENTATION_NONE);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 0);
	KUNIT_EXPECT_EQ(test, ctx->removes, 0);
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_FALSE(test, ctx->cd.reset_pending);
	KUNIT_EXPECT_TRUE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->cd.applied_cio.orientation, TYPEC_ORIENTATION_NONE);
	KUNIT_EXPECT_EQ(test, cd321x_test_mux_count(ctx, TYPEC_STATE_SAFE), 1);
	KUNIT_EXPECT_EQ(test, ctx->orientation_calls, 2);
	KUNIT_EXPECT_EQ(test, ctx->removes, 1);
}

static void cd321x_test_dp_orientation_failure_keeps_irq(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_dp();

	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	st.status |= TPS_STATUS_PLUG_UPSIDE_DOWN;
	st.data_status |= CD321X_DATA_STATUS_HPD_IRQ;
	ctx->orientation_ret[1] = -EIO;
	KUNIT_EXPECT_EQ(test, cd321x_test_apply(ctx, &st).error, -EIO);
	KUNIT_EXPECT_TRUE(test, ctx->cd.hpd_irq_pending);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_asserted);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 1);
	st.data_status &= ~CD321X_DATA_STATUS_HPD_IRQ;
	KUNIT_ASSERT_EQ(test, cd321x_test_apply(ctx, &st).error, 0);
	KUNIT_EXPECT_TRUE(test, ctx->dp_status[1] & DP_STATUS_IRQ_HPD);
	KUNIT_EXPECT_FALSE(test, ctx->cd.hpd_irq_pending);
	KUNIT_EXPECT_EQ(test, ctx->cd.applied_cio.orientation, TYPEC_ORIENTATION_REVERSE);
}

static void cd321x_test_fallback_orientation_failure_retry(struct kunit *test)
{
	struct cd321x_test_ctx *ctx = test->priv;
	struct cd321x_status st = cd321x_test_usb4();

	cd321x_test_set_partner(ctx);
	ctx->cio_ret[1] = -EIO;
	ctx->orientation_ret[1] = -EBUSY;
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_NONE);
	KUNIT_EXPECT_EQ(test, ctx->mux_calls, 1);
	KUNIT_EXPECT_FALSE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->changed, 0);
	cd321x_test_work(ctx, &st);
	KUNIT_EXPECT_EQ(test, ctx->role, USB_ROLE_HOST);
	KUNIT_EXPECT_TRUE(test, ctx->cd.applied_valid);
	KUNIT_EXPECT_EQ(test, ctx->cd.state.mode, (unsigned long)TYPEC_MODE_USB4);
	KUNIT_EXPECT_EQ(test, ctx->orientation_calls, 3);
	KUNIT_EXPECT_EQ(test, ctx->changed, 1);
}

static struct kunit_case cd321x_transition_cases[] = {
	KUNIT_CASE(cd321x_test_none_failure),
	KUNIT_CASE(cd321x_test_off_failure),
	KUNIT_CASE(cd321x_test_mux_failure_fallback),
	KUNIT_CASE(cd321x_test_start_failure_retry),
	KUNIT_CASE(cd321x_test_cleanup_failure),
	KUNIT_CASE(cd321x_test_fallback_safe_failure),
	KUNIT_CASE(cd321x_test_fallback_usb2_failure),
	KUNIT_CASE(cd321x_test_no_host_usb2),
	KUNIT_CASE(cd321x_test_usb4_cache_key),
	KUNIT_CASE(cd321x_test_tbt_cache_key),
	KUNIT_CASE(cd321x_test_dp_fast_update),
	KUNIT_CASE(cd321x_test_irq_failed_then_low_replay),
	KUNIT_CASE(cd321x_test_irq_high_dedup_rearm),
	KUNIT_CASE(cd321x_test_irq_failed_high_retry),
	KUNIT_CASE(cd321x_test_hpd_low_clears),
	KUNIT_CASE(cd321x_test_dp_fallback_keeps_irq),
	KUNIT_CASE(cd321x_test_partner_change_without_edge),
	KUNIT_CASE(cd321x_test_reset_failure_latched),
	KUNIT_CASE(cd321x_test_worker_none_failure),
	KUNIT_CASE(cd321x_test_partner_register_rollback),
	KUNIT_CASE(cd321x_test_role_restore_retry),
	KUNIT_CASE(cd321x_test_no_usb_bits_no_host),
	KUNIT_CASE(cd321x_test_device_role_fallback),
	KUNIT_CASE(cd321x_test_disconnect),
	KUNIT_CASE(cd321x_test_invalid_pin),
	KUNIT_CASE(cd321x_test_orientation_failure_retry),
	KUNIT_CASE(cd321x_test_worker_orientation_retry),
	KUNIT_CASE(cd321x_test_worker_safe_failure_retry),
	KUNIT_CASE(cd321x_test_reset_orientation_failure_retry),
	KUNIT_CASE(cd321x_test_disconnect_orientation_retry),
	KUNIT_CASE(cd321x_test_dp_orientation_failure_keeps_irq),
	KUNIT_CASE(cd321x_test_fallback_orientation_failure_retry),
	{}
};

static struct kunit_suite cd321x_transition_suite = {
	.name = "cd321x-transition",
	.init = cd321x_test_init,
	.test_cases = cd321x_transition_cases,
};

kunit_test_suite(cd321x_transition_suite);
