// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek MT6873 APMIXED clock support needed by the initial bring-up.
 *
 * Register layout and values are derived from the vendor MT6873 clock
 * driver. Only the PLLs used by these minimal clock chains are registered
 * here; this is not a complete APMIXEDSYS clock driver.
 */

#include <dt-bindings/clock/mt6873-clk.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>

#include "clk-mtk.h"
#include "clk-pll.h"

#define MT6873_PLL_FMAX		(3800UL * MHZ)
#define MT6873_PLL_FMIN		(1500UL * MHZ)
#define MT6873_INTEGER_BITS	8

static const struct mtk_pll_data mt6873_plls[] = {
	{
		.id = CLK_APMIXED_MAINPLL,
		.name = "mainpll",
		.reg = 0x340,
		.pwr_reg = 0x34c,
		.en_mask = BIT(0),
		.pd_reg = 0x344,
		.pd_shift = 24,
		.flags = PLL_AO,
		.fmin = MT6873_PLL_FMIN,
		.fmax = MT6873_PLL_FMAX,
		.pcwbits = 22,
		.pcwibits = MT6873_INTEGER_BITS,
		.pcw_reg = 0x344,
		.pcw_shift = 0,
		.pcw_chg_reg = 0,
		.en_reg = 0,
	},
	{
		.id = CLK_APMIXED_UNIVPLL,
		.name = "univpll",
		.reg = 0x308,
		.pwr_reg = 0x314,
		.en_mask = BIT(0),
		.pd_reg = 0x30c,
		.pd_shift = 24,
		.flags = HAVE_RST_BAR,
		.rst_bar_mask = BIT(23),
		.fmin = MT6873_PLL_FMIN,
		.fmax = MT6873_PLL_FMAX,
		.pcwbits = 22,
		.pcwibits = MT6873_INTEGER_BITS,
		.pcw_reg = 0x30c,
		.pcw_shift = 0,
		.pcw_chg_reg = 0,
		.en_reg = 0,
	},
	{
		.id = CLK_APMIXED_MMPLL,
		.name = "mmpll",
		.reg = 0x360,
		.pwr_reg = 0x36c,
		.en_mask = BIT(0),
		.pd_reg = 0x364,
		.pd_shift = 24,
		.flags = HAVE_RST_BAR,
		.rst_bar_mask = BIT(23),
		.fmin = MT6873_PLL_FMIN,
		.fmax = MT6873_PLL_FMAX,
		.pcwbits = 22,
		.pcwibits = MT6873_INTEGER_BITS,
		.pcw_reg = 0x364,
		.pcw_shift = 0,
		.pcw_chg_reg = 0,
		.en_reg = 0,
	},
	{
		.id = CLK_APMIXED_USBPLL,
		.name = "usbpll",
		.reg = 0x3c4,
		.pwr_reg = 0x3cc,
		.en_mask = 0,
		.pd_reg = 0x3c4,
		.pd_shift = 24,
		.flags = 0,
		.fmin = MT6873_PLL_FMIN,
		.fmax = MT6873_PLL_FMAX,
		.pcwbits = 22,
		.pcwibits = MT6873_INTEGER_BITS,
		.pcw_reg = 0x3c4,
		.pcw_shift = 0,
		.pcw_chg_reg = 0,
		.en_reg = 0x3cc,
		.pll_en_bit = 2,
	},
	{
		.id = CLK_APMIXED_MSDCPLL,
		.name = "msdcpll",
		.reg = 0x350,
		.pwr_reg = 0x35c,
		.en_mask = BIT(0),
		.pd_reg = 0x354,
		.pd_shift = 24,
		.flags = PLL_AO,
		.fmin = MT6873_PLL_FMIN,
		.fmax = MT6873_PLL_FMAX,
		.pcwbits = 22,
		.pcwibits = MT6873_INTEGER_BITS,
		.pcw_reg = 0x354,
		.pcw_shift = 0,
		.pcw_chg_reg = 0,
		.en_reg = 0,
	},
	{
		.id = CLK_APMIXED_MFGPLL,
		.name = "mfgpll",
		.reg = 0x268,
		.pwr_reg = 0x274,
		.en_mask = BIT(0),
		.pd_reg = 0x26c,
		.pd_shift = 24,
		.fmin = MT6873_PLL_FMIN,
		.fmax = MT6873_PLL_FMAX,
		.pcwbits = 22,
		.pcwibits = MT6873_INTEGER_BITS,
		.pcw_reg = 0x26c,
		.pcw_shift = 0,
		.pcw_chg_reg = 0,
		.en_reg = 0,
	},
	/* MT6875 audio bring-up: APLL1/APLL2 (vendor clk-mt6873.c PLL rows). */
	{
		.id = CLK_APMIXED_APLL1,
		.name = "apll1",
		.reg = 0x318,
		.pwr_reg = 0x328,
		.en_mask = BIT(0),
		.flags = 0,
		.fmin = 26000000,
		.fmax = MT6873_PLL_FMAX,
		.pcwbits = 32,
		.pcwibits = MT6873_INTEGER_BITS,
		.pd_reg = 0x31c,
		.pd_shift = 24,
		.pcw_reg = 0x320,
		.pcw_shift = 0,
	},
	{
		.id = CLK_APMIXED_APLL2,
		.name = "apll2",
		.reg = 0x32c,
		.pwr_reg = 0x33c,
		.en_mask = BIT(0),
		.flags = 0,
		.fmin = 26000000,
		.fmax = MT6873_PLL_FMAX,
		.pcwbits = 32,
		.pcwibits = MT6873_INTEGER_BITS,
		.pd_reg = 0x330,
		.pd_shift = 24,
		.pcw_reg = 0x334,
		.pcw_shift = 0,
	},
};

static bool clk_mt6873_apmixed_root_is_supported(void)
{
	return of_device_is_compatible(of_root, "mediatek,MT6873") ||
	       of_device_is_compatible(of_root, "mediatek,mt6873");
}

static int clk_mt6873_apmixed_probe(struct platform_device *pdev)
{
	struct device_node *node = pdev->dev.of_node;
	struct clk_hw_onecell_data *clk_data;
	int ret;

	if (!clk_mt6873_apmixed_root_is_supported())
		return -ENODEV;

	clk_data = mtk_alloc_clk_data(CLK_APMIXED_NR_CLK);
	if (!clk_data)
		return -ENOMEM;

	ret = mtk_clk_register_plls(&pdev->dev, mt6873_plls,
				    ARRAY_SIZE(mt6873_plls), clk_data);
	if (ret)
		goto free_clk_data;

	ret = of_clk_add_hw_provider(node, of_clk_hw_onecell_get, clk_data);
	if (ret)
		goto unregister_plls;

	platform_set_drvdata(pdev, clk_data);
	return 0;

unregister_plls:
	mtk_clk_unregister_plls(mt6873_plls, ARRAY_SIZE(mt6873_plls),
				clk_data);
free_clk_data:
	mtk_free_clk_data(clk_data);
	return ret;
}

static void clk_mt6873_apmixed_remove(struct platform_device *pdev)
{
	struct clk_hw_onecell_data *clk_data = platform_get_drvdata(pdev);

	of_clk_del_provider(pdev->dev.of_node);
	mtk_clk_unregister_plls(mt6873_plls, ARRAY_SIZE(mt6873_plls),
				clk_data);
	mtk_free_clk_data(clk_data);
}

static const struct of_device_id clk_mt6873_apmixed_of_match[] = {
	{ .compatible = "mediatek,mt6873-apmixedsys" },
	{ .compatible = "mediatek,apmixed" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, clk_mt6873_apmixed_of_match);

static struct platform_driver clk_mt6873_apmixed_driver = {
	.driver = {
		.name = "clk-mt6873-apmixed",
		.of_match_table = clk_mt6873_apmixed_of_match,
	},
	.probe = clk_mt6873_apmixed_probe,
	.remove = clk_mt6873_apmixed_remove,
};
module_platform_driver(clk_mt6873_apmixed_driver);

MODULE_DESCRIPTION("MediaTek MT6873 APMIXED bring-up clocks");
MODULE_LICENSE("GPL");
