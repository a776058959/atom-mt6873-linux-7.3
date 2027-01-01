/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Minimal compatibility subset of the vendor PMIC header
 * <mt-plat/upmu_common.h> for the MTK/Xiaomi charger_bomb port.
 *
 * The vendor header pulls in <mach/upmu_sw.h> and <mach/upmu_hw.h> (the
 * MT6873 PMIC register database, which is not part of the mainline tree).
 * xmusb350.c only needs the two charger-detect helpers below; weak
 * compile-only stubs live in charger_bomb_compat.c until a mainline backend
 * replaces them.
 */
#ifndef _MT_PMIC_COMMON_H_
#define _MT_PMIC_COMMON_H_

#include <linux/types.h>

extern void Charger_Detect_Init(void);
extern void Charger_Detect_Release(void);
extern unsigned int upmu_get_rgs_chrdet(void);
extern bool upmu_is_chr_det(void);

#endif /* _MT_PMIC_COMMON_H_ */
