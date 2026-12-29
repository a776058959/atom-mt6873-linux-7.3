// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek MT6875/MT6873 MCUCFG CPU clock driver.
 *
 * Minimal CPU DVFS clock provider: ARMPLL_LL, the ARMPLL_BL0..3 gang, and
 * the two MCUCFG CPU muxes.  Register layout and the two-step PCW_CHG write
 * sequence follow the vendor MT6873/MT6875 code and the chopin
 * clk-mt6893-mcucfg.c reference.
 */

#include <linux/bitfield.h>
#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/math64.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/overflow.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>

#include "clk-mtk.h"

#define CPU_PLLDIV_CFG0		0x2a0	/* CKDIV1_LL */
#define CPU_PLLDIV_CFG1		0x2a4	/* CKDIV1_L */
#define CPU_PLLDIV_MUX_MASK	GENMASK(10, 9)

#define ARMPLL_LL_CON1		0x20c
#define ARMPLL_BL0_CON1		0x21c
#define ARMPLL_BL1_CON1		0x22c
#define ARMPLL_BL2_CON1		0x23c
#define ARMPLL_BL3_CON1		0x24c

#define ARMPLL_CON1_PCW_MASK	GENMASK(21, 0)
#define ARMPLL_CON1_POSDIV_MASK	GENMASK(26, 24)
#define ARMPLL_CON1_PCW_CHG	BIT(31)

#define MT6875_PLL_FMAX		(3800UL * 1000000)
#define MT6875_PLL_FMIN		(1500UL * 1000000)
#define MT6875_PLL_FBITS	14
#define MT6875_PLL_LOCK_US	20

enum {
	CLK_MCU_ARMPLL_LL_SEL,
	CLK_MCU_ARMPLL_BL_SEL,
	CLK_MCU_NR_CLK,
};

static const u32 armpll_ll_con1_regs[] = { ARMPLL_LL_CON1 };
static const u32 armpll_bl_con1_regs[] = {
	ARMPLL_BL0_CON1, ARMPLL_BL1_CON1, ARMPLL_BL2_CON1, ARMPLL_BL3_CON1,
};

struct mt6875_armpll {
	struct clk_hw hw;
	struct regmap *apmixed;
	const u32 *con1_regs;
	unsigned int num_regs;
};

struct mt6875_mcu_mux {
	struct clk_hw hw;
	void __iomem *base;
	u32 offset;
};

static inline struct mt6875_armpll *to_mt6875_armpll(struct clk_hw *hw)
{
	return container_of(hw, struct mt6875_armpll, hw);
}

static void mt6875_armpll_calc(unsigned long rate, unsigned long fin,
			       u32 *pcw, u32 *postdiv_shift)
{
	u32 shift;
	u64 tmp;

	rate = min(rate, (unsigned long)MT6875_PLL_FMAX);

	for (shift = 0; shift < 5; shift++) {
		if (rate * (1U << shift) >= MT6875_PLL_FMIN)
			break;
	}

	tmp = (u64)rate * (1U << shift) * (1U << MT6875_PLL_FBITS);
	do_div(tmp, fin);
	*pcw = tmp;
	*postdiv_shift = shift;
}

static unsigned long mt6875_armpll_recalc(unsigned long fin, u32 pcw,
					  u32 postdiv)
{
	u64 vco = (u64)fin * pcw;
	u64 carry = vco & (BIT_ULL(MT6875_PLL_FBITS) - 1);

	vco >>= MT6875_PLL_FBITS;
	if (carry)
		vco++;

	return div_u64(vco + postdiv - 1, postdiv);
}

static unsigned long mt6875_armpll_recalc_rate(struct clk_hw *hw,
					       unsigned long parent_rate)
{
	struct mt6875_armpll *pll = to_mt6875_armpll(hw);
	u32 val = 0, pcw, postdiv;
	int ret;

	ret = regmap_read(pll->apmixed, pll->con1_regs[0], &val);
	if (ret)
		return 0;

	pcw = FIELD_GET(ARMPLL_CON1_PCW_MASK, val);
	postdiv = 1U << FIELD_GET(ARMPLL_CON1_POSDIV_MASK, val);
	return mt6875_armpll_recalc(parent_rate, pcw, postdiv);
}

static int mt6875_armpll_determine_rate(struct clk_hw *hw,
					struct clk_rate_request *req)
{
	req->rate = min(req->rate, (unsigned long)MT6875_PLL_FMAX);
	return 0;
}

static int mt6875_armpll_set_rate(struct clk_hw *hw, unsigned long rate,
				  unsigned long parent_rate)
{
	struct mt6875_armpll *pll = to_mt6875_armpll(hw);
	u32 pcw, shift, val, base;
	int i, ret;

	if (!parent_rate)
		return -EINVAL;

	mt6875_armpll_calc(rate, parent_rate, &pcw, &shift);

	for (i = 0; i < pll->num_regs; i++) {
		u32 reg = pll->con1_regs[i];

		ret = regmap_read(pll->apmixed, reg, &base);
		if (ret)
			return ret;

		val = base & ~(ARMPLL_CON1_PCW_MASK | ARMPLL_CON1_POSDIV_MASK |
			       ARMPLL_CON1_PCW_CHG);
		val |= FIELD_PREP(ARMPLL_CON1_POSDIV_MASK, shift);
		val |= FIELD_PREP(ARMPLL_CON1_PCW_MASK, pcw);

		/* PCW_CHG is a trigger: write with bit31 clear, then set. */
		ret = regmap_write(pll->apmixed, reg, val);
		if (ret)
			return ret;
		ret = regmap_write(pll->apmixed, reg, val | ARMPLL_CON1_PCW_CHG);
		if (ret)
			return ret;
	}

	udelay(MT6875_PLL_LOCK_US);
	return 0;
}

static const struct clk_ops mt6875_armpll_ops = {
	.recalc_rate = mt6875_armpll_recalc_rate,
	.determine_rate = mt6875_armpll_determine_rate,
	.set_rate = mt6875_armpll_set_rate,
};

static inline struct mt6875_mcu_mux *to_mt6875_mcu_mux(struct clk_hw *hw)
{
	return container_of(hw, struct mt6875_mcu_mux, hw);
}

static u8 mt6875_mcu_mux_get_parent(struct clk_hw *hw)
{
	struct mt6875_mcu_mux *mux = to_mt6875_mcu_mux(hw);
	u32 val = readl(mux->base + mux->offset);

	return FIELD_GET(CPU_PLLDIV_MUX_MASK, val);
}

static int mt6875_mcu_mux_set_parent(struct clk_hw *hw, u8 index)
{
	struct mt6875_mcu_mux *mux = to_mt6875_mcu_mux(hw);
	void __iomem *reg = mux->base + mux->offset;
	u32 val = readl(reg);

	val &= ~CPU_PLLDIV_MUX_MASK;
	val |= FIELD_PREP(CPU_PLLDIV_MUX_MASK, index);
	writel(val, reg);
	readl(reg);
	udelay(1);
	return 0;
}

static const struct clk_ops mt6875_mcu_mux_ops = {
	.determine_rate = clk_hw_determine_rate_no_reparent,
	.get_parent = mt6875_mcu_mux_get_parent,
	.set_parent = mt6875_mcu_mux_set_parent,
};

static struct clk_hw *mt6875_register_armpll(struct device *dev,
					     struct regmap *apmixed,
					     const char *name,
					     const u32 *regs, unsigned int num_regs,
					     const struct clk_parent_data *parent)
{
	struct clk_init_data init = {};
	struct mt6875_armpll *pll;
	int ret;

	pll = devm_kzalloc(dev, sizeof(*pll), GFP_KERNEL);
	if (!pll)
		return ERR_PTR(-ENOMEM);

	init.name = name;
	init.ops = &mt6875_armpll_ops;
	init.parent_data = parent;
	init.num_parents = 1;
	init.flags = CLK_IS_CRITICAL;

	pll->apmixed = apmixed;
	pll->con1_regs = regs;
	pll->num_regs = num_regs;
	pll->hw.init = &init;

	ret = devm_clk_hw_register(dev, &pll->hw);
	if (ret)
		return ERR_PTR(ret);

	return &pll->hw;
}

static struct clk_hw *mt6875_register_mcu_mux(struct device *dev,
					      void __iomem *base,
					      const char *name, u32 offset,
					      const struct clk_parent_data *parents,
					      u8 num_parents)
{
	struct clk_init_data init = {};
	struct mt6875_mcu_mux *mux;
	int ret;

	mux = devm_kzalloc(dev, sizeof(*mux), GFP_KERNEL);
	if (!mux)
		return ERR_PTR(-ENOMEM);

	init.name = name;
	init.ops = &mt6875_mcu_mux_ops;
	init.parent_data = parents;
	init.num_parents = num_parents;
	init.flags = CLK_SET_RATE_NO_REPARENT | CLK_IS_CRITICAL;

	mux->base = base;
	mux->offset = offset;
	mux->hw.init = &init;

	ret = devm_clk_hw_register(dev, &mux->hw);
	if (ret)
		return ERR_PTR(ret);

	return &mux->hw;
}

static int clk_mt6875_mcucfg_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *node = dev->of_node;
	static const char * const req_clks[] = {
		"clk26m", "mainpll", "univpll",
	};
	const struct clk_parent_data pll_parent = {
		.fw_name = "clk26m", .name = "clk26m",
	};
	struct clk_parent_data ll_mux_parents[4] = {
		{ .fw_name = "clk26m", .name = "clk26m" },
		{ },
		{ .fw_name = "mainpll", .name = "mainpll" },
		{ .fw_name = "univpll", .name = "univpll" },
	};
	struct clk_parent_data bl_mux_parents[4] = {
		{ .fw_name = "clk26m", .name = "clk26m" },
		{ },
		{ .fw_name = "mainpll", .name = "mainpll" },
		{ .fw_name = "univpll", .name = "univpll" },
	};
	struct clk_hw_onecell_data *clk_data;
	struct clk_hw *hw;
	struct regmap *apmixed;
	void __iomem *base;
	int i, ret;

	/* Defer until clk26m and the apmixedsys PLLs are registered. */
	for (i = 0; i < ARRAY_SIZE(req_clks); i++) {
		struct clk *clk = devm_clk_get(dev, req_clks[i]);

		if (IS_ERR(clk))
			return dev_err_probe(dev, PTR_ERR(clk),
					     "failed to get %s clock\n",
					     req_clks[i]);
	}

	base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(base))
		return dev_err_probe(dev, PTR_ERR(base),
				     "failed to map mcusys registers\n");

	apmixed = syscon_regmap_lookup_by_phandle(node, "mediatek,apmixedsys");
	if (IS_ERR(apmixed))
		return dev_err_probe(dev, PTR_ERR(apmixed),
				     "failed to get apmixedsys regmap\n");

	clk_data = mtk_devm_alloc_clk_data(dev, CLK_MCU_NR_CLK);
	if (!clk_data)
		return -ENOMEM;

	hw = mt6875_register_armpll(dev, apmixed, "armpll_ll",
				    armpll_ll_con1_regs,
				    ARRAY_SIZE(armpll_ll_con1_regs),
				    &pll_parent);
	if (IS_ERR(hw))
		return PTR_ERR(hw);
	ll_mux_parents[1].hw = hw;

	hw = mt6875_register_armpll(dev, apmixed, "armpll_bl_gang",
				    armpll_bl_con1_regs,
				    ARRAY_SIZE(armpll_bl_con1_regs),
				    &pll_parent);
	if (IS_ERR(hw))
		return PTR_ERR(hw);
	bl_mux_parents[1].hw = hw;

	hw = mt6875_register_mcu_mux(dev, base, "mcu_armpll_ll_sel",
				     CPU_PLLDIV_CFG0, ll_mux_parents,
				     ARRAY_SIZE(ll_mux_parents));
	if (IS_ERR(hw))
		return PTR_ERR(hw);
	clk_data->hws[CLK_MCU_ARMPLL_LL_SEL] = hw;

	hw = mt6875_register_mcu_mux(dev, base, "mcu_armpll_bl_sel",
				     CPU_PLLDIV_CFG1, bl_mux_parents,
				     ARRAY_SIZE(bl_mux_parents));
	if (IS_ERR(hw))
		return PTR_ERR(hw);
	clk_data->hws[CLK_MCU_ARMPLL_BL_SEL] = hw;

	ret = devm_of_clk_add_hw_provider(dev, of_clk_hw_onecell_get, clk_data);
	if (ret)
		return ret;

	dev_info(dev, "mt6875 mcucfg clocks registered (ll=%lu bl=%lu kHz)\n",
		 clk_hw_get_rate(ll_mux_parents[1].hw) / 1000,
		 clk_hw_get_rate(bl_mux_parents[1].hw) / 1000);
	return 0;
}

static const struct of_device_id clk_mt6875_mcucfg_match[] = {
	{ .compatible = "mediatek,mt6873-mcusys" },
	{ }
};
MODULE_DEVICE_TABLE(of, clk_mt6875_mcucfg_match);

static struct platform_driver clk_mt6875_mcucfg_drv = {
	.probe = clk_mt6875_mcucfg_probe,
	.driver = {
		.name = "clk-mt6875-mcucfg",
		.of_match_table = clk_mt6875_mcucfg_match,
	},
};
module_platform_driver(clk_mt6875_mcucfg_drv);

MODULE_DESCRIPTION("MediaTek MT6875/MT6873 MCUCFG CPU clock driver");
MODULE_LICENSE("GPL");
