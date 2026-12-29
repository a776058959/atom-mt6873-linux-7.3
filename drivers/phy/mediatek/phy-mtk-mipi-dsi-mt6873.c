// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2015 MediaTek Inc.
 * Copyright (c) 2021 XiaoMi, Inc.
 *
 * MT6873 MIPI TX PLL support, derived from the vendor
 * drivers/gpu/drm/mediatek/mtk_mipi_tx.c implementation.
 */

#include "phy-mtk-io.h"
#include "phy-mtk-mipi-dsi.h"

#define MIPITX_LANE_CON			0x000c
#define MIPITX_VOLTAGE_SEL		0x0010
#define MIPITX_PRESERVED		0x0014
#define MIPITX_PLL_PWR			0x0028
#define MIPITX_PLL_CON0			0x002c
#define MIPITX_PLL_CON1			0x0030
#define MIPITX_PLL_CON4			0x003c
#define MIPITX_SW_CTRL_CON4		0x0060

#define MIPITX_D2_SW_CTL_EN		0x0144
#define MIPITX_D0_SW_CTL_EN		0x0244
#define MIPITX_CK_SW_CTL_EN		0x0344
#define MIPITX_D1_SW_CTL_EN		0x0444
#define MIPITX_D3_SW_CTL_EN		0x0544

#define MIPITX_D2_SW_LPTX_PRE_OE	0x0148
#define MIPITX_D2C_SW_LPTX_PRE_OE	0x0168
#define MIPITX_D0_SW_LPTX_PRE_OE	0x0248
#define MIPITX_D0C_SW_LPTX_PRE_OE	0x0268
#define MIPITX_CK_SW_LPTX_PRE_OE	0x0348
#define MIPITX_CKC_SW_LPTX_PRE_OE	0x0368
#define MIPITX_D1_SW_LPTX_PRE_OE	0x0448
#define MIPITX_D1C_SW_LPTX_PRE_OE	0x0468
#define MIPITX_D3_SW_LPTX_PRE_OE	0x0548
#define MIPITX_D3C_SW_LPTX_PRE_OE	0x0568

#define RG_DSI_HSTX_LDO_REF_SEL		GENMASK(9, 6)
#define RG_DSI_PLL_POSDIV		GENMASK(10, 8)
#define RG_DSI_PLL_EN			BIT(4)
#define AD_DSI_PLL_SDM_PWR_ON		BIT(0)
#define AD_DSI_PLL_SDM_ISO_EN		BIT(1)
#define DSI_SW_CTL_EN			BIT(0)

static const u32 mt6873_lptx_pre_oe[] = {
	MIPITX_D0_SW_LPTX_PRE_OE,
	MIPITX_D0C_SW_LPTX_PRE_OE,
	MIPITX_D1_SW_LPTX_PRE_OE,
	MIPITX_D1C_SW_LPTX_PRE_OE,
	MIPITX_D2_SW_LPTX_PRE_OE,
	MIPITX_D2C_SW_LPTX_PRE_OE,
	MIPITX_D3_SW_LPTX_PRE_OE,
	MIPITX_D3C_SW_LPTX_PRE_OE,
	MIPITX_CK_SW_LPTX_PRE_OE,
	MIPITX_CKC_SW_LPTX_PRE_OE,
};

static const u32 mt6873_sw_ctl_en[] = {
	MIPITX_D0_SW_CTL_EN,
	MIPITX_D1_SW_CTL_EN,
	MIPITX_D2_SW_CTL_EN,
	MIPITX_D3_SW_CTL_EN,
	MIPITX_CK_SW_CTL_EN,
};

static void mtk_mipi_tx_mt6873_set_bits(struct mtk_mipi_tx *mipi_tx,
					const u32 *regs, size_t count,
					bool set)
{
	size_t i;

	for (i = 0; i < count; i++) {
		if (set)
			mtk_phy_set_bits(mipi_tx->regs + regs[i], BIT(0));
		else
			mtk_phy_clear_bits(mipi_tx->regs + regs[i], BIT(0));
	}
}

static void mtk_mipi_tx_mt6873_enable_signal(struct phy *phy)
{
	struct mtk_mipi_tx *mipi_tx = phy_get_drvdata(phy);

	/*
	 * Match the vendor exit-ULPS order: enable the LP TX pre-output
	 * drivers, then release the lanes from software control before the
	 * DSI controller starts SLEEPOUT.
	 */
	mtk_mipi_tx_mt6873_set_bits(mipi_tx, mt6873_lptx_pre_oe,
				    ARRAY_SIZE(mt6873_lptx_pre_oe), true);
	mtk_mipi_tx_mt6873_set_bits(mipi_tx, mt6873_sw_ctl_en,
				    ARRAY_SIZE(mt6873_sw_ctl_en), false);
}

static void mtk_mipi_tx_mt6873_disable_signal(struct phy *phy)
{
	struct mtk_mipi_tx *mipi_tx = phy_get_drvdata(phy);

	mtk_mipi_tx_mt6873_set_bits(mipi_tx, mt6873_lptx_pre_oe,
				    ARRAY_SIZE(mt6873_lptx_pre_oe), false);
	mtk_mipi_tx_mt6873_set_bits(mipi_tx, mt6873_sw_ctl_en,
				    ARRAY_SIZE(mt6873_sw_ctl_en), true);
}

static bool mtk_mipi_tx_pll_is_enabled(struct clk_hw *hw)
{
	struct mtk_mipi_tx *mipi_tx = mtk_mipi_tx_from_clk_hw(hw);

	return !!(readl(mipi_tx->regs + MIPITX_PLL_CON1) & RG_DSI_PLL_EN);
}

static u32 mtk_mipi_tx_get_pcw(unsigned long data_rate, unsigned int ratio)
{
	unsigned int pcw;
	unsigned int pcw_floor;

	/*
	 * PCW bit 24~31 = floor(pcw)
	 * PCW bit 16~23 = fractional byte 0
	 * PCW bit 8~15  = fractional byte 1
	 * PCW bit 0~7   = fractional byte 2
	 */
	pcw = data_rate * ratio / 26;
	pcw_floor = data_rate * ratio % 26;

	return ((pcw & 0xff) << 24) |
	       (((256 * pcw_floor / 26) & 0xff) << 16) |
	       (((256 * (256 * pcw_floor % 26) / 26) & 0xff) << 8) |
	       ((256 * (256 * (256 * pcw_floor % 26) % 26) / 26) & 0xff);
}

static int mtk_mipi_tx_pll_prepare(struct clk_hw *hw)
{
	struct mtk_mipi_tx *mipi_tx = mtk_mipi_tx_from_clk_hw(hw);
	void __iomem *base = mipi_tx->regs;
	u32 rate = mipi_tx->data_rate / 1000000;
	unsigned int txdiv;
	unsigned int txdiv0;

	if (mtk_mipi_tx_pll_is_enabled(hw))
		return 0;

	dev_dbg(mipi_tx->dev, "prepare: %u MHz\n", rate);

	if (rate >= 2000) {
		txdiv = 1;
		txdiv0 = 0;
	} else if (rate >= 1000) {
		txdiv = 2;
		txdiv0 = 1;
	} else if (rate >= 500) {
		txdiv = 4;
		txdiv0 = 2;
	} else if (rate > 250) {
		txdiv = 8;
		txdiv0 = 3;
	} else if (rate >= 125) {
		txdiv = 16;
		txdiv0 = 4;
	} else {
		return -EINVAL;
	}

	mtk_phy_update_field(base + MIPITX_VOLTAGE_SEL,
			     RG_DSI_HSTX_LDO_REF_SEL, 9);
	writel(0, base + MIPITX_PRESERVED);
	writel(0x00ff12e0, base + MIPITX_PLL_CON4);

	/* Enable bandgap low-pass and core, then drop the fast-charge bit. */
	writel(0x3fff0180, base + MIPITX_LANE_CON);
	usleep_range(500, 600);
	writel(0x3fff0080, base + MIPITX_LANE_CON);

	/* Put all five high-speed lanes into the software-controlled state. */
	mtk_phy_set_bits(base + MIPITX_D0_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_D1_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_D2_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_D3_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_CK_SW_CTL_EN, DSI_SW_CTL_EN);

	mtk_phy_set_bits(base + MIPITX_PLL_PWR, AD_DSI_PLL_SDM_PWR_ON);
	usleep_range(30, 100);
	mtk_phy_clear_bits(base + MIPITX_PLL_PWR, AD_DSI_PLL_SDM_ISO_EN);

	writel(mtk_mipi_tx_get_pcw(rate, txdiv), base + MIPITX_PLL_CON0);
	mtk_phy_update_field(base + MIPITX_PLL_CON1, RG_DSI_PLL_POSDIV,
			     txdiv0);
	mtk_phy_set_bits(base + MIPITX_PLL_CON1, RG_DSI_PLL_EN);

	usleep_range(50, 100);
	mtk_phy_set_bits(base + MIPITX_SW_CTRL_CON4, BIT(0));

	return 0;
}

static void mtk_mipi_tx_pll_unprepare(struct clk_hw *hw)
{
	struct mtk_mipi_tx *mipi_tx = mtk_mipi_tx_from_clk_hw(hw);
	void __iomem *base = mipi_tx->regs;

	mtk_phy_clear_bits(base + MIPITX_PLL_CON1, RG_DSI_PLL_EN);
	mtk_phy_clear_bits(base + MIPITX_SW_CTRL_CON4, BIT(0));
	mtk_phy_set_bits(base + MIPITX_PLL_PWR, AD_DSI_PLL_SDM_ISO_EN);
	mtk_phy_clear_bits(base + MIPITX_PLL_PWR, AD_DSI_PLL_SDM_PWR_ON);

	writel(0x3fff0180, base + MIPITX_LANE_CON);
	writel(0x3fff0100, base + MIPITX_LANE_CON);
}

static int mtk_mipi_tx_pll_determine_rate(struct clk_hw *hw,
					  struct clk_rate_request *req)
{
	req->rate = clamp_val(req->rate, 125000000, 2000000000);

	return 0;
}

/*
 * The PLL power-up sequence contains sleeps, so it must run from
 * .prepare/.unprepare, which are called with the sleepable prepare
 * mutex held. .enable/.disable run under the clk enable spinlock.
 */
static const struct clk_ops mtk_mipi_tx_pll_ops = {
	.prepare = mtk_mipi_tx_pll_prepare,
	.unprepare = mtk_mipi_tx_pll_unprepare,
	.determine_rate = mtk_mipi_tx_pll_determine_rate,
	.set_rate = mtk_mipi_tx_pll_set_rate,
	.recalc_rate = mtk_mipi_tx_pll_recalc_rate,
};

const struct mtk_mipitx_data mt6873_mipitx_data = {
	.mppll_preserve = 0,
	.mipi_tx_clk_ops = &mtk_mipi_tx_pll_ops,
	.mipi_tx_enable_signal = mtk_mipi_tx_mt6873_enable_signal,
	.mipi_tx_disable_signal = mtk_mipi_tx_mt6873_disable_signal,
};
