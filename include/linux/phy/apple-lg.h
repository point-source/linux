/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _LINUX_PHY_APPLE_LG_H
#define _LINUX_PHY_APPLE_LG_H

#include <linux/types.h>

enum apple_lg_step {
	APPLE_LG_ARM,
	APPLE_LG_CLOCK,
	APPLE_LG_REARM,
};

int apple_lg_prepare(enum apple_lg_step step, bool hbr3);

#endif
