// SPDX-License-Identifier: GPL-2.0-only
/*
 * MT6875 (mt6873) read-only CPU DVFS observer.
 *
 * The extracted official cpu_level=1 table is exposed to cpufreq so userspace
 * can see the nominal OPP list, while ->get reports the live ARMPLL/CKDIV
 * frequency decoded from hardware registers.  This driver is strictly a
 * measurement aid: it contains no writel/iowrite calls.  It is a setpolicy
 * driver fixed to CPUFREQ_POLICY_POWERSAVE so cpufreq never starts schedutil
 * or attempts a frequency transition.
 */
#include <linux/bitfield.h>
#include <linux/cpufreq.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/platform_device.h>

#define MT6875_APMIXED_PHYS	0x1000c000UL
#define MT6875_APMIXED_SIZE	0x3000
#define MT6875_MCUCFG_PHYS	0x0c530000UL
#define MT6875_MCUCFG_SIZE	0x10000

#define ARMPLL_LL_CON1		0x20c
#define ARMPLL_L_CON1		0x21c
#define CKDIV1_LL_CFG		0xa2a0
#define CKDIV1_L_CFG		0xa2a4

#define CON1_DDS_MASK		GENMASK(21, 0)
#define CON1_POSDIV_SHIFT	24
#define CON1_POSDIV_MASK	GENMASK(26, 24)
#define CKDIV_MUX_SHIFT		9
#define CKDIV_MUX_MASK		GENMASK(10, 9)
#define CKDIV_SEL_SHIFT		17
#define CKDIV_SEL_MASK		GENMASK(21, 17)

/* Official 13.0.8 ELF cpu_level=1 frequency sets (descending). */
static const unsigned int a55_khz[] = {
	2000000, 1875000, 1812000, 1750000, 1687000, 1625000, 1541000, 1500000,
	1358000, 1181000, 1075000,  968000,  862000,  756000,  650000,  500000,
};
static const unsigned int a76_khz[] = {
	2600000, 2433000, 2266000, 2133000, 1933000, 1800000, 1633000, 1548000,
	1383000, 1300000, 1175000, 1133000, 1050000,  925000,  841000,  774000,
};

static struct cpufreq_frequency_table a55_table[ARRAY_SIZE(a55_khz) + 1];
static struct cpufreq_frequency_table a76_table[ARRAY_SIZE(a76_khz) + 1];
static void __iomem *apmixed;
static void __iomem *mcucfg;

static u32 ckdiv_to_khz(u32 khz, u32 sel)
{
	switch (sel) {
	case 8:
	case 16:
	case 24:
		return khz;
	case 9:
		return khz * 3 / 4;
	case 10:
		return khz * 2 / 4;
	case 11:
		return khz / 4;
	case 17:
		return khz * 4 / 5;
	case 18:
		return khz * 3 / 5;
	case 19:
		return khz * 2 / 5;
	case 20:
		return khz / 5;
	case 25:
		return khz * 5 / 6;
	case 26:
		return khz * 4 / 6;
	case 27:
		return khz * 3 / 6;
	case 28:
		return khz * 2 / 6;
	case 29:
		return khz / 6;
	default:
		return khz;
	}
}

static unsigned int read_cluster_khz(int big)
{
	u32 con1, ckdiv, dds, posdiv, cksel, khz;
	u32 con1_off = big ? ARMPLL_L_CON1 : ARMPLL_LL_CON1;
	u32 div_off = big ? CKDIV1_L_CFG : CKDIV1_LL_CFG;

	con1 = readl(apmixed + con1_off);
	ckdiv = readl(mcucfg + div_off);
	dds = con1 & CON1_DDS_MASK;
	posdiv = (con1 >> CON1_POSDIV_SHIFT) & 0x7;
	cksel = (ckdiv & CKDIV_SEL_MASK) >> CKDIV_SEL_SHIFT;

	khz = ((dds * 26) >> 14) * 1000;
	if (posdiv < 4)
		khz >>= posdiv;
	else
		khz >>= 4;
	khz = ckdiv_to_khz(khz, cksel);
	return khz;
}

static unsigned int mt6875_cpufreq_get(unsigned int cpu)
{
	if (!apmixed || !mcucfg)
		return 0;
	return read_cluster_khz(cpu >= 4);
}

static int mt6875_cpufreq_setpolicy(struct cpufreq_policy *policy)
{
	/* Read-only observer: accept a policy name without touching hardware. */
	if (policy->policy != CPUFREQ_POLICY_POWERSAVE &&
	    policy->policy != CPUFREQ_POLICY_PERFORMANCE)
		return -EINVAL;
	return 0;
}

static int mt6875_cpufreq_init(struct cpufreq_policy *policy)
{
	bool big = cpumask_first(policy->cpus) >= 4;
	unsigned int cur;

	policy->freq_table = big ? a76_table : a55_table;
	policy->cpuinfo.min_freq = big ? a76_khz[ARRAY_SIZE(a76_khz) - 1] :
					 a55_khz[ARRAY_SIZE(a55_khz) - 1];
	policy->cpuinfo.max_freq = big ? a76_khz[0] : a55_khz[0];
	policy->cpuinfo.transition_latency = 1000;
	policy->policy = CPUFREQ_POLICY_POWERSAVE;
	cur = read_cluster_khz(big);
	policy->cur = cur;
	pr_info("mt6875-cpuhvfs-ro: %s readback=%u kHz con1=0x%08x ckdiv=0x%08x\n",
		big ? "A76" : "A55", cur,
		readl(apmixed + (big ? ARMPLL_L_CON1 : ARMPLL_LL_CON1)),
		readl(mcucfg + (big ? CKDIV1_L_CFG : CKDIV1_LL_CFG)));
	return 0;
}

static struct cpufreq_driver mt6875_cpufreq_driver = {
	.name		= "mt6875-cpuhvfs",
	.init		= mt6875_cpufreq_init,
	.verify		= cpufreq_generic_frequency_table_verify,
	.get		= mt6875_cpufreq_get,
	.setpolicy	= mt6875_cpufreq_setpolicy,
};

static void __init fill_table(struct cpufreq_frequency_table *t,
			      const unsigned int *khz, unsigned int n)
{
	unsigned int i;

	for (i = 0; i < n; i++) {
		t[i].driver_data = i;
		t[i].frequency = khz[i];
	}
	t[n].frequency = CPUFREQ_TABLE_END;
}

static int __init mt6875_cpufreq_ro_init(void)
{
	int ret;

	apmixed = ioremap(MT6875_APMIXED_PHYS, MT6875_APMIXED_SIZE);
	mcucfg = ioremap(MT6875_MCUCFG_PHYS, MT6875_MCUCFG_SIZE);
	if (!apmixed || !mcucfg) {
		pr_err("mt6875-cpuhvfs-ro: ioremap failed\n");
		ret = -ENOMEM;
		goto err_unmap;
	}
	fill_table(a55_table, a55_khz, ARRAY_SIZE(a55_khz));
	fill_table(a76_table, a76_khz, ARRAY_SIZE(a76_khz));

	pr_info("mt6875-cpuhvfs-ro: probe A55=%u kHz A76=%u kHz (read-only, no writes)\n",
		read_cluster_khz(0), read_cluster_khz(1));
	ret = cpufreq_register_driver(&mt6875_cpufreq_driver);
	if (ret) {
		pr_err("mt6875-cpuhvfs-ro: register failed: %d\n", ret);
		goto err_unmap;
	}
	return 0;

err_unmap:
	if (apmixed)
		iounmap(apmixed);
	if (mcucfg)
		iounmap(mcucfg);
	return ret;
}
late_initcall(mt6875_cpufreq_ro_init);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("MT6875 read-only CPU DVFS observer (no frequency writes)");
