/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Minimal compatibility subset of the vendor PMIC header <pmic.h> for the
 * MTK/Xiaomi charger_bomb port.
 *
 * The vendor header pulls in mach/upmu_hw.h and MT6359 register databases
 * that are not part of the mainline tree. The signatures here mirror the
 * declarations already present in mtk_charger_intf.h; weak compile-only
 * stubs live in charger_bomb_compat.c until a real backend lands.
 */
#ifndef __MTK_PMIC_COMPAT_H__
#define __MTK_PMIC_COMPAT_H__

#include <linux/types.h>

extern unsigned int upmu_get_rgs_chrdet(void);
extern bool pmic_is_battery_exist(void);
extern int pmic_is_bif_exist(void);
extern int pmic_get_charging_current(void);
extern int pmic_get_battery_voltage(void);
extern int pmic_get_bif_battery_voltage(int *vbat);
extern int pmic_enable_hw_vbus_ovp(bool enable);
extern void mtk_pmic_enable_chr_type_det(bool en);

#endif /* __MTK_PMIC_COMPAT_H__ */
