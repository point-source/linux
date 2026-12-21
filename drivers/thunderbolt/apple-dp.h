/* SPDX-License-Identifier: GPL-2.0 */
#ifndef TB_APPLE_DP_H
#define TB_APPLE_DP_H
#include <linux/of.h>

extern bool tb_apple_dp;

static inline bool tb_apple_dp_host(struct device *dev)
{
	return tb_apple_dp && of_machine_is_compatible("apple,j614c") &&
	       !strcmp(dev_name(dev), "389f00000.nhi") && dev->parent &&
	       !strcmp(dev_name(dev->parent), "389ac0000.cio");
}

#endif
