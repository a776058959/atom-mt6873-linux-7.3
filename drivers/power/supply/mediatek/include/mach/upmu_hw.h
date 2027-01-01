/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Compile-only stand-in for the vendor <mach/upmu_hw.h> (the MT6873 PMIC
 * register database, ~40k lines). The ported charger_bomb sources include
 * it but reference no register macro from it; PMIC access must go through
 * a real backend before any hardware use.
 */
#ifndef __MACH_UPMU_HW_COMPAT_H__
#define __MACH_UPMU_HW_COMPAT_H__

#endif /* __MACH_UPMU_HW_COMPAT_H__ */
