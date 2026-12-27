// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Copyright The Asahi Linux Contributors */

#ifndef _DRM_APPLE_EPIC_DPAVSERV_H
#define _DRM_APPLE_EPIC_DPAVSERV_H

#include <linux/atomic.h>
#include <linux/completion.h>
#include <linux/spinlock.h>
#include <linux/types.h>

struct drm_edid;
struct apple_epic_service;

struct dcpavserv {
	spinlock_t lock;
	/* Changes on AV service replacement, route changes and display loss. */
	atomic_t generation;
	bool enabled;
	/* A mode probe used this binding or ran before the service arrived. */
	bool probed;
	/* A connected display was probed before its first timing table. */
	bool waiting_for_modes;
	struct completion enable_completion;
	u32 unit;
	struct apple_epic_service *service;
};

static inline void dcpavserv_disconnect(struct dcpavserv *av)
{
	guard(spinlock_irqsave)(&av->lock);
	av->probed = false;
	av->waiting_for_modes = false;
	atomic_inc(&av->generation);
}

const struct drm_edid *dcpavserv_copy_edid(struct dcpavserv *av, u32 *generation);

#endif /* _DRM_APPLE_EPIC_DPAVSERV_H */
