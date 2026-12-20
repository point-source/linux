/* SPDX-License-Identifier: GPL-2.0 */
#ifndef TB_APPLE_LG_H
#define TB_APPLE_LG_H
#include <linux/of.h>

extern bool tb_apple_lg;

static inline bool tb_apple_lg_host(struct device *dev)
{
	return tb_apple_lg && of_machine_is_compatible("apple,j614c") &&
	       !strcmp(dev_name(dev), "389f00000.nhi") && dev->parent &&
	       !strcmp(dev_name(dev->parent), "389ac0000.cio");
}

static inline bool tb_apple_lg_router(struct tb_switch *sw)
{
	return tb_apple_lg_host(sw->tb->nhi->dev) && tb_route(sw) == 1 &&
	       sw->vendor == 0x1e && sw->device == 0x1119 &&
	       sw->link_width == TB_LINK_WIDTH_DUAL && sw->link_speed == 20;
}
#endif
