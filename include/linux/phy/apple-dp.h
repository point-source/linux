/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _LINUX_PHY_APPLE_DP_H
#define _LINUX_PHY_APPLE_DP_H

#include <linux/types.h>

enum apple_dp_step {
	APPLE_DP_ARM,
	APPLE_DP_CLOCK,
	APPLE_DP_REARM,
	APPLE_DP_EVENTS,
};

/* EVENTS returns the pending input bits. Other steps return zero on success. */
int apple_dp_prepare(enum apple_dp_step step, bool hbr3);

#endif
