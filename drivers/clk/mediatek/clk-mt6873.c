// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek MT6873 minimal TOPCKGEN and INFRACFG_AO clock support.
 *
 * Register layout and values are derived from the vendor MT6873 clock
 * driver. This provider intentionally exposes only the clocks needed by
 * the UART console, PMIC wrapper, initial UFS bring-up, SPI, USB and
 * the MT6360 I2C bus:
 *
 *   univpll_d6_d8 -> uart_sel -> uart0/1 gate
 *   clk26m -> f26m_sel -> pmic_tmr/pmic_ap gates
 *   ulposc/26M factors -> spmi_mst_sel -> SPMI PMIF
 *   mfg_ref/mfgpll -> mfg_pll_sel -> MFG CFG gate
 *   PLL factors -> ufs_sel -> UFS/UNIPRO gates
 *   PLL factors -> aes_ufsfde_sel -> UFS FDE gate
 *   mainpll -> mainpll_d5_d4 -> spi_sel -> SPI0..7 gates
 *   univpll_d5_d4 -> usb_top_sel
 *   univpll_d5_d4 -> ssusb_xhci_sel -> SSUSB_XHCI gate
 *   usbpll -> SSUSB gate
 *   clk26m/mainpll/ulposc -> axi_sel -> AP_DMA pseudo/real gates
 *   clk26m/mainpll_d4_d8/univpll_d5_d4 -> i2c_sel -> i2c0 gate
 *   i2c0 gate -> imp_iic_wrap_n I2C0 gate
 *   i2c0 gate -> imp_iic_wrap_w I2C5 gate
 *   mainpll/mmpll/univpll -> disp_sel -> MMSYS multimedia gates
 *
 * Unsupported clock IDs remain -ENOENT.
 */

#include <dt-bindings/clock/mt6873-clk.h>
#include <linux/clk.h>
#include <linux/io.h>
#include <linux/of_address.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>

#include "clk-gate.h"
#include "clk-mtk.h"
#include "clk-mux.h"

static DEFINE_SPINLOCK(mt6873_clk_lock);

static const struct mtk_fixed_clk top_fixed_clks[] = {
	FIXED_CLK(CLK_TOP_CLK26M, "f26m_sel", "clk26m", 26000000),
};

static const struct mtk_fixed_factor top_divs[] = {
	FACTOR(CLK_TOP_MAINPLL_D4, "mainpll_d4", "mainpll", 1, 4),
	FACTOR(CLK_TOP_MAINPLL_D4_D2, "mainpll_d4_d2", "mainpll", 1, 8),
	FACTOR(CLK_TOP_MAINPLL_D4_D4, "mainpll_d4_d4", "mainpll", 1, 16),
	FACTOR(CLK_TOP_MAINPLL_D4_D8, "mainpll_d4_d8", "mainpll", 1, 32),
	FACTOR(CLK_TOP_MAINPLL_D5_D2, "mainpll_d5_d2", "mainpll", 1, 10),
	FACTOR(CLK_TOP_MAINPLL_D5_D4, "mainpll_d5_d4", "mainpll", 1, 20),
	FACTOR(CLK_TOP_MAINPLL_D6, "mainpll_d6", "mainpll", 1, 6),
	FACTOR(CLK_TOP_MAINPLL_D6_D2, "mainpll_d6_d2", "mainpll", 1, 12),
	FACTOR(CLK_TOP_MAINPLL_D6_D4, "mainpll_d6_d4", "mainpll", 1, 24),
	FACTOR(CLK_TOP_MAINPLL_D7_D2, "mainpll_d7_d2", "mainpll", 1, 14),
	FACTOR(CLK_TOP_UNIVPLL_D4_D2, "univpll_d4_d2", "univpll", 1, 8),
	FACTOR(CLK_TOP_UNIVPLL_D4_D4, "univpll_d4_d4", "univpll", 1, 16),
	FACTOR(CLK_TOP_UNIVPLL_D5_D2, "univpll_d5_d2", "univpll", 1, 10),
	FACTOR(CLK_TOP_UNIVPLL_D5_D4, "univpll_d5_d4", "univpll", 1, 20),
	FACTOR(CLK_TOP_UNIVPLL_D6, "univpll_d6", "univpll", 1, 6),
	FACTOR(CLK_TOP_UNIVPLL_D6_D2, "univpll_d6_d2", "univpll", 1, 12),
	FACTOR(CLK_TOP_UNIVPLL_D6_D4, "univpll_d6_d4", "univpll", 1, 24),
	FACTOR(CLK_TOP_UNIVPLL_D6_D8, "univpll_d6_d8", "univpll", 1, 48),
	FACTOR(CLK_TOP_MMPLL_D5_D2, "mmpll_d5_d2", "mmpll", 1, 10),
	FACTOR(CLK_TOP_MMPLL_D6_D2, "mmpll_d6_d2", "mmpll", 1, 12),
	FACTOR(CLK_TOP_MMPLL_D7, "mmpll_d7", "mmpll", 1, 7),
	FACTOR(CLK_TOP_MSDCPLL_D2, "msdcpll_d2", "msdcpll", 1, 2),
	FACTOR(CLK_TOP_MSDCPLL_D4, "msdcpll_d4", "msdcpll", 1, 4),
	FACTOR(CLK_TOP_MFGPLL_CK, "mfgpll_ck", "mfgpll", 1, 1),
	FACTOR(CLK_TOP_F26M_CK_D2, "csw_f26m_ck_d2", "clk26m", 1, 2),
	FACTOR(CLK_TOP_OSC_D4, "osc_d4", "ulposc", 1, 4),
	FACTOR(CLK_TOP_OSC_D8, "osc_d8", "ulposc", 1, 8),
	FACTOR(CLK_TOP_OSC_D10, "osc_d10", "ulposc", 1, 10),
	FACTOR(CLK_TOP_OSC_D16, "osc_d16", "ulposc", 1, 16),
	FACTOR(CLK_TOP_OSC_D20, "osc_d20", "ulposc", 1, 20),

	/* MT6875 audio bring-up: APLL factors and parent dividers (vendor clk-mt6873.c). */
	FACTOR(CLK_TOP_APLL1, "apll1_ck", "apll1", 1, 1),
	FACTOR(CLK_TOP_APLL1_D2, "apll1_d2", "apll1", 1, 2),
	FACTOR(CLK_TOP_APLL1_D4, "apll1_d4", "apll1", 1, 4),
	FACTOR(CLK_TOP_APLL1_D8, "apll1_d8", "apll1", 1, 8),
	FACTOR(CLK_TOP_APLL2, "apll2_ck", "apll2", 1, 1),
	FACTOR(CLK_TOP_APLL2_D2, "apll2_d2", "apll2", 1, 2),
	FACTOR(CLK_TOP_APLL2_D4, "apll2_d4", "apll2", 1, 4),
	FACTOR(CLK_TOP_APLL2_D8, "apll2_d8", "apll2", 1, 8),
	FACTOR(CLK_TOP_MAINPLL_D5_D8, "mainpll_d5_d8", "mainpll", 1, 40),
	FACTOR(CLK_TOP_MAINPLL_D7_D8, "mainpll_d7_d8", "mainpll", 1, 56),
	FACTOR(CLK_TOP_MAINPLL_D4_D16, "mainpll_d4_d16", "mainpll", 1, 64),
	FACTOR(CLK_TOP_MAINPLL_D7_D4, "mainpll_d7_d4", "mainpll", 1, 28),
	FACTOR(CLK_TOP_UNIVPLL_D7, "univpll_d7", "univpll", 1, 7),
};

static const char * const axi_parents[] = {
	"clk26m",
	"mainpll_d4_d4",
	"mainpll_d7_d2",
	"mainpll_d4_d2",
	"mainpll_d5_d2",
	"mainpll_d6_d2",
	"osc_d4",
};

static const char * const uart_parents[] = {
	"clk26m",
	"univpll_d6_d8",
};

static const char * const aes_ufsfde_parents[] = {
	"clk26m",
	"mainpll_d4",
	"mainpll_d4_d2",
	"mainpll_d6",
	"mainpll_d4_d4",
	"univpll_d4_d2",
	"univpll_d6",
};

static const char * const ufs_parents[] = {
	"clk26m",
	"mainpll_d4_d4",
	"mainpll_d4_d8",
	"univpll_d4_d4",
	"mainpll_d6_d2",
	"mainpll_d5_d2",
	"msdcpll_d2",
};

static const char * const spi_parents[] = {
	"clk26m",
	"mainpll_d5_d4",
	"mainpll_d6_d4",
	"msdcpll_d4",
};

static const char * const usb_top_parents[] = {
	"clk26m",
	"univpll_d5_d4",
	"univpll_d6_d4",
	"univpll_d5_d2",
};

static const char * const i2c_parents[] = {
	"clk26m",
	"mainpll_d4_d8",
	"univpll_d5_d4",
};

static const char * const disp_parents[] = {
	"clk26m",
	"univpll_d6_d2",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"univpll_d5_d2",
	"univpll_d4_d2",
	"mmpll_d7",
	"univpll_d6",
	"mainpll_d4",
	"mmpll_d5_d2",
};

static const char * const spmi_mst_parents[] = {
	"clk26m",
	"csw_f26m_ck_d2",
	"osc_d8",
	"osc_d10",
	"osc_d16",
	"osc_d20",
	"clkrtc",
};

static const char * const mfg_ref_parents[] = {
	"clk26m",
	"clk26m",
};

static const char * const mfg_pll_parents[] = {
	"mfg_ref_sel",
	"mfgpll_ck",
};


static const char * const audio_parents[] = {
	"clk26m",
	"mainpll_d5_d8",
	"mainpll_d7_d8",
	"mainpll_d4_d16",
};

static const char * const aud_intbus_parents[] = {
	"clk26m",
	"mainpll_d4_d4",
	"mainpll_d7_d4",
};

static const char * const aud_engen1_parents[] = {
	"clk26m",
	"apll1_d2",
	"apll1_d4",
	"apll1_d8",
};

static const char * const aud_engen2_parents[] = {
	"clk26m",
	"apll2_d2",
	"apll2_d4",
	"apll2_d8",
};

static const char * const aud_1_parents[] = {
	"clk26m",
	"apll1_ck",
};

static const char * const aud_2_parents[] = {
	"clk26m",
	"apll2_ck",
};

static const char * const audio_h_parents[] = {
	"clk26m",
	"univpll_d7",
	"apll1_ck",
	"apll2_ck",
};

static const char * const i2s3_mck_parents[] = {
	"aud_1_sel",
	"aud_2_sel",
};

static const struct mtk_composite top_aud_composites[] = {
	MUX(CLK_TOP_I2S3_M_SEL, "top_i2s3_m_sel", i2s3_mck_parents, 0x320, 19, 1),
	DIV_GATE(CLK_TOP_APLL12_DIV3, "top_apll12_div3", "top_i2s3_m_sel",
		 0x320, 3, 0x328, 8, 24),
};

static const struct mtk_mux top_muxes[] = {
	MUX_CLR_SET_UPD(CLK_TOP_MUX_AXI, "axi_sel", axi_parents,
			0x10, 0x14, 0x18, 0, 3, -1, -1),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MUX_DISP, "disp_sel", disp_parents,
			     0x20, 0x24, 0x28, 0, 4, 7, 0x004, 4),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MUX_MFG_REF, "mfg_ref_sel",
			     mfg_ref_parents, 0x50, 0x54, 0x58, 16, 2,
			     23, 0x004, 18),
	MUX_CLR_SET_UPD(CLK_TOP_MUX_MFG_PLL, "mfg_pll_sel",
			mfg_pll_parents, 0x50, 0x54, 0x58, 18, 1, -1, -1),
	MUX_CLR_SET_UPD(CLK_TOP_MUX_UART, "uart_sel", uart_parents,
			0x70, 0x74, 0x78, 8, 1, 0x004, 25),
	MUX_CLR_SET_UPD(CLK_TOP_MUX_SPI, "spi_sel", spi_parents,
			0x70, 0x74, 0x78, 16, 2, 0x004, 26),
	MUX_CLR_SET_UPD(CLK_TOP_MUX_USB_TOP, "usb_top_sel",
			usb_top_parents, 0xa0, 0xa4, 0xa8, 24, 2,
			0x004, 8),
	MUX_CLR_SET_UPD(CLK_TOP_MUX_SSUSB_XHCI, "ssusb_xhci_sel",
			usb_top_parents, 0xb0, 0xb4, 0xb8, 0, 2,
			0x004, 9),
	MUX_CLR_SET_UPD(CLK_TOP_MUX_I2C, "i2c_sel", i2c_parents,
			0xb0, 0xb4, 0xb8, 8, 2, 0x008, 10),
	MUX_CLR_SET_UPD(CLK_TOP_MUX_AES_UFSFDE, "aes_ufsfde_sel",
			aes_ufsfde_parents, 0xd0, 0xd4, 0xd8, 16, 3,
			0x004, 19),
	MUX_CLR_SET_UPD(CLK_TOP_MUX_UFS, "ufs_sel", ufs_parents,
			0xd0, 0xd4, 0xd8, 24, 3, 0x004, 20),
	MUX_CLR_SET_UPD(CLK_TOP_MUX_SPMI_MST, "spmi_mst_sel",
			spmi_mst_parents, 0x100, 0x104, 0x108, 8, 3,
			0x008, 30),

	/* MT6875 audio top muxes. Register/field values from vendor clk-mt6873.c. */
	MUX_CLR_SET_UPD(CLK_TOP_AUDIO_SEL, "audio_sel", audio_parents,
			0x80, 0x84, 0x88, 24, 2, 0x008, 0),
	MUX_CLR_SET_UPD(CLK_TOP_AUD_INTBUS_SEL, "aud_intbus_sel",
			aud_intbus_parents, 0x90, 0x94, 0x98, 0, 2, 0x008, 1),
	MUX_CLR_SET_UPD(CLK_TOP_AUD_ENGEN1_SEL, "aud_engen1_sel",
			aud_engen1_parents, 0xd0, 0xd4, 0xd8, 0, 2, 0x008, 17),
	MUX_CLR_SET_UPD(CLK_TOP_AUD_ENGEN2_SEL, "aud_engen2_sel",
			aud_engen2_parents, 0xd0, 0xd4, 0xd8, 8, 2, 0x008, 18),
	MUX_CLR_SET_UPD(CLK_TOP_AUD_1_SEL, "aud_1_sel", aud_1_parents,
			0xe0, 0xe4, 0xe8, 0, 1, 0x008, 21),
	MUX_CLR_SET_UPD(CLK_TOP_AUD_2_SEL, "aud_2_sel", aud_2_parents,
			0xe0, 0xe4, 0xe8, 8, 1, 0x008, 22),
	MUX_CLR_SET_UPD(CLK_TOP_AUDIO_H_SEL, "audio_h_sel", audio_h_parents,
			0x100, 0x104, 0x108, 0, 2, 0x008, 29),
};

static const struct mtk_gate_regs infra_ao_cg_regs = {
	.sta_ofs = 0x90,
	.clr_ofs = 0x84,
	.set_ofs = 0x80,
};

static const struct mtk_gate_regs infra_ao_cg1_regs = {
	.sta_ofs = 0x94,
	.clr_ofs = 0x8c,
	.set_ofs = 0x88,
};

static const struct mtk_gate_regs infra_ao_cg2_regs = {
	.sta_ofs = 0xac,
	.clr_ofs = 0xa8,
	.set_ofs = 0xa4,
};

static const struct mtk_gate_regs infra_ao_cg3_regs = {
	.sta_ofs = 0xc8,
	.clr_ofs = 0xc4,
	.set_ofs = 0xc0,
};

static const struct mtk_gate_regs infra_ao_cg5_regs = {
	.sta_ofs = 0xd8,
	.clr_ofs = 0xd4,
	.set_ofs = 0xd0,
};

static const struct mtk_gate infra_ao_clks[] = {
	/* MT6875 audio bring-up: INFRA audio bus and 26 MHz bclk gates. */
	GATE_MTK(CLK_INFRA_AO_AUDIO_CG, "infracfg_ao_audio_cg",
		 "axi_sel", &infra_ao_cg1_regs, 25, &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_AUDIO_26M_CG, "infracfg_ao_audio_26m_cg",
		 "f26m_sel", &infra_ao_cg2_regs, 4, &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_PMIC_CG_TMR, "infracfg_ao_pmic_cg_tmr",
		 "f26m_sel", &infra_ao_cg_regs, 0,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_PMIC_CG_AP, "infracfg_ao_pmic_cg_ap",
		 "f26m_sel", &infra_ao_cg_regs, 1,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_GCE_CG, "infracfg_ao_gce_cg",
		 "axi_sel", &infra_ao_cg_regs, 8,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_UART0_CG, "infracfg_ao_uart0_cg",
		 "uart_sel", &infra_ao_cg_regs, 22,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_UART1_CG, "infracfg_ao_uart1_cg",
		 "uart_sel", &infra_ao_cg_regs, 23,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_I2C0_CG, "infracfg_ao_i2c0_cg",
		 "i2c_sel", &infra_ao_cg_regs, 11,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_AP_DMA_PSEUDO_CG,
		 "infracfg_ao_ap_dma_pseudo_cg", "axi_sel",
		 &infra_ao_cg_regs, 12, &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_AP_DMA_CG, "infracfg_ao_ap_dma_cg",
		 "infracfg_ao_ap_dma_pseudo_cg",
		 &infra_ao_cg5_regs, 31, &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_SPI0_CG, "infracfg_ao_spi0_cg",
		 "spi_sel", &infra_ao_cg1_regs, 1,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_SSUSB_CG, "infracfg_ao_ssusb_cg",
		 "usbpll", &infra_ao_cg2_regs, 1,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_SPI1_CG, "infracfg_ao_spi1_cg",
		 "spi_sel", &infra_ao_cg2_regs, 6,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_SPI2_CG, "infracfg_ao_spi2_cg",
		 "spi_sel", &infra_ao_cg2_regs, 9,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_SPI3_CG, "infracfg_ao_spi3_cg",
		 "spi_sel", &infra_ao_cg2_regs, 10,
		 &mtk_clk_gate_ops_setclr),
	/*
	 * The vendor driver parents these two gates on f26m_sel, which is a
	 * fixed 26 MHz clock derived from clk26m. Use clk26m directly, as the
	 * upstream MT8192 clock driver does.
	 */
	GATE_MTK(CLK_INFRA_AO_UNIPRO_SYSCLK_CG,
		 "infracfg_ao_unipro_sysclk_cg", "ufs_sel",
		 &infra_ao_cg2_regs, 11, &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_UNIPRO_TICK_CG,
		 "infracfg_ao_unipro_tick_cg", "clk26m",
		 &infra_ao_cg2_regs, 12, &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_UFS_MP_SAP_BCLK_CG,
		 "infracfg_ao_ufs_mp_sap_bclk_cg", "clk26m",
		 &infra_ao_cg2_regs, 13, &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_UFS_CG, "infracfg_ao_ufs_cg", "ufs_sel",
		 &infra_ao_cg2_regs, 28, &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_AES_UFSFDE_CG,
		 "infracfg_ao_aes_ufsfde_cg", "aes_ufsfde_sel",
		 &infra_ao_cg2_regs, 29, &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_UFS_TICK_CG, "infracfg_ao_ufs_tick_cg",
		 "ufs_sel", &infra_ao_cg2_regs, 30,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_SSUSB_XHCI_CG, "infracfg_ao_ssusb_xhci_cg",
		 "ssusb_xhci_sel", &infra_ao_cg2_regs, 31,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_SPI4_CG, "infracfg_ao_spi4_cg",
		 "spi_sel", &infra_ao_cg2_regs, 25,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_SPI5_CG, "infracfg_ao_spi5_cg",
		 "spi_sel", &infra_ao_cg2_regs, 26,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_SPI6_CG, "infracfg_ao_spi6_cg",
		 "spi_sel", &infra_ao_cg3_regs, 30,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(CLK_INFRA_AO_SPI7_CG, "infracfg_ao_spi7_cg",
		 "spi_sel", &infra_ao_cg3_regs, 31,
		 &mtk_clk_gate_ops_setclr),
	/* WMT/CONNSYS AP-MCU CCIF4 bus gate; vendor ID 113, CG3 bit 28. */
	GATE_MTK(CLK_INFRA_AO_CCIF4_AP_CG, "infracfg_ao_ccif4_ap_cg",
		 "axi_sel", &infra_ao_cg3_regs, 28,
		 &mtk_clk_gate_ops_setclr),
	/* WMT/BTIF AP-MCU transport gate; vendor ID 28, CG0 bit 31. */
	GATE_MTK(CLK_INFRA_AO_BTIF_CG, "infracfg_ao_btif_cg",
		 "axi_sel", &infra_ao_cg_regs, 31,
		 &mtk_clk_gate_ops_setclr),
};

static const struct mtk_gate_regs imp_iic_wrap_w_cg_regs = {
	.sta_ofs = 0xe00,
	.clr_ofs = 0xe04,
	.set_ofs = 0xe08,
};

#define GATE_IMP_IIC_WRAP_W(_id, _name, _parent, _shift)		\
	GATE_MTK_FLAGS(_id, _name, _parent, &imp_iic_wrap_w_cg_regs,	\
		       _shift, &mtk_clk_gate_ops_setclr,		\
		       CLK_OPS_PARENT_ENABLE)

static const struct mtk_gate imp_iic_wrap_w_clks[] = {
	GATE_IMP_IIC_WRAP_W(CLK_IMP_IIC_WRAP_W_AP_I2C5_CG_RO,
			    "imp_iic_wrap_w_ap_i2c5_cg_ro",
			    "infracfg_ao_i2c0_cg", 0),
};

static const struct mtk_gate_regs imp_iic_wrap_n_cg_regs = {
	.sta_ofs = 0xe00,
	.clr_ofs = 0xe04,
	.set_ofs = 0xe08,
};

#define GATE_IMP_IIC_WRAP_N(_id, _name, _parent, _shift)		\
	GATE_MTK_FLAGS(_id, _name, _parent, &imp_iic_wrap_n_cg_regs,	\
		       _shift, &mtk_clk_gate_ops_setclr,		\
		       CLK_OPS_PARENT_ENABLE)

static const struct mtk_gate imp_iic_wrap_n_clks[] = {
	GATE_IMP_IIC_WRAP_N(CLK_IMP_IIC_WRAP_N_AP_I2C0_CG_RO,
			    "imp_iic_wrap_n_ap_i2c0_cg_ro",
			    "infracfg_ao_i2c0_cg", 0),
	GATE_IMP_IIC_WRAP_N(CLK_IMP_IIC_WRAP_N_AP_I2C6_CG_RO,
			    "imp_iic_wrap_n_ap_i2c6_cg_ro",
			    "infracfg_ao_i2c0_cg", 1),
};

static const struct mtk_gate_regs imp_iic_wrap_s_cg_regs = {
	.sta_ofs = 0xe00,
	.clr_ofs = 0xe04,
	.set_ofs = 0xe08,
};

#define GATE_IMP_IIC_WRAP_S(_id, _name, _parent, _shift)		\
	GATE_MTK_FLAGS(_id, _name, _parent, &imp_iic_wrap_s_cg_regs,	\
		       _shift, &mtk_clk_gate_ops_setclr,		\
		       CLK_OPS_PARENT_ENABLE)

static const struct mtk_gate imp_iic_wrap_s_clks[] = {
	GATE_IMP_IIC_WRAP_S(CLK_IMP_IIC_WRAP_S_AP_I2C9_CG_RO,
			    "imp_iic_wrap_s_ap_i2c9_cg_ro",
			    "infracfg_ao_i2c0_cg", 2),
};

/*
 * The DT clock IDs are sparse. Keep the clk_hw_onecell_data allocation size
 * separate from the number of clocks in each registration array.
 */
struct mt6873_clk_desc {
	unsigned int num_clk_ids;
	const struct mtk_fixed_clk *fixed_clks;
	unsigned int num_fixed_clks;
	const struct mtk_fixed_factor *factor_clks;
	unsigned int num_factor_clks;
	const struct mtk_mux *mux_clks;
	unsigned int num_mux_clks;
	const struct mtk_gate *gate_clks;
	unsigned int num_gate_clks;
	const struct mtk_composite *composite_clks;
	unsigned int num_composite_clks;
};

static const struct mt6873_clk_desc topck_desc = {
	.num_clk_ids = CLK_TOP_NR_CLK,
	.fixed_clks = top_fixed_clks,
	.num_fixed_clks = ARRAY_SIZE(top_fixed_clks),
	.factor_clks = top_divs,
	.num_factor_clks = ARRAY_SIZE(top_divs),
	.mux_clks = top_muxes,
	.num_mux_clks = ARRAY_SIZE(top_muxes),
	.composite_clks = top_aud_composites,
	.num_composite_clks = ARRAY_SIZE(top_aud_composites),
};

static const struct mt6873_clk_desc infra_ao_desc = {
	.num_clk_ids = CLK_INFRA_AO_NR_CLK,
	.gate_clks = infra_ao_clks,
	.num_gate_clks = ARRAY_SIZE(infra_ao_clks),
};

static const struct mt6873_clk_desc imp_iic_wrap_w_desc = {
	.num_clk_ids = CLK_IMP_IIC_WRAP_W_NR_CLK,
	.gate_clks = imp_iic_wrap_w_clks,
	.num_gate_clks = ARRAY_SIZE(imp_iic_wrap_w_clks),
};

static const struct mt6873_clk_desc imp_iic_wrap_n_desc = {
	.num_clk_ids = CLK_IMP_IIC_WRAP_N_NR_CLK,
	.gate_clks = imp_iic_wrap_n_clks,
	.num_gate_clks = ARRAY_SIZE(imp_iic_wrap_n_clks),
};

static const struct mt6873_clk_desc imp_iic_wrap_s_desc = {
	.num_clk_ids = CLK_IMP_IIC_WRAP_S_NR_CLK,
	.gate_clks = imp_iic_wrap_s_clks,
	.num_gate_clks = ARRAY_SIZE(imp_iic_wrap_s_clks),
};

static bool clk_mt6873_root_is_supported(void)
{
	return of_device_is_compatible(of_root, "mediatek,MT6873") ||
	       of_device_is_compatible(of_root, "mediatek,mt6873");
}

/*
 * MFGPLL must not be reprogrammed while mfg_pll_sel drives the GPU from it.
 * Park the mux on its first parent (mfg_ref_sel -> clk26m) for the rate
 * change, then restore the original parent. The mux callback is invoked by
 * the common clock framework when a consumer such as Panfrost scales through
 * mfg_bg3d -> mfg_pll_sel -> mfgpll.
 */
static int clk_mt6873_register_mfg_mux_notifier(struct device *dev,
						struct clk *mfg_mux_clk)
{
	struct mtk_mux_nb *mfg_mux_nb;
	int i;

	if (!mfg_mux_clk)
		return -EINVAL;

	mfg_mux_nb = devm_kzalloc(dev, sizeof(*mfg_mux_nb), GFP_KERNEL);
	if (!mfg_mux_nb)
		return -ENOMEM;

	for (i = 0; i < ARRAY_SIZE(top_muxes); i++)
		if (top_muxes[i].id == CLK_TOP_MUX_MFG_PLL)
			break;
	if (i == ARRAY_SIZE(top_muxes))
		return -EINVAL;

	mfg_mux_nb->ops = top_muxes[i].ops;
	mfg_mux_nb->bypass_index = 0; /* mfg_ref_sel -> clk26m */

	return devm_mtk_clk_mux_notifier_register(dev, mfg_mux_clk,
						  mfg_mux_nb);
}

static int clk_mt6873_probe(struct platform_device *pdev)
{
	const struct mt6873_clk_desc *desc;
	struct clk_hw_onecell_data *clk_data;
	struct device_node *node = pdev->dev.of_node;
	void __iomem *base = NULL;
	int ret;

	if (!clk_mt6873_root_is_supported())
		return -ENODEV;

	desc = device_get_match_data(&pdev->dev);
	if (!desc)
		return -EINVAL;

	clk_data = mtk_alloc_clk_data(desc->num_clk_ids);
	if (!clk_data)
		return -ENOMEM;

	if (desc->fixed_clks) {
		ret = mtk_clk_register_fixed_clks(desc->fixed_clks,
						  desc->num_fixed_clks,
						  clk_data);
		if (ret)
			goto free_clk_data;
	}

	if (desc->factor_clks) {
		ret = mtk_clk_register_factors(desc->factor_clks,
					       desc->num_factor_clks, clk_data);
		if (ret)
			goto unregister_fixed_clks;
	}

	if (desc->mux_clks) {
		ret = mtk_clk_register_muxes(&pdev->dev, desc->mux_clks,
					     desc->num_mux_clks, node,
					     &mt6873_clk_lock, clk_data);
		if (ret)
			goto unregister_factors;
	}

	if (desc->composite_clks) {
		base = of_iomap(node, 0);
		if (!base) {
			ret = -ENOMEM;
			goto unregister_muxes;
		}
		ret = mtk_clk_register_composites(&pdev->dev,
						 desc->composite_clks,
						 desc->num_composite_clks,
						 base, &mt6873_clk_lock, clk_data);
		if (ret) {
			iounmap(base);
			goto unregister_muxes;
		}
	}

	if (desc->gate_clks) {
		ret = mtk_clk_register_gates(&pdev->dev, node, desc->gate_clks,
					     desc->num_gate_clks, clk_data);
		if (ret)
			goto unregister_composites;
	}

	if (desc == &topck_desc) {
		ret = clk_mt6873_register_mfg_mux_notifier(&pdev->dev,
				clk_data->hws[CLK_TOP_MUX_MFG_PLL]->clk);
		if (ret)
			goto unregister_gates;
	}

	ret = of_clk_add_hw_provider(node, of_clk_hw_onecell_get, clk_data);
	if (ret)
		goto unregister_gates;

	platform_set_drvdata(pdev, clk_data);
	return 0;

unregister_gates:
	if (desc->gate_clks)
		mtk_clk_unregister_gates(desc->gate_clks, desc->num_gate_clks,
					 clk_data);
unregister_composites:
	if (desc->composite_clks) {
		mtk_clk_unregister_composites(desc->composite_clks,
					      desc->num_composite_clks, clk_data);
		if (base)
			iounmap(base);
	}
unregister_muxes:
	if (desc->mux_clks)
		mtk_clk_unregister_muxes(desc->mux_clks, desc->num_mux_clks,
					 clk_data);
unregister_factors:
	if (desc->factor_clks)
		mtk_clk_unregister_factors(desc->factor_clks,
					   desc->num_factor_clks, clk_data);
unregister_fixed_clks:
	if (desc->fixed_clks)
		mtk_clk_unregister_fixed_clks(desc->fixed_clks,
					      desc->num_fixed_clks, clk_data);
free_clk_data:
	mtk_free_clk_data(clk_data);
	return ret;
}

static void clk_mt6873_remove(struct platform_device *pdev)
{
	const struct mt6873_clk_desc *desc;
	struct clk_hw_onecell_data *clk_data;

	desc = device_get_match_data(&pdev->dev);
	clk_data = platform_get_drvdata(pdev);
	if (!desc || !clk_data)
		return;

	of_clk_del_provider(pdev->dev.of_node);
	if (desc->composite_clks)
		mtk_clk_unregister_composites(desc->composite_clks,
					      desc->num_composite_clks, clk_data);
	if (desc->gate_clks)
		mtk_clk_unregister_gates(desc->gate_clks, desc->num_gate_clks,
					 clk_data);
	if (desc->mux_clks)
		mtk_clk_unregister_muxes(desc->mux_clks, desc->num_mux_clks,
					 clk_data);
	if (desc->factor_clks)
		mtk_clk_unregister_factors(desc->factor_clks,
					   desc->num_factor_clks, clk_data);
	if (desc->fixed_clks)
		mtk_clk_unregister_fixed_clks(desc->fixed_clks,
					      desc->num_fixed_clks, clk_data);
	mtk_free_clk_data(clk_data);
}

static const struct of_device_id clk_mt6873_of_match[] = {
	{ .compatible = "mediatek,mt6873-topckgen", .data = &topck_desc },
	{ .compatible = "mediatek,mt6873-infracfg_ao",
	  .data = &infra_ao_desc },
	{ .compatible = "mediatek,mt6873-imp_iic_wrap_n",
	  .data = &imp_iic_wrap_n_desc },
	{ .compatible = "mediatek,mt6873-imp_iic_wrap_s",
	  .data = &imp_iic_wrap_s_desc },
	{ .compatible = "mediatek,mt6873-imp_iic_wrap_w",
	  .data = &imp_iic_wrap_w_desc },
	{ .compatible = "mediatek,topckgen", .data = &topck_desc },
	{ .compatible = "mediatek,infracfg_ao", .data = &infra_ao_desc },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, clk_mt6873_of_match);

static struct platform_driver clk_mt6873_driver = {
	.driver = {
		.name = "clk-mt6873",
		.of_match_table = clk_mt6873_of_match,
	},
	.probe = clk_mt6873_probe,
	.remove = clk_mt6873_remove,
};
module_platform_driver(clk_mt6873_driver);

MODULE_DESCRIPTION("MediaTek MT6873 minimal bring-up and display clocks");
MODULE_LICENSE("GPL");
