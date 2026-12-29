// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek MT6875 GPU MFG configuration clock.
 *
 * The vendor clock data defines one BG3D gate at 0x13fbf000,
 * using set/clear/status offsets 0x4/0x8/0x0 and mfg_pll_sel as its parent.
 */

#include <dt-bindings/clock/mt6873-clk.h>
#include <linux/mod_devicetable.h>
#include <linux/platform_device.h>

#include "clk-gate.h"
#include "clk-mtk.h"

static const struct mtk_gate_regs mfg_cg_regs = {
	.set_ofs = 0x4,
	.clr_ofs = 0x8,
	.sta_ofs = 0x0,
};

static const struct mtk_gate mfg_clks[] = {
	GATE_MTK_FLAGS(CLK_MFG_BG3D, "mfg_bg3d", "mfg_pll_sel",
		       &mfg_cg_regs, 0, &mtk_clk_gate_ops_setclr,
		       CLK_SET_RATE_PARENT),
};

static const struct mtk_clk_desc mfg_desc = {
	.clks = mfg_clks,
	.num_clks = ARRAY_SIZE(mfg_clks),
};

static const struct of_device_id of_match_clk_mt6875_mfg[] = {
	{
		.compatible = "mediatek,mt6875-mfgcfg",
		.data = &mfg_desc,
	}, {
		/* sentinel */
	}
};
MODULE_DEVICE_TABLE(of, of_match_clk_mt6875_mfg);

static struct platform_driver clk_mt6875_mfg_drv = {
	.probe = mtk_clk_simple_probe,
	.remove = mtk_clk_simple_remove,
	.driver = {
		.name = "clk-mt6875-mfg",
		.of_match_table = of_match_clk_mt6875_mfg,
	},
};
module_platform_driver(clk_mt6875_mfg_drv);

MODULE_DESCRIPTION("MediaTek MT6875 GPU MFG clocks driver");
MODULE_LICENSE("GPL");
