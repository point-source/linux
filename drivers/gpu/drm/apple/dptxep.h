#ifndef __APPLE_DCP_DPTXEP_H__
#define __APPLE_DCP_DPTXEP_H__

#include <linux/phy/phy.h>
#include <linux/mux/consumer.h>

struct apple_dcp;

enum dptx_apcall {
	DPTX_APCALL_ACTIVATE = 0,
	DPTX_APCALL_DEACTIVATE = 1,
	DPTX_APCALL_GET_MAX_DRIVE_SETTINGS = 2,
	DPTX_APCALL_SET_DRIVE_SETTINGS = 3,
	DPTX_APCALL_GET_DRIVE_SETTINGS = 4,
	DPTX_APCALL_WILL_CHANGE_LINKG_CONFIG = 5,
	DPTX_APCALL_DID_CHANGE_LINK_CONFIG = 6,
	DPTX_APCALL_GET_MAX_LINK_RATE = 7,
	DPTX_APCALL_GET_LINK_RATE = 8,
	DPTX_APCALL_SET_LINK_RATE = 9,
	DPTX_APCALL_GET_MAX_LANE_COUNT = 10,
	DPTX_APCALL_GET_ACTIVE_LANE_COUNT = 11,
	DPTX_APCALL_SET_ACTIVE_LANE_COUNT = 12,
	DPTX_APCALL_GET_SUPPORTS_DOWN_SPREAD = 13,
	DPTX_APCALL_GET_DOWN_SPREAD = 14,
	DPTX_APCALL_SET_DOWN_SPREAD = 15,
	DPTX_APCALL_GET_SUPPORTS_LANE_MAPPING = 16,
	DPTX_APCALL_SET_LANE_MAP = 17,
	DPTX_APCALL_GET_SUPPORTS_HPD = 18,
	DPTX_APCALL_FORCE_HOTPLUG_DETECT = 19,
	DPTX_APCALL_INACTIVE_SINK_DETECTED = 20,
	DPTX_APCALL_SET_TILED_DISPLAY_HINTS = 21,
	DPTX_APCALL_DEVICE_NOT_RESPONDING = 22,
	DPTX_APCALL_DEVICE_BUSY_TIMEOUT = 23,
	DPTX_APCALL_DEVICE_NOT_STARTED = 24,
};

#define DCPDPTX_REMOTE_PORT_CORE GENMASK(3, 0)
#define DCPDPTX_REMOTE_PORT_ATC GENMASK(7, 4)
#define DCPDPTX_REMOTE_PORT_DIE GENMASK(11, 8)
#define DCPDPTX_REMOTE_PORT_CONNECTED BIT(15)

enum dptx_link_rate {
	LINK_RATE_RBR = 0x06,
	LINK_RATE_HBR = 0x0a,
	LINK_RATE_HBR2 = 0x14,
	LINK_RATE_HBR3 = 0x1e,
};

struct apple_epic_service;
struct dptx_loss_watch;

struct dptx_link {
	u8 rate;
	u8 lanes;
};

/* Uncompressed stream requirements, independent of the firmware tables. */
struct dptx_stream {
	int clock;
	u16 hdisplay;
	u8 bpp;
};

/* Least bandwidth needed by a filtered mode on one, two or four lanes. */
struct dptx_probe {
	u64 min_kbytes[3];
};

static inline bool dptx_8b10b_rate(u32 code)
{
	return code == LINK_RATE_RBR || code == LINK_RATE_HBR ||
	       code == LINK_RATE_HBR2 || code == LINK_RATE_HBR3;
}

static inline bool dptx_lane_count_valid(u64 lanes)
{
	return lanes == 1 || lanes == 2 || lanes == 4;
}

static inline bool dptx_link_valid(struct dptx_link link)
{
	return dptx_8b10b_rate(link.rate) && dptx_lane_count_valid(link.lanes);
}

struct dptx_port {
	/* Accepted SET callbacks, independent of GET_MAX replies. */
	struct dptx_link active_link;
	bool changing_link;
	/* Only a completed power-down can supply a budget for the next enable. */
	struct dptx_link idle_link;
	bool idle_pending;
	bool enabled, connected;
	/* link_lock: retained for this accepted endpoint binding. */
	bool tunnel_dispatch;
	/* Unpublished offer blocking native admission while callbacks drain. */
	u64 tunnel_reserving;
	unsigned int native_callbacks;
	struct completion enable_completion;
	struct completion linkcfg_completion;
	u32 unit;
	struct apple_epic_service *service;
	union phy_configure_opts phy_ops;
	struct phy *atcphy;
	struct mux_control *mux;
	u32 lane_count;
	u32 link_rate;
	u32 drive_settings[2];
	u32 neo_drive[4][3];
	bool neo_drive_valid;
};

/* Protected by the display controller's link_lock. */
static inline void dptx_forget_idle_link(struct dptx_port *port)
{
	port->idle_link = (struct dptx_link){};
	port->idle_pending = false;
}

#if IS_ENABLED(CONFIG_KUNIT)
void dptxport_tunnel_call_captured(struct apple_epic_service *service, u64 claim);
int dptxport_call(struct apple_epic_service *service, u16 group, u32 idx,
		  const void *data, size_t data_size, void *reply, size_t reply_size);
int dptxport_call_native(struct apple_epic_service *service, u16 group, u32 idx,
			 const void *data, size_t data_size, void *reply, size_t reply_size);
#endif

bool dptxport_phy_bypassed(void);
bool dptxport_tunnel_only(struct apple_dcp *dcp);
/* link_lock held: no RPC, PHY operation or synchronous work drain. */
int dptxport_tunnel_claim_locked(struct apple_dcp *dcp,
			       struct apple_epic_service *service, u64 source);
/* HPD and link locks held: only an unpublished reservation may be canceled. */
bool dptxport_tunnel_cancel_locked(struct apple_dcp *dcp, u64 source);
bool dptxport_native_blocked_locked(struct apple_dcp *dcp);
int dptxport_native_connect_check_locked(struct apple_dcp *dcp, u32 port);
u64 dptxep_tunnel_callback_claim(struct apple_epic_service *service);
bool dptxep_tunnel_callback_closing(struct apple_epic_service *service,
				     const struct dptx_loss_watch *expected, u64 claim);
/* link_lock held: logical closing replies only, never a clock/provider claim. */
bool dptxep_tunnel_release_reply_current(struct apple_epic_service *service,
				       const struct dptx_loss_watch *expected, u64 claim);
int dptxep_tunnel_clock_prepare(struct apple_epic_service *service, u64 claim);
int dptxep_tunnel_clock_valid(struct apple_epic_service *service, u64 claim, u32 rate);
/* Called with the display link_lock held immediately before committing SET state. */
bool dptxep_tunnel_clock_current(struct apple_epic_service *service, u64 claim);
u32 dptxport_target(u8 core, u8 atc, u8 die);
int dptxport_validate_target(struct apple_epic_service *service, u32 word, u32 target);
int dptxport_connect_target(struct apple_epic_service *service, u32 word, u32 target);
void dptxport_reset_link(struct apple_epic_service *service);
int dptxport_validate_connection(struct apple_epic_service *service, u8 core,
				 u8 atc, u8 die);
int dptxport_connect(struct apple_epic_service *service, u8 core, u8 atc,
		     u8 die);
int dptxport_request_display(struct apple_epic_service *service);
int dptxport_release_display(struct apple_epic_service *service);
int dptxport_set_hpd(struct apple_epic_service *service, bool hpd);
int dptxport_hpd_irq(struct apple_epic_service *service);

#endif
