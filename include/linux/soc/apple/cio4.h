/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _LINUX_SOC_APPLE_CIO4_H
#define _LINUX_SOC_APPLE_CIO4_H

#include <linux/types.h>

enum apple_dp_step {
	APPLE_DP_ARM,
	APPLE_DP_CLOCK,
	APPLE_DP_REARM,
};

int apple_cio4_dp_prepare(enum apple_dp_step step, bool hbr3);

#endif
