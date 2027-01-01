/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Compile-only stand-in for the vendor RT/MediaTek tcpm_pd.h.
 *
 * Only the PD data structures referenced by the vendor tcpm.h and the
 * ported charger_bomb sources are defined here, with the field names the
 * ported code actually accesses. This slice never talks to a real vendor
 * TCPM stack, so no protocol encoding is required yet.
 */
#ifndef __MEDIATEK_TCPM_PD_COMPAT_H__
#define __MEDIATEK_TCPM_PD_COMPAT_H__

#include <linux/stdint.h>
#include <linux/types.h>

#define PD_DATA_OBJ_SIZE	7
#define VDO_MAX_SVID_NR	12
#define VDO_MAX_NR		12

enum pd_battery_reference {
	PD_BATTERY_BAT = 0,
	PD_BATTERY_VBAT,
	PD_BATTERY_REFERENCE_NR,
};

/* PD get status (struct pd_status) */
#define PD_STASUS_EVENT_OCP	(1 << 0)  /* vendor typo kept: STASUS */
#define PD_STATUS_EVENT_OTP	(1 << 1)
#define PD_STATUS_EVENT_OVP	(1 << 2)

struct pd_status {
	uint8_t on_off;
	uint8_t is_unconstrained_power;
	uint8_t usb_comm_capable;
	uint8_t battery_charging;
	uint16_t internal_temp;
	uint32_t event_flags;
};

struct pd_get_battery_capabilities {
	uint8_t reserved;
};

struct pd_get_battery_status {
	uint8_t reserved;
};

struct pd_get_manufacturer_info {
	uint8_t reserved;
};

struct tcpm_power_cap {
	uint32_t nr;
	uint32_t pdos[PD_DATA_OBJ_SIZE];
};

struct tcpm_power_cap_val {
	uint8_t type;
	uint32_t max_mv;
	uint32_t min_mv;
	uint32_t ma;
	uint32_t ma_max;
	uint32_t uw;
	uint32_t pwr_limit;
};

struct tcpm_power_cap_list {
	uint8_t nr;
	struct tcpm_power_cap_val cap[PD_DATA_OBJ_SIZE];
};

struct tcpm_remote_power_cap {
	uint8_t nr;
	uint8_t selected_cap_idx;
	uint8_t type[PD_DATA_OBJ_SIZE];
	uint32_t pdos[PD_DATA_OBJ_SIZE];
	int32_t max_mv[PD_DATA_OBJ_SIZE];
	int32_t min_mv[PD_DATA_OBJ_SIZE];
	int32_t ma[PD_DATA_OBJ_SIZE];
};

/* struct pd_source_cap_ext: Vendor ID / product info of the partner */
struct pd_source_cap_ext {
	uint32_t source_pdp;
	uint32_t vid;
	uint32_t pid;
	uint32_t fw_ver;
	uint32_t hw_ver;
};

#endif /* __MEDIATEK_TCPM_PD_COMPAT_H__ */
