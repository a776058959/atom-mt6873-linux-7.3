/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Minimal compatibility subset of the vendor <mt-plat/mtk_boot.h>.
 *
 * The charger_bomb core only reads the boot mode to skip battery checks
 * in META/ATE factory boots and to detect kernel power-off charging.
 * get_boot_mode() resolves to a weak compile-only stub in
 * charger_bomb_compat.c until a platform boot-mode backend is provided.
 */
#ifndef __MTK_BOOT_COMPAT_H__
#define __MTK_BOOT_COMPAT_H__

#include <linux/types.h>

/* boot mode values, subset of the vendor mtk_boot_common.h enum */
/* Note: no ALARM_* values here — alarmtimer.h owns ALARM_BOOTTIME. */
enum boot_mode {
	NORMAL_BOOT = 0,
	META_BOOT,
	ADVMETA_BOOT,
	ATE_FACTORY_BOOT,
	KERNEL_POWER_OFF_CHARGING_BOOT,
	LOW_POWER_OFF_CHARGING_BOOT,
	UNKNOWN_BOOT,
};

extern enum boot_mode get_boot_mode(void);

#endif /* __MTK_BOOT_COMPAT_H__ */
