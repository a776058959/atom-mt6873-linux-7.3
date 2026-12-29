/* SPDX-License-Identifier: GPL-2.0-only */

#ifndef __SOC_MEDIATEK_MT6875_PM_DOMAINS_H
#define __SOC_MEDIATEK_MT6875_PM_DOMAINS_H

#include "mtk-pm-domains.h"
#include <dt-bindings/power/mediatek,mt6875-power.h>

/*
 * MT6875 power-domain support.
 *
 * CONN and DIS are described here. Both remain default-off until their
 * consumers are brought up. DIS uses the MT6875 vendor power-control offsets,
 * status bit, SRAM bits and bus-protection sequence below; its clock topology
 * comes from the MT6875 topckgen and MMSYS providers in the board DTS.
 */
static enum scpsys_bus_prot_block scpsys_bus_prot_blocks_mt6875[] = {
	BUS_PROT_BLOCK_INFRA
};

static const struct scpsys_domain_data scpsys_domain_data_mt6875[] = {
	[MT6875_POWER_DOMAIN_CONN] = {
		.name = "conn",
		.sta_mask = BIT(1),
		.ctl_offs = 0x0304,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = 0,
		.sram_pdn_ack_bits = 0,
		.bp_cfg = {
			BUS_PROT_WR(INFRA,
				    MT6875_TOP_AXI_PROT_EN_CONN,
				    MT6875_TOP_AXI_PROT_EN_SET,
				    MT6875_TOP_AXI_PROT_EN_CLR,
				    MT6875_TOP_AXI_PROT_EN_STA1),
			BUS_PROT_WR(INFRA,
				    MT6875_TOP_AXI_PROT_EN_CONN_2ND,
				    MT6875_TOP_AXI_PROT_EN_SET,
				    MT6875_TOP_AXI_PROT_EN_CLR,
				    MT6875_TOP_AXI_PROT_EN_STA1),
			BUS_PROT_WR(INFRA,
				    MT6875_TOP_AXI_PROT_EN_1_CONN,
				    MT6875_TOP_AXI_PROT_EN_1_SET,
				    MT6875_TOP_AXI_PROT_EN_1_CLR,
				    MT6875_TOP_AXI_PROT_EN_1_STA1),
		},
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF,
	},
	[MT6875_POWER_DOMAIN_AUDIO] = {
		.name = "audio",
		.sta_mask = BIT(21),
		.ctl_offs = 0x0354,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = GENMASK(8, 8),
		.sram_pdn_ack_bits = GENMASK(12, 12),
		.bp_cfg = {
			BUS_PROT_WR(INFRA,
				    MT8192_TOP_AXI_PROT_EN_2_AUDIO,
				    MT8192_TOP_AXI_PROT_EN_2_SET,
				    MT8192_TOP_AXI_PROT_EN_2_CLR,
				    MT8192_TOP_AXI_PROT_EN_2_STA1),
		},
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF,
	},
	[MT6875_POWER_DOMAIN_MFG0] = {
		.name = "mfg0",
		.sta_mask = BIT(2),
		.ctl_offs = 0x0308,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = GENMASK(8, 8),
		.sram_pdn_ack_bits = GENMASK(12, 12),
		.caps = MTK_SCPD_DOMAIN_SUPPLY | MTK_SCPD_KEEP_DEFAULT_OFF,
	},
	[MT6875_POWER_DOMAIN_MFG1] = {
		.name = "mfg1",
		.sta_mask = BIT(3),
		.ctl_offs = 0x030c,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = GENMASK(8, 8),
		.sram_pdn_ack_bits = GENMASK(12, 12),
		.bp_cfg = {
			BUS_PROT_WR(INFRA,
				    MT6875_TOP_AXI_PROT_EN_1_MFG1,
				    MT6875_TOP_AXI_PROT_EN_1_SET,
				    MT6875_TOP_AXI_PROT_EN_1_CLR,
				    MT6875_TOP_AXI_PROT_EN_1_STA1),
			BUS_PROT_WR(INFRA,
				    MT6875_TOP_AXI_PROT_EN_2_MFG1,
				    MT6875_TOP_AXI_PROT_EN_2_SET,
				    MT6875_TOP_AXI_PROT_EN_2_CLR,
				    MT6875_TOP_AXI_PROT_EN_2_STA1),
			BUS_PROT_WR(INFRA,
				    MT6875_TOP_AXI_PROT_EN_MFG1,
				    MT6875_TOP_AXI_PROT_EN_SET,
				    MT6875_TOP_AXI_PROT_EN_CLR,
				    MT6875_TOP_AXI_PROT_EN_STA1),
			BUS_PROT_WR(INFRA,
				    MT6875_TOP_AXI_PROT_EN_2_MFG1_2ND,
				    MT6875_TOP_AXI_PROT_EN_2_SET,
				    MT6875_TOP_AXI_PROT_EN_2_CLR,
				    MT6875_TOP_AXI_PROT_EN_2_STA1),
		},
		.caps = MTK_SCPD_DOMAIN_SUPPLY | MTK_SCPD_KEEP_DEFAULT_OFF,
	},
	[MT6875_POWER_DOMAIN_MFG2] = {
		.name = "mfg2",
		.sta_mask = BIT(4),
		.ctl_offs = 0x0310,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = GENMASK(8, 8),
		.sram_pdn_ack_bits = GENMASK(12, 12),
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF,
	},
	[MT6875_POWER_DOMAIN_MFG3] = {
		.name = "mfg3",
		.sta_mask = BIT(5),
		.ctl_offs = 0x0314,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = GENMASK(8, 8),
		.sram_pdn_ack_bits = GENMASK(12, 12),
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF,
	},
	[MT6875_POWER_DOMAIN_MFG4] = {
		.name = "mfg4",
		.sta_mask = BIT(6),
		.ctl_offs = 0x0318,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = GENMASK(8, 8),
		.sram_pdn_ack_bits = GENMASK(12, 12),
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF,
	},
	[MT6875_POWER_DOMAIN_MFG5] = {
		.name = "mfg5",
		.sta_mask = BIT(7),
		.ctl_offs = 0x031c,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = GENMASK(8, 8),
		.sram_pdn_ack_bits = GENMASK(12, 12),
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF,
	},
	[MT6875_POWER_DOMAIN_MFG6] = {
		.name = "mfg6",
		.sta_mask = BIT(8),
		.ctl_offs = 0x0320,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = GENMASK(8, 8),
		.sram_pdn_ack_bits = GENMASK(12, 12),
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF,
	},
	[MT6875_POWER_DOMAIN_DIS] = {
		.name = "disp",
		.sta_mask = BIT(20),
		.ctl_offs = 0x0350,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = GENMASK(8, 8),
		.sram_pdn_ack_bits = GENMASK(12, 12),
		.bp_cfg = {
			BUS_PROT_WR_IGN(INFRA,
					MT6875_TOP_AXI_PROT_EN_MM_DISP,
					MT6875_TOP_AXI_PROT_EN_MM_SET,
					MT6875_TOP_AXI_PROT_EN_MM_CLR,
					MT6875_TOP_AXI_PROT_EN_MM_STA1),
			BUS_PROT_WR_IGN(INFRA,
					MT6875_TOP_AXI_PROT_EN_MM_2_DISP,
					MT6875_TOP_AXI_PROT_EN_MM_2_SET,
					MT6875_TOP_AXI_PROT_EN_MM_2_CLR,
					MT6875_TOP_AXI_PROT_EN_MM_2_STA1),
			BUS_PROT_WR_IGN(INFRA,
				    MT6875_TOP_AXI_PROT_EN_DISP,
				    MT6875_TOP_AXI_PROT_EN_SET,
				    MT6875_TOP_AXI_PROT_EN_CLR,
				    MT6875_TOP_AXI_PROT_EN_STA1),
			BUS_PROT_WR_IGN(INFRA,
				    MT6875_TOP_AXI_PROT_EN_MM_DISP_2ND,
				    MT6875_TOP_AXI_PROT_EN_MM_SET,
				    MT6875_TOP_AXI_PROT_EN_MM_CLR,
				    MT6875_TOP_AXI_PROT_EN_MM_STA1),
			BUS_PROT_WR_IGN(INFRA,
				    MT6875_TOP_AXI_PROT_EN_MM_2_DISP_2ND,
				    MT6875_TOP_AXI_PROT_EN_MM_2_SET,
				    MT6875_TOP_AXI_PROT_EN_MM_2_CLR,
				    MT6875_TOP_AXI_PROT_EN_MM_2_STA1),
		},
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF,
	},
};

static const struct scpsys_soc_data mt6875_scpsys_data = {
	.domains_data = scpsys_domain_data_mt6875,
	.num_domains = ARRAY_SIZE(scpsys_domain_data_mt6875),
	.bus_prot_blocks = scpsys_bus_prot_blocks_mt6875,
	.num_bus_prot_blocks = ARRAY_SIZE(scpsys_bus_prot_blocks_mt6875),
};

#endif /* __SOC_MEDIATEK_MT6875_PM_DOMAINS_H */
