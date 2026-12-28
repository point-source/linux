// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Copyright 2021 Alyssa Rosenzweig */

#ifndef __APPLE_DCP_H__
#define __APPLE_DCP_H__

#include <linux/hrtimer.h>
#include <linux/spinlock.h>

#include <drm/drm_atomic.h>
#include <drm/drm_encoder.h>
#include <drm/drm_fourcc.h>

#include "connector.h"
#include "dcp-internal.h"
#include "parser.h"

extern const struct drm_mode_config_funcs apple_mode_config_funcs;

#if IS_ENABLED(CONFIG_KUNIT)
void apple_crtc_atomic_begin(struct drm_crtc *crtc, struct drm_atomic_commit *commit);
bool dcp_tunnel_confirm_mode(struct apple_dcp *dcp, const struct dcp_display_mode *selected,
			     const struct dcp_color_mode *color);
void dcp_replace_modes(struct apple_dcp *dcp, struct dcp_display_mode *modes,
		       unsigned int count);
#endif

struct apple_crtc {
	struct drm_crtc base;
	/* The event, its reference and its sequence are protected by event_lock. */
	struct drm_pending_vblank_event *event;
	u64 event_seq;
	/* Whether @event holds a vblank reference. */
	bool event_vblank_ref;
	bool vsync_disabled;
	/* A link-status retry can leave the CRTC logically active. */
	bool power_failed;

	/* Vblank timing, modelled from swap completions (vblank.c). */
	spinlock_t vblank_lock;
	struct hrtimer vblank_timer;
	bool vblank_enabled;
	/* Whether a completion has placed the grid. */
	bool vblank_synced;
	/* Whether initial measured period lock has succeeded. */
	bool vblank_period_locked;
	/* A vblank timestamp, and the grid's period in ns. */
	ktime_t vblank_base;
	u64 vblank_period;
	/* Where the period measurement started, and frames since. */
	ktime_t vblank_ref;
	u64 vblank_ref_frames;
	/* Presentation time minus its frame's reported vblank timestamp, in ns. */
	s64 vblank_offset;
	/* Last timestamp reported to drm_vblank, to guarantee monotonicity. */
	ktime_t vblank_last_ts;

	/* Active tunnel saved by the display master at system suspend. */
	u64 resume_claim;

	/* Reference to the DCP device owning this CRTC */
	struct platform_device *dcp;
};

#define to_apple_crtc(x) container_of(x, struct apple_crtc, base)

#if IS_ENABLED(CONFIG_KUNIT) && IS_ENABLED(CONFIG_PM_SLEEP)
void apple_resume_tunnel(struct apple_crtc *crtc, u64 claim);
#endif

struct apple_encoder {
	struct drm_encoder base;
};

#define to_apple_encoder(x) container_of(x, struct apple_encoder, base)

int neo_diag_quiesce_unused_host(struct apple_dcp *dcp);
int neo_diag_resume_unused_host(struct apple_dcp *dcp);
int neo_diag_pmgr_order_init(struct apple_dcp *dcp);
int neo_diag_pmgr_order_status(struct apple_dcp *dcp);
void dcp_poweroff(struct platform_device *pdev);
int dcp_poweron(struct platform_device *pdev);
int dcp_prepare_unbind(struct platform_device *pdev);
int dcp_set_crc(struct drm_crtc *crtc, bool enabled);
int dcp_crtc_atomic_check(struct drm_crtc *crtc, struct drm_atomic_commit *commit);
int dcp_get_connector_type(struct platform_device *pdev);
bool dcp_fw_compat_is_12_x(struct platform_device *pdev);
unsigned long* dcp_get_iomfb_surfaces(struct platform_device *pdev);
void dcp_link(struct platform_device *pdev, struct apple_crtc *apple,
	      struct apple_connector *connector);
int dcp_start(struct platform_device *pdev);
int dcp_wait_ready(struct platform_device *pdev, u64 timeout);
void dcp_flush(struct drm_crtc *crtc, struct drm_atomic_commit *commit);
bool dcp_is_initialized(struct platform_device *pdev);
bool dcp_is_unhealthy(struct platform_device *pdev);
void apple_crtc_vblank(struct apple_crtc *apple);
void dcp_send_event_locked(struct apple_crtc *crtc, bool defer);
void dcp_complete_swap(struct apple_crtc *crtc, u64 event_seq, bool defer);
void dcp_drm_crtc_vblank(struct apple_crtc *crtc);
void dcp_drm_crtc_vblank_next(struct apple_crtc *crtc);

void apple_crtc_vblank_init(struct apple_crtc *crtc);
void apple_crtc_vblank_reset(struct apple_crtc *crtc);
void apple_crtc_vblank_completion(struct apple_crtc *crtc, ktime_t present,
				  bool from_hw_ts);
int apple_crtc_enable_vblank(struct drm_crtc *crtc);
void apple_crtc_disable_vblank(struct drm_crtc *crtc);
bool apple_crtc_get_vblank_timestamp(struct drm_crtc *crtc, int *max_error,
				     ktime_t *vblank_time, bool in_vblank_irq);
void dcp_tunnel_link_changed(struct apple_dcp *dcp);
int dcp_get_modes(struct drm_connector *connector);
int dcp_hdr10_atomic_check(struct drm_connector *connector,
			   struct drm_atomic_commit *commit);
enum drm_mode_status dcp_mode_valid(struct drm_connector *connector,
				    const struct drm_display_mode *mode);
bool dcp_crtc_can_restore(struct drm_crtc_state *cs, struct drm_atomic_commit *commit);
int dcp_crtc_atomic_modeset(struct drm_crtc *crtc,
			    struct drm_atomic_commit *commit);
bool dcp_crtc_mode_fixup(struct drm_crtc *crtc,
			 const struct drm_display_mode *mode,
			 struct drm_display_mode *adjusted_mode);
void dcp_send_message(struct apple_dcp *dcp, u8 endpoint, u64 message);

int dcp_dptx_connect_oob(struct platform_device *pdev, u32 port);
int dcp_dptx_phy_activate_oob(struct platform_device *pdev);
int dcp_dptx_disconnect_oob(struct platform_device *pdev, u32 port);
void dcp_hotplug_mark_disconnected_oob(struct platform_device *pdev);
void dcp_av_disconnect_oob(struct platform_device *pdev);
int dcp_dptx_set_hpd_oob(struct platform_device *pdev, u32 port, bool hpd);
int dcp_dptx_release_oob(struct platform_device *pdev, u32 port);

int iomfb_start_rtkit(struct apple_dcp *dcp);
void iomfb_shutdown(struct apple_dcp *dcp);
void iomfb_destroy(struct apple_dcp *dcp);
int iomfb_poweron(struct apple_dcp *dcp);
void iomfb_poweroff(struct apple_dcp *dcp);
void iomfb_sleep(struct apple_dcp *dcp);
int iomfb_retained_display_off(struct apple_dcp *dcp, bool prepare_display);
int iomfb_panel_prepare_idle(struct apple_dcp *dcp);
bool iomfb_channels_idle(struct apple_dcp *dcp);
/* rtkit message handler for IOMFB messages */
void iomfb_recv_msg(struct apple_dcp *dcp, u64 message);

int systemep_init(struct apple_dcp *dcp);
int dptxep_init(struct apple_dcp *dcp);
void dptxep_init_tunnel(struct apple_dcp *dcp);
void dptxep_register_inputs(struct drm_device *drm);
bool dptxep_tunnel_lost(struct platform_device *pdev);
u64 dptxep_retained_claim(struct apple_dcp *dcp);
void dptxep_resume_inputs(void);
void dptxep_retry_pending_locked(void);
void dptxep_unregister_inputs(struct drm_device *drm);
void dptxep_tunnel_idle(struct apple_dcp *dcp);
void dcp_tunnel_reset_modes(struct apple_dcp *dcp, struct dptx_port *port);
void dcp_tunnel_disconnected(struct apple_dcp *dcp);
void dptxep_fini_tunnel(struct apple_dcp *dcp);
int dptxep_release_route(struct apple_dcp *dcp);
#if IS_ENABLED(CONFIG_KUNIT)
int dptxep_tunnel_hpd_irq(struct apple_dcp *dcp, u64 claim,
			 struct apple_epic_service *service);
#endif
int ibootep_init(struct apple_dcp *dcp);
int ibootep_set_surface(struct apple_dcp *dcp, dma_addr_t iova, u32 stride,
			u32 width, u32 height, u32 drm_format);
int dpavservep_init(struct apple_dcp *dcp);
int avep_init(struct apple_dcp *dcp);


int dcp_typec_register(void);
void dcp_typec_unregister(void);

void __init dcp_register(void);
void dcp_unregister(void);

void __init dcp_audio_register(void);
void dcp_audio_unregister(void);

#endif

int neo_diag_cpu_clock_guard(struct apple_dcp *dcp, bool enable);
int neo_diag_scanout_clock_guard(struct apple_dcp *dcp, bool enable);
