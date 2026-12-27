/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _LINUX_SOC_APPLE_CIO4_H
#define _LINUX_SOC_APPLE_CIO4_H

#include <linux/types.h>

struct device_node;

enum apple_dp_step {
	APPLE_DP_ARM,
	APPLE_DP_CLOCK,
};

/* Returns a reference to the validated Type-C connector or NULL. */
struct device_node *apple_cio4_dp_get_connector(struct device_node *acio);

/* The router owns the input clock window for the lifetime of the call. */
int apple_cio4_dp_prepare(struct device_node *acio, void __iomem *input,
			  enum apple_dp_step step, bool hbr3);

#endif
