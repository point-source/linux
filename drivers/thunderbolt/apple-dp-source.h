/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef TB_APPLE_DP_SOURCE_H
#define TB_APPLE_DP_SOURCE_H

#include <linux/bits.h>
#include <linux/errno.h>
#include <linux/types.h>

#include "tb.h"

struct apple_dp_limits {
	u16 rate;
	u8 lanes;
};

/* One host input, serialized by the Thunderbolt domain lock. */
struct apple_dp_source {
	u64 cookie;
	struct apple_dp_limits limits;
	bool armed;
	bool consumed;
	bool clock_ready;
};

#define APPLE_DP_IN_HPD_CHANGE BIT(0)
#define APPLE_DP_IN_HPD_IRQ BIT(1)
#define APPLE_DP_IN_HPD_HIGH BIT(2)

/* Only this initial indication has a verified level-event acknowledgment. */
static inline bool apple_dp_source_initial_hpd(const struct apple_dp_source *source,
					     u64 cookie, u32 events, u32 status)
{
	return cookie && source->cookie == cookie && source->armed && !source->consumed &&
	       events == APPLE_DP_IN_HPD_CHANGE &&
	       status == (APPLE_DP_IN_HPD_CHANGE | APPLE_DP_IN_HPD_HIGH);
}

static inline int apple_dp_source_irq_mask(const struct apple_dp_source *source,
					  u64 cookie, u32 events)
{
	if (!cookie || source->cookie != cookie)
		return -ESTALE;
	if (!source->armed || !source->consumed)
		return -EAGAIN;
	if (events & ~APPLE_DP_IN_HPD_IRQ)
		return -EOPNOTSUPP;
	return events & APPLE_DP_IN_HPD_IRQ;
}

static inline int apple_dp_decode_limits(u32 local, u32 remote, struct apple_dp_limits *limits)
{
	u32 lanes = min(tb_dp_cap_get_lanes(local), tb_dp_cap_get_lanes(remote));
	u32 rate = min(tb_dp_cap_get_rate(local), tb_dp_cap_get_rate(remote));

	/* The initial link uses the separate 8b/10b rate and lane fields. */
	if (!lanes || (rate != 5400 && rate != 8100))
		return -ERANGE;

	/* UHBR10 is mandatory for adapters supporting 128b/132b. */
	if ((remote & (DP_COMMON_CAP_UHBR13_5 | DP_COMMON_CAP_UHBR20)) &&
	    !(remote & DP_COMMON_CAP_UHBR10))
		return -ERANGE;

	limits->rate = rate;
	limits->lanes = lanes;
	return 0;
}

static inline bool apple_dp_source_matches(const struct apple_dp_source *source,
					   struct apple_dp_limits limits)
{
	return source->limits.rate == limits.rate && source->limits.lanes == limits.lanes;
}

static inline void apple_dp_source_change(struct apple_dp_source *source, u64 cookie,
					  bool active)
{
	if (!active && source->cookie != cookie)
		return;

	*source = (struct apple_dp_source) { .cookie = active ? cookie : 0 };
}

static inline int apple_dp_source_begin(struct apple_dp_source *source, u64 cookie,
					struct apple_dp_limits limits)
{
	if (!cookie || source->cookie != cookie)
		return -ESTALE;
	if (source->armed || source->consumed)
		return -EALREADY;

	source->armed = true;
	source->limits = limits;
	return 0;
}

/* A failed clock operation may have changed the PHY. Never replay it. */
static inline int apple_dp_source_clock(struct apple_dp_source *source, u64 cookie,
					struct apple_dp_limits limits)
{
	if (!cookie || source->cookie != cookie)
		return -ESTALE;
	if (source->consumed)
		return -EALREADY;
	if (!source->armed)
		return -EAGAIN;

	source->consumed = true;
	if (!apple_dp_source_matches(source, limits))
		return -ENOLINK;
	return 0;
}

#endif
