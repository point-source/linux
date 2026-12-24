/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _LINUX_MUX_APPLE_DISPLAY_CROSSBAR_H
#define _LINUX_MUX_APPLE_DISPLAY_CROSSBAR_H

#include <linux/err.h>
#include <linux/kconfig.h>

struct fwnode_handle;
struct mux_control;

#if IS_REACHABLE(CONFIG_MUX_APPLE_DPXBAR)
struct mux_control *apple_dpxbar_get_dpin(struct mux_control *source,
					  struct fwnode_handle *connector,
					  unsigned int input);
#else
static inline struct mux_control *apple_dpxbar_get_dpin(struct mux_control *source,
							struct fwnode_handle *connector,
							unsigned int input)
{
	return ERR_PTR(-EOPNOTSUPP);
}
#endif

#endif
