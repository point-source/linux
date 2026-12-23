/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef TB_APPLE_DP_SOURCE_H
#define TB_APPLE_DP_SOURCE_H

#include <linux/errno.h>
#include <linux/types.h>

/* One host input, serialized by the Thunderbolt domain lock. */
struct apple_dp_source {
	u64 cookie;
	bool armed;
	bool consumed;
	bool hbr3;
};

static inline void apple_dp_source_change(struct apple_dp_source *source, u64 cookie,
					  bool active)
{
	if (!active && source->cookie != cookie)
		return;

	*source = (struct apple_dp_source) { .cookie = active ? cookie : 0 };
}

static inline int apple_dp_source_begin(struct apple_dp_source *source, u64 cookie,
					bool hbr3)
{
	if (!cookie || source->cookie != cookie)
		return -ESTALE;
	if (source->armed || source->consumed)
		return -EALREADY;

	source->armed = true;
	source->hbr3 = hbr3;
	return 0;
}

/* A failed clock operation may have changed the PHY. Never replay it. */
static inline int apple_dp_source_clock(struct apple_dp_source *source, u64 cookie,
					bool hbr3)
{
	if (!cookie || source->cookie != cookie)
		return -ESTALE;
	if (source->consumed)
		return -EALREADY;
	if (!source->armed)
		return -EAGAIN;

	source->consumed = true;
	if (source->hbr3 != hbr3)
		return -ENOLINK;
	return 0;
}

#endif
