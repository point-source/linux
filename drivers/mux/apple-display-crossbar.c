// SPDX-License-Identifier: GPL-2.0-only OR MIT
/*
 * Apple Silicon Display Crossbar multiplexer driver
 *
 * Copyright (C) Asahi Linux Contributors
 *
 * Author: Sven Peter <sven@svenpeter.dev>
 */

#include <linux/bitmap.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/list.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/mux/apple-display-crossbar.h>
#include <linux/mux/consumer.h>
#include <linux/mux/driver.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_graph.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/rwsem.h>

/*
 * T602x register interface is cleary different so most of the names below are
 * probably wrong.
 */

#define T602X_FIFO_WR_DPTX_CLK_EN 0x000
#define T602X_FIFO_WR_N_CLK_EN 0x004
#define T602X_FIFO_WR_UNK_EN 0x008
#define T602X_REG_00C 0x00c
#define T602X_REG_014 0x014
#define T602X_REG_018 0x018
#define T602X_REG_01C 0x01c
#define T602X_FIFO_RD_PCLK2_EN 0x024
#define T602X_FIFO_RD_N_CLK_EN 0x028
#define T602X_FIFO_RD_UNK_EN 0x02c
#define T602X_REG_030 0x030
#define T602X_REG_034 0x034
#define T602X_REG_038 0x038

#define T602X_REG_804_STAT 0x804 // status of 0x004
#define T602X_REG_810_STAT 0x810 // status of 0x014
#define T602X_REG_81C_STAT 0x81c // status of 0x024

/*
 * T8142 (M5) display crossbar registers (shifted relative to T602x).
 */
#define T8142_FIFO_WR_DPTX_CLK_EN 0x000
#define T8142_FIFO_WR_N_CLK_EN 0x004
#define T8142_FIFO_WR_UNK_EN 0x008
#define T8142_REG_00C 0x00c
#define T8142_FIFO_RD_N_CLK_EN 0x01c
#define T8142_FIFO_RD_UNK_EN2 0x020
#define T8142_OUT_PCLK1_EN 0x024
#define T8142_OUT_N_CLK_EN 0x034
#define T8142_OUT_UNK_EN 0x038
#define T8142_FIFO_RD_UNK_EN 0x03c
#define T8142_MUX_CTRL 0x044
#define T8142_REG_048 0x048
#define T8142_OUT_EN 0x04c

/*
 * T8013, T600x, T8112 dp crossbar registers.
 */

#define FIFO_WR_DPTX_CLK_EN 0x000
#define FIFO_WR_N_CLK_EN 0x004
#define FIFO_WR_UNK_EN 0x008
#define FIFO_RD_PCLK1_EN 0x020
#define FIFO_RD_PCLK2_EN 0x024
#define FIFO_RD_N_CLK_EN 0x028
#define FIFO_RD_UNK_EN 0x02c

#define OUT_PCLK1_EN 0x040
#define OUT_PCLK2_EN 0x044
#define OUT_N_CLK_EN 0x048
#define OUT_UNK_EN 0x04c

#define CROSSBAR_DISPEXT_EN 0x050
#define CROSSBAR_MUX_CTRL 0x060
#define CROSSBAR_MUX_CTRL_DPPHY_SELECT0 GENMASK(23, 20)
#define CROSSBAR_MUX_CTRL_DPIN1_SELECT0 GENMASK(19, 16)
#define CROSSBAR_MUX_CTRL_DPIN0_SELECT0 GENMASK(15, 12)
#define CROSSBAR_MUX_CTRL_DPPHY_SELECT1 GENMASK(11, 8)
#define CROSSBAR_MUX_CTRL_DPIN1_SELECT1 GENMASK(7, 4)
#define CROSSBAR_MUX_CTRL_DPIN0_SELECT1 GENMASK(3, 0)
#define CROSSBAR_ATC_EN 0x070

#define FIFO_WR_DPTX_CLK_EN_STAT 0x800
#define FIFO_WR_N_CLK_EN_STAT 0x804
#define FIFO_RD_PCLK1_EN_STAT 0x820
#define FIFO_RD_PCLK2_EN_STAT 0x824
#define FIFO_RD_N_CLK_EN_STAT 0x828

#define OUT_PCLK1_EN_STAT 0x840
#define OUT_PCLK2_EN_STAT 0x844
#define OUT_N_CLK_EN_STAT 0x848

#define UNK_TUNABLE 0xc00

#define ATC_DPIN0 BIT(0)
#define ATC_DPIN1 BIT(4)
#define ATC_DPPHY BIT(8)

enum { MUX_DPPHY = 0, MUX_DPIN0 = 1, MUX_DPIN1 = 2, MUX_MAX = 3 };
static const char *apple_dpxbar_names[MUX_MAX] = { "dpphy", "dpin0", "dpin1" };

struct apple_dpxbar_hw {
	unsigned int n_ufp;
	u32 tunable;
	const struct mux_control_ops *ops;
};

struct apple_dpxbar_claim {
	struct list_head node;
	struct device *fabric;
	int stream;
};

struct apple_dpxbar {
	struct device *dev;
	struct mux_chip *mux_chip;
	void __iomem *regs;
	const struct apple_dpxbar_hw *hw;
	bool is_t6020;
	int selected_dispext[MUX_MAX];
	unsigned long debug_held;
	struct apple_dpxbar_claim claims[MUX_MAX];
	struct rw_semaphore access;
	bool offline;
	spinlock_t lock;
};

static inline void dpxbar_mask32(struct apple_dpxbar *xbar, u32 reg, u32 mask,
				 u32 set)
{
	u32 value = readl(xbar->regs + reg);
	value &= ~mask;
	value |= set;
	writel(value, xbar->regs + reg);
}

static inline void dpxbar_set32(struct apple_dpxbar *xbar, u32 reg, u32 set)
{
	dpxbar_mask32(xbar, reg, 0, set);
}

static inline void dpxbar_clear32(struct apple_dpxbar *xbar, u32 reg, u32 clear)
{
	dpxbar_mask32(xbar, reg, clear, 0);
}

/*
 * T602x and later: the select fields in T602X_REG_030 and the per-output
 * enable bits (DPPHY = bit 8, DPIN1 = bit 4, DPIN0 = bit 0) follow the
 * CROSSBAR_MUX_CTRL / ATC_* layout of the older crossbars.
 *
 * The DPPHY sequence is the one this driver has always used for DP alt mode
 * and HDMI. The DPIN sequence (USB4 DP tunnelling, the crossbar output that
 * feeds the host router's DP IN adapter) follows register writes observed in
 * m1n1 hypervisor traces of macOS driving a DP tunnel from dispext0 on a
 * T6041: +04, +14 and +24 clear the dispext/output bit, +08, +18, +28 set it,
 * +34 = 0, then +00, +0c, +1c, +38, +2c are set.
 */
static int apple_dpxbar_set_t602x(struct mux_control *mux, int state)
{
	struct apple_dpxbar *dpxbar = mux_chip_priv(mux->chip);
	unsigned int index = mux_control_get_index(mux);
	unsigned long flags;
	unsigned int mux_state;
	unsigned int dispext_bit;
	unsigned int dispext_bit_en;
	u32 mux_mask, mux_set, atc_bit;
	bool dpphy = index == MUX_DPPHY;
	bool enable, was_active, now_active;
	int ret = 0;

	if (state == MUX_IDLE_DISCONNECT) {
		/*
		 * Technically this will select dispext0,0 in the mux control
		 * register. Practically that doesn't matter since everything
		 * else is disabled.
		 */
		mux_state = 0;
		enable = false;
	} else if (state >= 0 && state < 9) {
		dispext_bit = 1 << state;
		dispext_bit_en = 1 << (2 * state);
		mux_state = state;
		enable = true;
	} else {
		return -EINVAL;
	}

	switch (index) {
	case MUX_DPPHY:
		mux_mask = CROSSBAR_MUX_CTRL_DPPHY_SELECT0 |
			   CROSSBAR_MUX_CTRL_DPPHY_SELECT1;
		mux_set = FIELD_PREP(CROSSBAR_MUX_CTRL_DPPHY_SELECT0, mux_state) |
			  FIELD_PREP(CROSSBAR_MUX_CTRL_DPPHY_SELECT1, mux_state);
		atc_bit = ATC_DPPHY;
		break;
	case MUX_DPIN0:
		mux_mask = CROSSBAR_MUX_CTRL_DPIN0_SELECT0 |
			   CROSSBAR_MUX_CTRL_DPIN0_SELECT1;
		mux_set = FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN0_SELECT0, mux_state) |
			  FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN0_SELECT1, mux_state);
		atc_bit = ATC_DPIN0;
		break;
	case MUX_DPIN1:
		mux_mask = CROSSBAR_MUX_CTRL_DPIN1_SELECT0 |
			   CROSSBAR_MUX_CTRL_DPIN1_SELECT1;
		mux_set = FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN1_SELECT0, mux_state) |
			  FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN1_SELECT1, mux_state);
		atc_bit = ATC_DPIN1;
		break;
	default:
		return -EINVAL;
	}

	ret = pm_runtime_resume_and_get(dpxbar->dev);
	if (ret < 0)
		return ret;

	spin_lock_irqsave(&dpxbar->lock, flags);

	/* ensure the selected dispext isn't already used in this crossbar */
	if (enable) {
		for (int i = 0; i < MUX_MAX; ++i) {
			if (i == index)
				continue;
			if (dpxbar->selected_dispext[i] == state) {
				spin_unlock_irqrestore(&dpxbar->lock, flags);
				pm_runtime_put_sync(dpxbar->dev);
				return -EBUSY;
			}
		}
	}

	was_active = dpxbar->selected_dispext[index] >= 0;

	if (dpxbar->selected_dispext[index] >= 0) {
		u32 prev_dispext_bit = 1 << dpxbar->selected_dispext[index];
		u32 prev_dispext_bit_en = 1 << (2 * dpxbar->selected_dispext[index]);

		dpxbar_clear32(dpxbar, T602X_FIFO_RD_UNK_EN, prev_dispext_bit);
		dpxbar_clear32(dpxbar, T602X_FIFO_WR_DPTX_CLK_EN, prev_dispext_bit);
		if (dpphy) {
			dpxbar_clear32(dpxbar, T602X_REG_00C, prev_dispext_bit_en);
			dpxbar_clear32(dpxbar, T602X_REG_01C, ATC_DPPHY);
		} else {
			dpxbar_clear32(dpxbar, T602X_REG_00C, prev_dispext_bit);
			dpxbar_clear32(dpxbar, T602X_REG_01C, atc_bit);
			dpxbar_clear32(dpxbar, T602X_REG_038, atc_bit);
		}

		dpxbar_clear32(dpxbar, T602X_FIFO_WR_UNK_EN, prev_dispext_bit);
		dpxbar_clear32(dpxbar, T602X_REG_018, prev_dispext_bit_en);

		dpxbar_clear32(dpxbar, T602X_FIFO_RD_N_CLK_EN, atc_bit);

		dpxbar_set32(dpxbar, T602X_FIFO_WR_N_CLK_EN, prev_dispext_bit);
		if (dpphy) {
			dpxbar_set32(dpxbar, T602X_REG_014, 0x4);
			dpxbar_set32(dpxbar, FIFO_RD_PCLK1_EN, ATC_DPPHY);
		} else {
			/* Not traced: undo the enable path below. */
			dpxbar_set32(dpxbar, T602X_REG_014, prev_dispext_bit);
			dpxbar_set32(dpxbar, T602X_FIFO_RD_PCLK2_EN, atc_bit);
		}

		dpxbar->selected_dispext[index] = -1;
	}

	if (enable) {
		dpxbar_mask32(dpxbar, T602X_REG_030, mux_mask, mux_set);
		udelay(10);

		dpxbar_clear32(dpxbar, T602X_FIFO_WR_N_CLK_EN, dispext_bit);
		dpxbar_clear32(dpxbar, T602X_REG_014,
			       dpphy ? 0x4 : dispext_bit);

		dpxbar_clear32(dpxbar, T602X_FIFO_RD_PCLK2_EN, atc_bit);

		dpxbar_set32(dpxbar, T602X_FIFO_WR_UNK_EN, dispext_bit);
		dpxbar_set32(dpxbar, T602X_REG_018, dispext_bit_en);

		dpxbar_set32(dpxbar, T602X_FIFO_RD_N_CLK_EN, atc_bit);
		if (!dpphy)
			dpxbar_clear32(dpxbar, T602X_REG_034, ATC_DPPHY);

		dpxbar_set32(dpxbar, T602X_FIFO_WR_DPTX_CLK_EN, dispext_bit);
		dpxbar_set32(dpxbar, T602X_REG_00C, dispext_bit);

		dpxbar_set32(dpxbar, T602X_REG_01C, atc_bit);
		if (dpphy)
			dpxbar_set32(dpxbar, T602X_REG_034, ATC_DPPHY);
		else
			dpxbar_set32(dpxbar, T602X_REG_038, atc_bit);

		dpxbar_set32(dpxbar, T602X_FIFO_RD_UNK_EN, dispext_bit);

		dpxbar->selected_dispext[index] = state;
	}

	now_active = dpxbar->selected_dispext[index] >= 0;
	spin_unlock_irqrestore(&dpxbar->lock, flags);

	if (was_active && !now_active) {
		pm_runtime_put_noidle(dpxbar->dev);
		pm_runtime_put_sync(dpxbar->dev);
	} else if (was_active == now_active) {
		pm_runtime_put_sync(dpxbar->dev);
	}

	if (enable)
		dev_info(dpxbar->dev, "Switched %s to dispext%u,%u\n",
			 apple_dpxbar_names[index], mux_state >> 1,
			 mux_state & 1);
	else
		dev_info(dpxbar->dev, "Switched %s to disconnected state\n",
			 apple_dpxbar_names[index]);

	return ret;
}

static int apple_dpxbar_set_t8142(struct mux_control *mux, int state)
{
	struct apple_dpxbar *dpxbar = mux_chip_priv(mux->chip);
	unsigned int index = mux_control_get_index(mux);
	unsigned long flags;
	unsigned int mux_state;
	unsigned int dispext_bit;
	unsigned int dispext_bit_en;
	unsigned int atc_bit;
	u32 mux_mask, mux_set;
	bool enable, was_active, now_active;
	int ret = 0;

	if (state == MUX_IDLE_DISCONNECT) {
		mux_state = 0;
		enable = false;
	} else if (state >= 0 && state < 9) {
		dispext_bit = 1 << state;
		dispext_bit_en = 1 << (3 * state);
		mux_state = state;
		enable = true;
	} else {
		return -EINVAL;
	}

	switch (index) {
	case MUX_DPPHY:
		mux_mask = CROSSBAR_MUX_CTRL_DPPHY_SELECT0 |
			   CROSSBAR_MUX_CTRL_DPPHY_SELECT1;
		mux_set = FIELD_PREP(CROSSBAR_MUX_CTRL_DPPHY_SELECT0, mux_state) |
			  FIELD_PREP(CROSSBAR_MUX_CTRL_DPPHY_SELECT1, mux_state);
		atc_bit = ATC_DPPHY;
		break;
	case MUX_DPIN0:
		mux_mask = CROSSBAR_MUX_CTRL_DPIN0_SELECT0 |
			   CROSSBAR_MUX_CTRL_DPIN0_SELECT1;
		mux_set = FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN0_SELECT0, mux_state) |
			  FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN0_SELECT1, mux_state);
		atc_bit = ATC_DPIN0;
		break;
	case MUX_DPIN1:
		mux_mask = CROSSBAR_MUX_CTRL_DPIN1_SELECT0 |
			   CROSSBAR_MUX_CTRL_DPIN1_SELECT1;
		mux_set = FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN1_SELECT0, mux_state) |
			  FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN1_SELECT1, mux_state);
		atc_bit = ATC_DPIN1;
		break;
	default:
		return -EINVAL;
	}

	ret = pm_runtime_resume_and_get(dpxbar->dev);
	if (ret < 0)
		return ret;

	spin_lock_irqsave(&dpxbar->lock, flags);

	if (enable) {
		for (int i = 0; i < MUX_MAX; ++i) {
			if (i == index)
				continue;
			if (dpxbar->selected_dispext[i] == state) {
				spin_unlock_irqrestore(&dpxbar->lock, flags);
				pm_runtime_put_sync(dpxbar->dev);
				return -EBUSY;
			}
		}
	}

	was_active = dpxbar->selected_dispext[index] >= 0;

	if (dpxbar->selected_dispext[index] >= 0) {
		u32 prev_dispext_bit = 1 << dpxbar->selected_dispext[index];
		u32 prev_dispext_bit_en = 1 << (3 * dpxbar->selected_dispext[index]);

		dpxbar_clear32(dpxbar, T8142_FIFO_RD_UNK_EN, prev_dispext_bit);
		dpxbar_clear32(dpxbar, T8142_FIFO_WR_DPTX_CLK_EN, prev_dispext_bit);
		dpxbar_clear32(dpxbar, T8142_REG_00C, prev_dispext_bit);
		dpxbar_clear32(dpxbar, T8142_OUT_PCLK1_EN, atc_bit);

		dpxbar_clear32(dpxbar, T8142_FIFO_WR_UNK_EN, prev_dispext_bit);
		dpxbar_clear32(dpxbar, T8142_FIFO_RD_UNK_EN2, prev_dispext_bit_en);
		dpxbar_clear32(dpxbar, T8142_OUT_UNK_EN, atc_bit);

		dpxbar_set32(dpxbar, T8142_FIFO_WR_N_CLK_EN, prev_dispext_bit);
		dpxbar_set32(dpxbar, T8142_FIFO_RD_N_CLK_EN, prev_dispext_bit);
		dpxbar_set32(dpxbar, T8142_OUT_N_CLK_EN, atc_bit);
		dpxbar_clear32(dpxbar, T8142_OUT_EN, atc_bit);

		dpxbar->selected_dispext[index] = -1;
	}

	if (enable) {
		dpxbar_mask32(dpxbar, T8142_MUX_CTRL, mux_mask, mux_set);
		udelay(10);

		dpxbar_clear32(dpxbar, T8142_FIFO_WR_N_CLK_EN, dispext_bit);
		dpxbar_clear32(dpxbar, T8142_FIFO_RD_N_CLK_EN, dispext_bit);
		dpxbar_clear32(dpxbar, T8142_OUT_N_CLK_EN, atc_bit);

		dpxbar_set32(dpxbar, T8142_FIFO_WR_UNK_EN, dispext_bit);
		dpxbar_set32(dpxbar, T8142_FIFO_RD_UNK_EN2, dispext_bit_en);
		dpxbar_set32(dpxbar, T8142_OUT_UNK_EN, atc_bit);
		writel(0, dpxbar->regs + T8142_REG_048);

		dpxbar_set32(dpxbar, T8142_FIFO_WR_DPTX_CLK_EN, dispext_bit);
		dpxbar_set32(dpxbar, T8142_REG_00C, dispext_bit);
		dpxbar_set32(dpxbar, T8142_OUT_PCLK1_EN, atc_bit);
		dpxbar_set32(dpxbar, T8142_OUT_EN, atc_bit);
		dpxbar_set32(dpxbar, T8142_FIFO_RD_UNK_EN, dispext_bit);

		dpxbar->selected_dispext[index] = state;
	}

	now_active = dpxbar->selected_dispext[index] >= 0;
	spin_unlock_irqrestore(&dpxbar->lock, flags);

	if (was_active && !now_active) {
		pm_runtime_put_noidle(dpxbar->dev);
		pm_runtime_put_sync(dpxbar->dev);
	} else if (was_active == now_active) {
		pm_runtime_put_sync(dpxbar->dev);
	}

	if (enable)
		dev_info(dpxbar->dev, "Switched %s to dispext%u,%u\n",
			 apple_dpxbar_names[index], mux_state >> 1,
			 mux_state & 1);
	else
		dev_info(dpxbar->dev, "Switched %s to disconnected state\n",
			 apple_dpxbar_names[index]);

	return ret;
}

static int apple_dpxbar_set(struct mux_control *mux, int state)
{
	struct apple_dpxbar *dpxbar = mux_chip_priv(mux->chip);
	unsigned int index = mux_control_get_index(mux);
	unsigned long flags;
	unsigned int mux_state;
	unsigned int dispext_bit;
	unsigned int dispext_bit_en;
	unsigned int atc_bit;
	bool enable, was_active, now_active;
	int ret = 0;
	u32 mux_mask, mux_set;

	if (state == MUX_IDLE_DISCONNECT) {
		/*
		 * Technically this will select dispext0,0 in the mux control
		 * register. Practically that doesn't matter since everything
		 * else is disabled.
		 */
		mux_state = 0;
		enable = false;
	} else if (state >= 0 && state < 9) {
		dispext_bit = 1 << state;
		dispext_bit_en = 1 << (2 * state);
		mux_state = state;
		enable = true;
	} else {
		return -EINVAL;
	}

	switch (index) {
	case MUX_DPPHY:
		mux_mask = CROSSBAR_MUX_CTRL_DPPHY_SELECT0 |
			   CROSSBAR_MUX_CTRL_DPPHY_SELECT1;
		mux_set =
			FIELD_PREP(CROSSBAR_MUX_CTRL_DPPHY_SELECT0, mux_state) |
			FIELD_PREP(CROSSBAR_MUX_CTRL_DPPHY_SELECT1, mux_state);
		atc_bit = ATC_DPPHY;
		break;
	case MUX_DPIN0:
		mux_mask = CROSSBAR_MUX_CTRL_DPIN0_SELECT0 |
			   CROSSBAR_MUX_CTRL_DPIN0_SELECT1;
		mux_set =
			FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN0_SELECT0, mux_state) |
			FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN0_SELECT1, mux_state);
		atc_bit = ATC_DPIN0;
		break;
	case MUX_DPIN1:
		mux_mask = CROSSBAR_MUX_CTRL_DPIN1_SELECT0 |
			   CROSSBAR_MUX_CTRL_DPIN1_SELECT1;
		mux_set =
			FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN1_SELECT0, mux_state) |
			FIELD_PREP(CROSSBAR_MUX_CTRL_DPIN1_SELECT1, mux_state);
		atc_bit = ATC_DPIN1;
		break;
	default:
		return -EINVAL;
	}

	ret = pm_runtime_resume_and_get(dpxbar->dev);
	if (ret < 0)
		return ret;

	spin_lock_irqsave(&dpxbar->lock, flags);

	/* ensure the selected dispext isn't already used in this crossbar */
	if (enable) {
		for (int i = 0; i < MUX_MAX; ++i) {
			if (i == index)
				continue;
			if (dpxbar->selected_dispext[i] == state) {
				spin_unlock_irqrestore(&dpxbar->lock, flags);
				pm_runtime_put_sync(dpxbar->dev);
				return -EBUSY;
			}
		}
	}

	was_active = dpxbar->selected_dispext[index] >= 0;

	dpxbar_set32(dpxbar, OUT_N_CLK_EN, atc_bit);
	dpxbar_clear32(dpxbar, OUT_UNK_EN, atc_bit);
	dpxbar_clear32(dpxbar, OUT_PCLK1_EN, atc_bit);
	dpxbar_clear32(dpxbar, CROSSBAR_ATC_EN, atc_bit);

	if (dpxbar->selected_dispext[index] >= 0) {
		u32 prev_dispext_bit = 1 << dpxbar->selected_dispext[index];
		u32 prev_dispext_bit_en = 1 << (2 * dpxbar->selected_dispext[index]);

		dpxbar_set32(dpxbar, FIFO_WR_N_CLK_EN, prev_dispext_bit);
		dpxbar_set32(dpxbar, FIFO_RD_N_CLK_EN, prev_dispext_bit);
		dpxbar_clear32(dpxbar, FIFO_WR_UNK_EN, prev_dispext_bit);
		dpxbar_clear32(dpxbar, FIFO_RD_UNK_EN, prev_dispext_bit_en);
		dpxbar_clear32(dpxbar, FIFO_WR_DPTX_CLK_EN, prev_dispext_bit);
		dpxbar_clear32(dpxbar, FIFO_RD_PCLK1_EN, prev_dispext_bit);
		dpxbar_clear32(dpxbar, CROSSBAR_DISPEXT_EN, prev_dispext_bit);

		dpxbar->selected_dispext[index] = -1;
	}

	dpxbar_mask32(dpxbar, CROSSBAR_MUX_CTRL, mux_mask, mux_set);

	if (enable) {
		dpxbar_clear32(dpxbar, FIFO_WR_N_CLK_EN, dispext_bit);
		dpxbar_clear32(dpxbar, FIFO_RD_N_CLK_EN, dispext_bit);
		dpxbar_clear32(dpxbar, OUT_N_CLK_EN, atc_bit);
		dpxbar_set32(dpxbar, FIFO_WR_UNK_EN, dispext_bit);
		dpxbar_set32(dpxbar, FIFO_RD_UNK_EN, dispext_bit_en);
		dpxbar_set32(dpxbar, OUT_UNK_EN, atc_bit);
		dpxbar_set32(dpxbar, FIFO_WR_DPTX_CLK_EN, dispext_bit);
		dpxbar_set32(dpxbar, FIFO_RD_PCLK1_EN, dispext_bit);
		dpxbar_set32(dpxbar, OUT_PCLK1_EN, atc_bit);
		dpxbar_set32(dpxbar, CROSSBAR_ATC_EN, atc_bit);
		dpxbar_set32(dpxbar, CROSSBAR_DISPEXT_EN, dispext_bit);

		/*
		 * Work around some HW quirk:
		 * Without toggling the RD_PCLK enable here the connection
		 * doesn't come up. Testing has shown that a delay of about
		 * 5 usec is required which is doubled here to be on the
		 * safe side.
		 */
		dpxbar_clear32(dpxbar, FIFO_RD_PCLK1_EN, dispext_bit);
		udelay(10);
		dpxbar_set32(dpxbar, FIFO_RD_PCLK1_EN, dispext_bit);

		dpxbar->selected_dispext[index] = state;
	}

	now_active = dpxbar->selected_dispext[index] >= 0;
	spin_unlock_irqrestore(&dpxbar->lock, flags);

	if (was_active && !now_active) {
		pm_runtime_put_noidle(dpxbar->dev);
		pm_runtime_put_sync(dpxbar->dev);
	} else if (was_active == now_active) {
		pm_runtime_put_sync(dpxbar->dev);
	}

	if (enable)
		dev_info(dpxbar->dev, "Switched %s to dispext%u,%u\n",
			 apple_dpxbar_names[index], mux_state >> 1,
			 mux_state & 1);
	else
		dev_info(dpxbar->dev, "Switched %s to disconnected state\n",
			 apple_dpxbar_names[index]);

	return ret;
}

static int apple_dpxbar_runtime_resume(struct device *dev)
{
	struct apple_dpxbar *dpxbar = dev_get_drvdata(dev);

	if (!dpxbar->is_t6020 && !of_device_is_compatible(dev->of_node, "apple,t8142-display-crossbar")) {
		readl(dpxbar->regs + UNK_TUNABLE);
		writel(dpxbar->hw->tunable, dpxbar->regs + UNK_TUNABLE);
		readl(dpxbar->regs + UNK_TUNABLE);
	}

	return 0;
}

static int apple_dpxbar_resume(struct device *dev)
{
	struct apple_dpxbar *dpxbar = dev_get_drvdata(dev);
	int ret;

	if (pm_runtime_status_suspended(dev))
		return 0;

	ret = apple_dpxbar_runtime_resume(dev);
	if (ret)
		return ret;

	for (unsigned int i = 0; i < MUX_MAX; ++i) {
		int state = dpxbar->selected_dispext[i];

		if (state >= 0) {
			ret = dpxbar->hw->ops->set(&dpxbar->mux_chip->mux[i], state);
			if (ret)
				return ret;
		}
	}

	return 0;
}

static const struct dev_pm_ops apple_dpxbar_pm_ops = {
	SYSTEM_SLEEP_PM_OPS(NULL, apple_dpxbar_resume)
	RUNTIME_PM_OPS(NULL, apple_dpxbar_runtime_resume, NULL)
};

static const struct mux_control_ops apple_dpxbar_ops = {
	.set = apple_dpxbar_set,
};

static const struct mux_control_ops apple_dpxbar_t602x_ops = {
	.set = apple_dpxbar_set_t602x,
};

static const struct mux_control_ops apple_dpxbar_t8142_ops = {
	.set = apple_dpxbar_set_t8142,
};

/*
 * Private lab overrides use independent mux claims. Only an output
 * selected through this interface can be released through it:
 *   echo "dpin0 0" > debug_route   route dispext0,0 to the DP IN 0 output
 *   echo "dpin0 off" > debug_route release it again
 * Goes through the mux core, so normal consumers still see a busy mux.
 */
static ssize_t debug_route_store(struct device *dev,
				 struct device_attribute *attr,
				 const char *buf, size_t count)
{
	struct apple_dpxbar *dpxbar = dev_get_drvdata(dev);
	char name[8], arg[8];
	unsigned int idx, state;
	struct mux_control *mux;
	int ret;

	if (sscanf(buf, "%7s %7s", name, arg) != 2)
		return -EINVAL;
	for (idx = 0; idx < MUX_MAX; idx++)
		if (!strcmp(name, apple_dpxbar_names[idx]))
			break;
	if (idx == MUX_MAX)
		return -EINVAL;
	mux = &dpxbar->mux_chip->mux[idx];

	if (!strcmp(arg, "off")) {
		if (!test_and_clear_bit(idx, &dpxbar->debug_held))
			return -EALREADY;
		ret = mux_control_deselect(mux);
		return ret ?: count;
	}

	if (kstrtouint(arg, 0, &state) || state >= dpxbar->hw->n_ufp)
		return -EINVAL;
	if (test_bit(idx, &dpxbar->debug_held))
		return -EBUSY;
	ret = mux_control_try_select(mux, state);
	if (ret)
		return ret;
	set_bit(idx, &dpxbar->debug_held);
	return count;
}

static ssize_t debug_route_show(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	struct apple_dpxbar *dpxbar = dev_get_drvdata(dev);

	return sysfs_emit(buf, "dpphy %d dpin0 %d dpin1 %d held 0x%lx\n",
			  dpxbar->selected_dispext[MUX_DPPHY],
			  dpxbar->selected_dispext[MUX_DPIN0],
			  dpxbar->selected_dispext[MUX_DPIN1],
			  dpxbar->debug_held);
}
static DEVICE_ATTR_RW(debug_route);

static struct attribute *apple_dpxbar_debug_attrs[] = {
	&dev_attr_debug_route.attr,
	NULL
};

static const struct attribute_group apple_dpxbar_debug_group = {
	.attrs = apple_dpxbar_debug_attrs,
};

/*
 * T6040 crossbars on the same SoC bus share the display streams. The
 * mux core serializes each output, but two different outputs can select
 * the same stream concurrently. Reserve it before powering up and keep
 * it reserved until the hardware has disconnected.
 */
static LIST_HEAD(apple_dpxbar_claims);
static DEFINE_MUTEX(apple_dpxbar_claim_lock);

static int apple_dpxbar_set_shared(struct mux_control *mux, int state)
{
	struct apple_dpxbar *xbar = mux_chip_priv(mux->chip);
	struct apple_dpxbar_claim *claim = &xbar->claims[mux_control_get_index(mux)];
	struct apple_dpxbar_claim *other;
	bool enable = state != MUX_IDLE_DISCONNECT;
	int ret;

	/* A mux handle pins the chip allocation, not its managed resources. */
	ACQUIRE(rwsem_read_try, access)(&xbar->access);
	if (ACQUIRE_ERR(rwsem_read_try, &access) || xbar->offline)
		return -ENODEV;

	if (enable) {
		guard(mutex)(&apple_dpxbar_claim_lock);

		list_for_each_entry(other, &apple_dpxbar_claims, node) {
			if (other->fabric == claim->fabric && other->stream == state)
				return -EBUSY;
		}

		/* A previous disconnect may have failed on this output. */
		if (!list_empty(&claim->node))
			return -EBUSY;

		claim->stream = state;
		list_add(&claim->node, &apple_dpxbar_claims);
	}

	ret = xbar->hw->ops->set(mux, state);
	if ((enable && ret < 0) || (!enable && ret >= 0)) {
		guard(mutex)(&apple_dpxbar_claim_lock);

		list_del_init(&claim->node);
	}

	return ret;
}

static const struct mux_control_ops apple_dpxbar_shared_ops = {
	.set = apple_dpxbar_set_shared,
};

/* Require a single, reciprocal path from this connector to peer port 0. */
static struct device_node *apple_dpxbar_peer(struct device_node *connector, u32 index)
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
static struct device *apple_dpxbar_direct(struct device_node *connector)
{
	struct device_node *direct __free(device_node) = NULL;
	struct device_node *port __free(device_node) = NULL;
	struct device_node *phy __free(device_node) = NULL;
	struct device_node *lanes __free(device_node) = NULL;

	if (!of_device_is_available(connector) ||
	    !of_device_is_compatible(connector, "usb-c-connector"))
		return NULL;

	/* Port 3 carries display HPD, port 1 the SuperSpeed lanes. */
	direct = apple_dpxbar_peer(connector, 3);
	if (!of_device_is_available(direct) || !of_device_is_compatible(direct, "apple,dcpext"))
		return NULL;
	port = of_parse_phandle(direct, "apple,typec-connector", 0);
	phy = of_parse_phandle(direct, "phys", 0);
	lanes = apple_dpxbar_peer(connector, 1);
	if (port != connector || !of_device_is_available(lanes) || phy != lanes)
		return NULL;

	return bus_find_device_by_of_node(&platform_bus_type, direct);
}

static struct mux_control *apple_dpxbar_dpin(struct mux_control *source,
					     struct mux_control *phy, unsigned int input)
{
	struct apple_dpxbar *from, *to;

	if (input > 1)
		return ERR_PTR(-EINVAL);
	if (!source || source->chip->ops != &apple_dpxbar_shared_ops ||
	    phy->chip->ops != &apple_dpxbar_shared_ops ||
	    mux_control_get_index(source) != MUX_DPPHY || mux_control_get_index(phy) != MUX_DPPHY)
		return ERR_PTR(-EOPNOTSUPP);

	from = mux_chip_priv(source->chip);
	to = mux_chip_priv(phy->chip);
	if (READ_ONCE(from->offline) || READ_ONCE(to->offline) ||
	    from->claims[MUX_DPPHY].fabric != to->claims[MUX_DPPHY].fabric)
		return ERR_PTR(-ENODEV);

	return &phy->chip->mux[input ? MUX_DPIN1 : MUX_DPIN0];
}

/**
 * apple_dpxbar_get_dpin() - Find the DP IN output on a connector's crossbar
 * @source: Native output of the display engine supplying the stream
 * @connector: Type-C connector of the host router
 * @input: Router input index
 *
 * The native display wiring identifies the target chip. Its stream number
 * belongs to a different display engine and must not be used for the tunnel.
 *
 * Return: A mux control to release with mux_control_put(), or an error pointer.
 */
struct mux_control *apple_dpxbar_get_dpin(struct mux_control *source,
					  struct fwnode_handle *connector,
					  unsigned int input)
{
	struct device *dev __free(put_device) = apple_dpxbar_direct(to_of_node(connector));
	struct mux_control *phy, *dpin;

	if (!dev)
		return ERR_PTR(-ENODEV);
	phy = mux_control_get(dev, "dp-xbar");
	if (IS_ERR(phy))
		return phy;

	/* The reference belongs to the chip shared by both controls. */
	dpin = apple_dpxbar_dpin(source, phy, input);
	if (IS_ERR(dpin))
		mux_control_put(phy);
	return dpin;
}
EXPORT_SYMBOL_GPL(apple_dpxbar_get_dpin);

static void apple_dpxbar_drop_claims(void *data)
{
	struct apple_dpxbar *xbar = data;

	guard(rwsem_write)(&xbar->access);
	WRITE_ONCE(xbar->offline, true);
	for (int i = 0; i < MUX_MAX; i++) {
		struct apple_dpxbar_claim *claim = &xbar->claims[i];
		struct mux_control *mux = &xbar->mux_chip->mux[i];

		/* The mux chip has already been unregistered. */
		if (list_empty(&claim->node))
			continue;
		if (xbar->hw->ops->set(mux, MUX_IDLE_DISCONNECT) < 0)
			dev_warn(xbar->dev, "failed to disconnect output %d\n", i);

		guard(mutex)(&apple_dpxbar_claim_lock);
		list_del_init(&claim->node);
	}
}

static int apple_dpxbar_share_streams(struct apple_dpxbar *xbar, struct device *fabric)
{
	init_rwsem(&xbar->access);
	for (int i = 0; i < MUX_MAX; i++) {
		INIT_LIST_HEAD(&xbar->claims[i].node);
		xbar->claims[i].fabric = fabric;
	}

	xbar->mux_chip->ops = &apple_dpxbar_shared_ops;
	return devm_add_action_or_reset(xbar->dev, apple_dpxbar_drop_claims, xbar);
}

static int apple_dpxbar_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct mux_chip *mux_chip;
	struct apple_dpxbar *dpxbar;
	const struct apple_dpxbar_hw *hw;
	int ret;

	hw = of_device_get_match_data(dev);
	mux_chip = devm_mux_chip_alloc(dev, MUX_MAX, sizeof(*dpxbar));
	if (IS_ERR(mux_chip))
		return PTR_ERR(mux_chip);

	dpxbar = mux_chip_priv(mux_chip);
	mux_chip->ops = hw->ops;
	spin_lock_init(&dpxbar->lock);

	dpxbar->dev = dev;
	dpxbar->mux_chip = mux_chip;
	dpxbar->hw = hw;
	dpxbar->is_t6020 = of_device_is_compatible(dev->of_node, "apple,t6020-display-crossbar");
	dpxbar->regs = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(dpxbar->regs))
		return PTR_ERR(dpxbar->regs);

	if (!dpxbar->is_t6020 &&
	    !of_device_is_compatible(dev->of_node, "apple,t8142-display-crossbar")) {
		readl(dpxbar->regs + UNK_TUNABLE);
		writel(hw->tunable, dpxbar->regs + UNK_TUNABLE);
		readl(dpxbar->regs + UNK_TUNABLE);
	}

	for (unsigned int i = 0; i < MUX_MAX; ++i) {
		mux_chip->mux[i].states = hw->n_ufp;
		mux_chip->mux[i].idle_state = MUX_IDLE_DISCONNECT;
		dpxbar->selected_dispext[i] = -1;
	}

	platform_set_drvdata(pdev, dpxbar);

	pm_runtime_set_active(dev);
	ret = devm_pm_runtime_enable(dev);
	if (ret < 0)
		return ret;

	if (of_device_is_compatible(dev->of_node, "apple,t6040-display-crossbar")) {
		ret = apple_dpxbar_share_streams(dpxbar, dev->parent);
		if (ret)
			return ret;
	}

	ret = devm_mux_chip_register(dev, mux_chip);
	if (ret < 0)
		return ret;

	ret = devm_device_add_group(dev, &apple_dpxbar_debug_group);
	if (ret)
		dev_warn(dev, "debug_route attribute: %d\n", ret);

	return 0;
}

static const struct apple_dpxbar_hw apple_dpxbar_hw_t8103 = {
	.n_ufp = 2,
	.tunable = 0,
	.ops = &apple_dpxbar_ops,
};

static const struct apple_dpxbar_hw apple_dpxbar_hw_t8112 = {
	.n_ufp = 4,
	.tunable = 4278196325,
	.ops = &apple_dpxbar_ops,
};

static const struct apple_dpxbar_hw apple_dpxbar_hw_t6000 = {
	.n_ufp = 9,
	.tunable = 5,
	.ops = &apple_dpxbar_ops,
};

static const struct apple_dpxbar_hw apple_dpxbar_hw_t6020 = {
	.n_ufp = 9,
	.ops = &apple_dpxbar_t602x_ops,
};

static const struct apple_dpxbar_hw apple_dpxbar_hw_t8142 = {
	.n_ufp = 9,
	.ops = &apple_dpxbar_t8142_ops,
};

static const struct of_device_id apple_dpxbar_ids[] = {
	{
		.compatible = "apple,t8103-display-crossbar",
		.data = &apple_dpxbar_hw_t8103,
	},
	{
		.compatible = "apple,t8112-display-crossbar",
		.data = &apple_dpxbar_hw_t8112,
	},
	{
		.compatible = "apple,t6000-display-crossbar",
		.data = &apple_dpxbar_hw_t6000,
	},
	{
		.compatible = "apple,t6020-display-crossbar",
		.data = &apple_dpxbar_hw_t6020,
	},
	{
		.compatible = "apple,t8142-display-crossbar",
		.data = &apple_dpxbar_hw_t8142,
	},
	{}
};
MODULE_DEVICE_TABLE(of, apple_dpxbar_ids);

static struct platform_driver apple_dpxbar_driver = {
	.driver = {
		.name = "apple-display-crossbar",
		.of_match_table	= apple_dpxbar_ids,
		.pm = pm_ptr(&apple_dpxbar_pm_ops),
	},
	.probe = apple_dpxbar_probe,
};
module_platform_driver(apple_dpxbar_driver);

#if IS_ENABLED(CONFIG_MUX_APPLE_DPXBAR_KUNIT_TEST)
#include <kunit/device.h>
#include <kunit/test.h>

struct apple_dpxbar_fake {
	struct mux_control *contender;
	int result;
	int error;
	unsigned int enables;
};

static int apple_dpxbar_fake_set(struct mux_control *mux, int state)
{
	struct apple_dpxbar *xbar = mux_chip_priv(mux->chip);
	struct apple_dpxbar_fake *fake = dev_get_drvdata(xbar->dev);

	if (state != MUX_IDLE_DISCONNECT) {
		fake->enables++;
		if (fake->contender)
			fake->result = mux_control_try_select(fake->contender, state);
	}
	return fake->error;
}

static const struct mux_control_ops apple_dpxbar_fake_ops = {
	.set = apple_dpxbar_fake_set,
};

static const struct apple_dpxbar_hw apple_dpxbar_fake_hw = {
	.n_ufp = 9,
	.ops = &apple_dpxbar_fake_ops,
};

static struct apple_dpxbar *apple_dpxbar_test_chip(struct kunit *test, const char *name,
						   struct device *fabric)
{
	struct apple_dpxbar_fake *fake;
	struct apple_dpxbar *xbar;
	struct mux_chip *chip;
	struct device *dev;

	dev = kunit_device_register_with_driver(test, name, test->priv);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dev);
	fake = devm_kzalloc(dev, sizeof(*fake), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, fake);
	dev_set_drvdata(dev, fake);

	chip = devm_mux_chip_alloc(dev, MUX_MAX, sizeof(*xbar));
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, chip);
	xbar = mux_chip_priv(chip);
	xbar->dev = dev;
	xbar->hw = &apple_dpxbar_fake_hw;
	xbar->mux_chip = chip;
	for (int i = 0; i < MUX_MAX; i++) {
		chip->mux[i].states = xbar->hw->n_ufp;
		chip->mux[i].idle_state = MUX_IDLE_DISCONNECT;
	}
	KUNIT_ASSERT_EQ(test, apple_dpxbar_share_streams(xbar, fabric), 0);
	KUNIT_ASSERT_EQ(test, devm_mux_chip_register(dev, chip), 0);
	return xbar;
}

static void apple_dpxbar_test_contention(struct kunit *test)
{
	struct apple_dpxbar *a = apple_dpxbar_test_chip(test, "tunnel", NULL);
	struct apple_dpxbar *b = apple_dpxbar_test_chip(test, "physical", NULL);
	struct apple_dpxbar *c = apple_dpxbar_test_chip(test, "other", b->dev);
	struct mux_control *in = &a->mux_chip->mux[MUX_DPIN0];
	struct mux_control *phy = &b->mux_chip->mux[MUX_DPPHY];
	struct mux_control *peer = &c->mux_chip->mux[MUX_DPIN1];
	struct apple_dpxbar_fake *first = dev_get_drvdata(a->dev);
	struct apple_dpxbar_fake *second = dev_get_drvdata(b->dev);

	/* Contend from inside the first set, before it has returned. */
	first->contender = phy;
	KUNIT_ASSERT_EQ(test, mux_control_try_select(in, 0), 0);
	KUNIT_EXPECT_EQ(test, first->result, -EBUSY);
	KUNIT_EXPECT_EQ(test, mux_control_try_select(phy, 0), -EBUSY);
	KUNIT_EXPECT_EQ(test, second->enables, 0);
	KUNIT_EXPECT_EQ(test, mux_control_try_select(&a->mux_chip->mux[MUX_DPIN1], 0), -EBUSY);
	KUNIT_ASSERT_EQ(test, mux_control_try_select(peer, 0), 0);
	KUNIT_ASSERT_EQ(test, mux_control_try_select(phy, 2), 0);
	KUNIT_EXPECT_EQ(test, mux_control_deselect(peer), 0);
	KUNIT_EXPECT_EQ(test, mux_control_deselect(phy), 0);
	KUNIT_EXPECT_EQ(test, mux_control_deselect(in), 0);

	KUNIT_ASSERT_EQ(test, mux_control_try_select(phy, 0), 0);
	KUNIT_EXPECT_EQ(test, mux_control_try_select(in, 0), -EBUSY);
	KUNIT_EXPECT_EQ(test, first->enables, 1);
	KUNIT_EXPECT_EQ(test, mux_control_deselect(phy), 0);
}

static void apple_dpxbar_test_failure(struct kunit *test)
{
	struct apple_dpxbar *a = apple_dpxbar_test_chip(test, "first", NULL);
	struct apple_dpxbar *b = apple_dpxbar_test_chip(test, "second", NULL);
	struct mux_control *in = &a->mux_chip->mux[MUX_DPIN1];
	struct mux_control *phy = &b->mux_chip->mux[MUX_DPPHY];
	struct apple_dpxbar_fake *fake = dev_get_drvdata(a->dev);

	fake->error = -EIO;
	KUNIT_EXPECT_EQ(test, mux_control_try_select(in, 4), -EIO);
	KUNIT_ASSERT_EQ(test, mux_control_try_select(phy, 4), 0);
	KUNIT_EXPECT_EQ(test, mux_control_deselect(phy), 0);

	fake->error = 0;
	KUNIT_ASSERT_EQ(test, mux_control_try_select(in, 4), 0);
	fake->error = -EIO;
	KUNIT_EXPECT_EQ(test, mux_control_deselect(in), -EIO);
	KUNIT_EXPECT_EQ(test, mux_control_try_select(phy, 4), -EBUSY);

	/* On selection failure the mux core retries the idle state. */
	fake->error = 0;
	KUNIT_EXPECT_EQ(test, mux_control_try_select(in, 2), -EBUSY);
	KUNIT_ASSERT_EQ(test, mux_control_try_select(phy, 4), 0);
	KUNIT_EXPECT_EQ(test, mux_control_deselect(phy), 0);
}

static void apple_dpxbar_test_remove(struct kunit *test)
{
	struct apple_dpxbar *a = apple_dpxbar_test_chip(test, "old", NULL);
	struct apple_dpxbar *b = apple_dpxbar_test_chip(test, "new", NULL);
	struct mux_control *phy = &b->mux_chip->mux[MUX_DPPHY];

	KUNIT_ASSERT_EQ(test, mux_control_try_select(&a->mux_chip->mux[MUX_DPIN0], 6), 0);
	kunit_device_unregister(test, a->dev);
	KUNIT_ASSERT_EQ(test, mux_control_try_select(phy, 6), 0);
	KUNIT_EXPECT_EQ(test, mux_control_deselect(phy), 0);
}

static void apple_dpxbar_test_dpin(struct kunit *test)
{
	struct apple_dpxbar *a = apple_dpxbar_test_chip(test, "source", NULL);
	struct apple_dpxbar *b = apple_dpxbar_test_chip(test, "target", NULL);
	struct apple_dpxbar *c = apple_dpxbar_test_chip(test, "other", a->dev);
	struct mux_control *source = &a->mux_chip->mux[MUX_DPPHY];
	struct mux_control *phy = &b->mux_chip->mux[MUX_DPPHY];
	struct mux_control *other = &c->mux_chip->mux[MUX_DPPHY];
	struct mux_control *dpin = apple_dpxbar_dpin(source, phy, 0);

	KUNIT_ASSERT_PTR_EQ(test, dpin, &b->mux_chip->mux[MUX_DPIN0]);
	KUNIT_EXPECT_PTR_EQ(test, apple_dpxbar_dpin(source, phy, 1), &b->mux_chip->mux[MUX_DPIN1]);
	KUNIT_EXPECT_PTR_EQ(test, apple_dpxbar_dpin(source, phy, 2), ERR_PTR(-EINVAL));
	KUNIT_EXPECT_PTR_EQ(test, apple_dpxbar_dpin(source, other, 0), ERR_PTR(-ENODEV));
	KUNIT_EXPECT_PTR_EQ(test, apple_dpxbar_dpin(source, dpin, 0), ERR_PTR(-EOPNOTSUPP));
	KUNIT_EXPECT_PTR_EQ(test, apple_dpxbar_dpin(dpin, phy, 0), ERR_PTR(-EOPNOTSUPP));
	KUNIT_EXPECT_PTR_EQ(test, apple_dpxbar_dpin(NULL, phy, 0), ERR_PTR(-EOPNOTSUPP));

	/* Simulate a consumer holding a mux reference across driver removal. */
	get_device(&dpin->chip->dev);
	KUNIT_EXPECT_EQ(test, mux_control_try_select(dpin, 0), 0);
	kunit_device_unregister(test, b->dev);
	KUNIT_EXPECT_PTR_EQ(test, apple_dpxbar_dpin(source, phy, 0), ERR_PTR(-ENODEV));
	KUNIT_EXPECT_EQ(test, mux_control_deselect(dpin), -ENODEV);
	KUNIT_EXPECT_EQ(test, mux_control_try_select(dpin, 1), -ENODEV);
	mux_control_put(dpin);

	KUNIT_ASSERT_EQ(test, mux_control_try_select(source, 0), 0);
	KUNIT_EXPECT_EQ(test, mux_control_deselect(source), 0);
}

static struct kunit_case apple_dpxbar_cases[] = {
	KUNIT_CASE(apple_dpxbar_test_dpin),
	KUNIT_CASE(apple_dpxbar_test_contention),
	KUNIT_CASE(apple_dpxbar_test_failure),
	KUNIT_CASE(apple_dpxbar_test_remove),
	{}
};

static int apple_dpxbar_test_init(struct kunit *test)
{
	test->priv = kunit_driver_create(test, "dpxbar");
	return PTR_ERR_OR_ZERO(test->priv);
}

static struct kunit_suite apple_dpxbar_suite = {
	.name = "apple-display-crossbar",
	.init = apple_dpxbar_test_init,
	.test_cases = apple_dpxbar_cases,
};

kunit_test_suite(apple_dpxbar_suite);
#endif

MODULE_DESCRIPTION("Apple Silicon display crossbar multiplexer driver");
MODULE_AUTHOR("Sven Peter <sven@svenpeter.dev>");
MODULE_LICENSE("GPL v2");
