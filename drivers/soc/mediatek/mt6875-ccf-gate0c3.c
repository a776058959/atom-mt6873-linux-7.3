// SPDX-License-Identifier: GPL-2.0-only
/*
 * MT6875 (mt6873) chopin-style CPU CCF Gate 0c-3 probe.
 *
 * Gate 0c-2 used PCW_CHG (bit31) readback as the write-effect criterion, which
 * does not match how chopin's mt6893_bl_gang_set_rate() actually drives the
 * APMIXED ARMPLL registers: it writes a value with the new PCW/POSDIV and
 * PCW_CHG=0, then writes the same value with PCW_CHG=1 and waits 20us.  It
 * never reads PCW_CHG back as a stable data bit.
 *
 * This probe therefore follows the chopin sequence on ARMPLL_BL1_CON1 (0x22c,
 * not used by the atom vendor cpufreq driver, which only uses the LL PLL and
 * the L/BL0 PLL):
 *   1. flip PCW bit0 (one LSB: about 1.6 kHz at the VCO, negligible);
 *   2. write val with CHG=0, then val | PCW_CHG, udelay(20);
 *   3. read back and check whether the PCW field actually changed;
 *   4. write the original PCW back using the same two-step sequence, and check.
 * No mux switching, no write to ARMPLL_LL/ARMPLL_L, no frequency change of the
 * running CPUs, no retry.
 */
#include <linux/bits.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>

#define MT6875_APMIXED_PHYS	0x1000c000UL
#define MT6875_APMIXED_SIZE	0x1000

#define ARMPLL_LL_CON1		0x20c
#define ARMPLL_L_CON1		0x21c
#define ARMPLL_BL1_CON1		0x22c

#define ARMPLL_CON1_PCW_MASK	GENMASK(21, 0)
#define ARMPLL_CON1_POSDIV_MASK	GENMASK(26, 24)
#define ARMPLL_CON1_PCW_CHG	BIT(31)

static void __iomem *apmixed;

static u32 gate0c3_bl1_write(u32 old, u32 pcw)
{
	u32 val = old & ~(ARMPLL_CON1_POSDIV_MASK | ARMPLL_CON1_PCW_MASK |
			  ARMPLL_CON1_PCW_CHG);

	val |= (old & ARMPLL_CON1_POSDIV_MASK) | (pcw & ARMPLL_CON1_PCW_MASK);

	/* chopin mt6893_bl_gang_set_rate() sequence */
	writel(val, apmixed + ARMPLL_BL1_CON1);
	writel(val | ARMPLL_CON1_PCW_CHG, apmixed + ARMPLL_BL1_CON1);
	udelay(20);
	mb();

	pr_info("GATE0C3 bl1_write: old=0x%08x wrote0=0x%08x wrote1=0x%08x\n",
		old, val, val | ARMPLL_CON1_PCW_CHG);
	return val;
}

static int __init mt6875_ccf_gate0c3_probe(void)
{
	u32 old, pcw_old, pcw_new, after;
	u32 ll_before, l_before, ll_after, l_after;
	bool write_ok, restore_ok;

	apmixed = ioremap(MT6875_APMIXED_PHYS, MT6875_APMIXED_SIZE);
	if (!apmixed) {
		pr_err("GATE0C3 ioremap APMIXED failed\n");
		return -ENOMEM;
	}

	old = readl(apmixed + ARMPLL_BL1_CON1);
	ll_before = readl(apmixed + ARMPLL_LL_CON1);
	l_before = readl(apmixed + ARMPLL_L_CON1);
	pcw_old = old & ARMPLL_CON1_PCW_MASK;
	pcw_new = pcw_old ^ 1;

	pr_info("GATE0C3 before: ARMPLL_BL1_CON1=0x%08x pcw=0x%06x LL=0x%08x L=0x%08x\n",
		old, pcw_old, ll_before, l_before);

	gate0c3_bl1_write(old, pcw_new);
	after = readl(apmixed + ARMPLL_BL1_CON1);
	write_ok = ((after & ARMPLL_CON1_PCW_MASK) == pcw_new);
	pr_info("GATE0C3 armpll_bl1: old=0x%08x after=0x%08x pcw_old=0x%06x pcw_new=0x%06x pcw_after=0x%06x write=%s\n",
		old, after, pcw_old, pcw_new, after & ARMPLL_CON1_PCW_MASK,
		write_ok ? "PASS" : "FAIL");

	/* Restore the original PCW using the same two-step sequence */
	gate0c3_bl1_write(old, pcw_old);
	after = readl(apmixed + ARMPLL_BL1_CON1);
	restore_ok = ((after & ARMPLL_CON1_PCW_MASK) == pcw_old);
	pr_info("GATE0C3 restore: after=0x%08x pcw_after=0x%06x restore=%s\n",
		after, after & ARMPLL_CON1_PCW_MASK,
		restore_ok ? "PASS" : "FAIL");

	ll_after = readl(apmixed + ARMPLL_LL_CON1);
	l_after = readl(apmixed + ARMPLL_L_CON1);
	pr_info("GATE0C3 guard: LL=0x%08x->0x%08x L=0x%08x->0x%08x\n",
		ll_before, ll_after, l_before, l_after);
	pr_info("GATE0C3 result: armpll_pcw_write=%s restore=%s\n",
		write_ok ? "PASS" : "FAIL", restore_ok ? "PASS" : "FAIL");

	iounmap(apmixed);
	return 0;
}
late_initcall(mt6875_ccf_gate0c3_probe);
