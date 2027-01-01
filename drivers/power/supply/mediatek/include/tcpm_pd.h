/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Compile-only stand-in for the vendor RT/MediaTek tcpm_pd.h.
 *
 * Defines only the PD data types referenced by the vendor tcpm.h that it
 * does not provide itself (struct pd_status and friends, plus the PDO
 * array bound). The tcpm_power_cap* structures live in tcpm.h.
 */
#ifndef __MEDIATEK_TCPM_PD_COMPAT_H__
#define __MEDIATEK_TCPM_PD_COMPAT_H__

#include <linux/types.h>

#define PD_DATA_OBJ_SIZE	7
#define VDO_MAX_SVID_NR	12
#define VDO_MAX_NR		12
#define PDO_MAX_NR		7

enum pd_battery_reference {
	PD_BATTERY_BAT = 0,
	PD_BATTERY_VBAT,
	PD_BATTERY_REFERENCE_NR,
};

enum pd_present_temperature_flag {
	PD_PRESENT_TEMPERATURE_IGNORE = 0,
	PD_PRESENT_TEMPERATURE_NORM,
	PD_PRESENT_TEMPERATURE_HIGH,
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

/* struct pd_source_cap_ext: Vendor ID / product info of the partner */
struct pd_source_cap_ext {
	uint32_t source_pdp;
	uint32_t vid;
	uint32_t pid;
	uint32_t fw_ver;
	uint32_t hw_ver;
};

/* PD get PPS status (fields used by mtk_pd_adapter) */
struct pd_pps_status {
	int32_t output_mv;
	int32_t output_ma;
	uint8_t real_time_flags;
};

#endif /* __MEDIATEK_TCPM_PD_COMPAT_H__ */
