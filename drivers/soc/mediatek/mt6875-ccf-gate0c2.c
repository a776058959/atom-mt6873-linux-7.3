// SPDX-License-Identifier: GPL-2.0-only
/*
 * MT6875 (mt6873) chopin-style CPU CCF Gate 0c-2 write-effect probe.
 *
 * One-shot late_initcall diagnostic following Gate 0c:
 *  - clears PCW_CHG (bit31) of ARMPLL_BL1_CON1 and reads it back, to prove
 *    a write to an APMIXED ARMPLL register really takes effect;
 *  - writes CKDIV1_LL with bit16 set (0x00110aff) and reads it back, to check
 *    whether the Gate 0c bit16 1->0 change repeats.
 * No clock source switching, no PLL frequency change, no retry.
 */
#include <linux/bitops.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>

#define MT6875_APMIXED_PHYS	0x1000c000UL
#define MT6875_APMIXED_SIZE	0x1000
#define MT6875_MCUCFG_PHYS	0x0c530000UL
#define MT6875_MCUCFG_SIZE	0x10000

#define ARMPLL_BL1_CON1		0x22c
#define ARMPLL_CON1_PCW_CHG	BIT(31)

#define CKDIV1_LL		0xa2a0
#define CKDIV1_LL_BIT16		BIT(16)
#define CKDIV1_LL_GATE0C_WRITE	0x00110aff

static int __init mt6875_ccf_gate0c2_probe(void)
{
	void __iomem *apmixed, *mcucfg;
	u32 bl1_old, bl1_write, bl1_after;
	u32 ckdiv_before, ckdiv_after;
	bool armpll_ok, ckdiv_ok;

	apmixed = ioremap(MT6875_APMIXED_PHYS, MT6875_APMIXED_SIZE);
	if (!apmixed) {
		pr_err("GATE0C2 ioremap APMIXED failed\n");
		return -ENOMEM;
	}
	mcucfg = ioremap(MT6875_MCUCFG_PHYS, MT6875_MCUCFG_SIZE);
	if (!mcucfg) {
		pr_err("GATE0C2 ioremap MCUCFG failed\n");
		iounmap(apmixed);
		return -ENOMEM;
	}

	bl1_old = readl(apmixed + ARMPLL_BL1_CON1);
	ckdiv_before = readl(mcucfg + CKDIV1_LL);
	pr_info("GATE0C2 before: ARMPLL_BL1_CON1=0x%08x CKDIV1_LL=0x%08x\n",
		bl1_old, ckdiv_before);

	bl1_write = bl1_old & ~ARMPLL_CON1_PCW_CHG;
	writel(bl1_write, apmixed + ARMPLL_BL1_CON1);
	mb();
	bl1_after = readl(apmixed + ARMPLL_BL1_CON1);
	pr_info("GATE0C2 armpll_bl1: old=0x%08x wrote=0x%08x after=0x%08x\n",
		bl1_old, bl1_write, bl1_after);

	writel(CKDIV1_LL_GATE0C_WRITE, mcucfg + CKDIV1_LL);
	mb();
	ckdiv_after = readl(mcucfg + CKDIV1_LL);
	pr_info("GATE0C2 ckdiv: before=0x%08x wrote=0x%08x after=0x%08x\n",
		ckdiv_before, CKDIV1_LL_GATE0C_WRITE, ckdiv_after);

	armpll_ok = (bl1_old & ARMPLL_CON1_PCW_CHG) &&
		    (bl1_after == bl1_write);
	ckdiv_ok = !(ckdiv_after & CKDIV1_LL_BIT16) &&
		   ((ckdiv_after & ~CKDIV1_LL_BIT16) ==
		    (ckdiv_before & ~CKDIV1_LL_BIT16));

	pr_info("GATE0C2 result: armpll_write=%s ckdiv_bit16=%s\n",
		armpll_ok ? "PASS" : "FAIL", ckdiv_ok ? "PASS" : "FAIL");

	iounmap(mcucfg);
	iounmap(apmixed);
	return 0;
}
late_initcall(mt6875_ccf_gate0c2_probe);
