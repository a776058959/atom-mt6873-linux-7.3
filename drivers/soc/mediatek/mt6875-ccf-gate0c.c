// SPDX-License-Identifier: GPL-2.0-only
/*
 * MT6875 (mt6873) chopin-style CPU CCF Gate 0c probe.
 *
 * One-shot late_initcall diagnostic: reads APMIXED ARMPLL and MCUCFG CKDIV
 * registers, then performs a single ARMPLL_L_CON1 write with PCW_CHG cleared
 * and a single CKDIV1_LL same-value write, printing before/after values.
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

#define ARMPLL_LL_CON1		0x20c
#define ARMPLL_L_CON1		0x21c
#define ARMPLL_BL1_CON1		0x22c
#define ARMPLL_BL2_CON1		0x23c
#define ARMPLL_BL3_CON1		0x24c
#define ARMPLL_CON1_PCW_CHG	BIT(31)

#define CKDIV1_LL		0xa2a0
#define CKDIV1_L		0xa2a4
#define CKDIV1_CCI		0xa2e0

static int __init mt6875_ccf_gate0c_probe(void)
{
	void __iomem *apmixed, *mcucfg;
	u32 ll_con1, l_con1, bl1_con1, bl2_con1, bl3_con1;
	u32 ckdiv_ll, ckdiv_l, ckdiv_cci;
	u32 armpll_old, armpll_write, armpll_after;
	u32 ckdiv_old, ckdiv_after;
	bool armpll_ok, ckdiv_ok;

	apmixed = ioremap(MT6875_APMIXED_PHYS, MT6875_APMIXED_SIZE);
	if (!apmixed) {
		pr_err("GATE0C ioremap APMIXED failed\n");
		return -ENOMEM;
	}
	mcucfg = ioremap(MT6875_MCUCFG_PHYS, MT6875_MCUCFG_SIZE);
	if (!mcucfg) {
		pr_err("GATE0C ioremap MCUCFG failed\n");
		iounmap(apmixed);
		return -ENOMEM;
	}

	ll_con1 = readl(apmixed + ARMPLL_LL_CON1);
	l_con1 = readl(apmixed + ARMPLL_L_CON1);
	bl1_con1 = readl(apmixed + ARMPLL_BL1_CON1);
	bl2_con1 = readl(apmixed + ARMPLL_BL2_CON1);
	bl3_con1 = readl(apmixed + ARMPLL_BL3_CON1);
	ckdiv_ll = readl(mcucfg + CKDIV1_LL);
	ckdiv_l = readl(mcucfg + CKDIV1_L);
	ckdiv_cci = readl(mcucfg + CKDIV1_CCI);

	pr_info("GATE0C before: ARMPLL_LL_CON1=0x%08x ARMPLL_L_CON1=0x%08x ARMPLL_BL1..3=0x%08x,0x%08x,0x%08x CKDIV1_LL=0x%08x CKDIV1_L=0x%08x CKDIV1_CCI=0x%08x\n",
		ll_con1, l_con1, bl1_con1, bl2_con1, bl3_con1,
		ckdiv_ll, ckdiv_l, ckdiv_cci);

	armpll_old = l_con1;
	armpll_write = armpll_old & ~ARMPLL_CON1_PCW_CHG;
	writel(armpll_write, apmixed + ARMPLL_L_CON1);
	mb();
	armpll_after = readl(apmixed + ARMPLL_L_CON1);
	pr_info("GATE0C armpll: old=0x%08x wrote=0x%08x after=0x%08x\n",
		armpll_old, armpll_write, armpll_after);

	ckdiv_old = ckdiv_ll;
	writel(ckdiv_old, mcucfg + CKDIV1_LL);
	mb();
	ckdiv_after = readl(mcucfg + CKDIV1_LL);
	pr_info("GATE0C ckdiv: old=0x%08x wrote=0x%08x after=0x%08x\n",
		ckdiv_old, ckdiv_old, ckdiv_after);

	armpll_ok = (armpll_after == armpll_write);
	ckdiv_ok = (ckdiv_after == ckdiv_old);
	pr_info("GATE0C result: armpll_readback=%s ckdiv_readback=%s\n",
		armpll_ok ? "PASS" : "FAIL", ckdiv_ok ? "PASS" : "FAIL");

	iounmap(mcucfg);
	iounmap(apmixed);
	return 0;
}
late_initcall(mt6875_ccf_gate0c_probe);
