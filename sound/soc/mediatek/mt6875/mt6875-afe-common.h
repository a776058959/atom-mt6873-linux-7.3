/* SPDX-License-Identifier: GPL-2.0 */
/*
 * mt6875-afe-common.h  --  Mediatek 6875 audio driver definitions
 *
 * Copyright (c) 2020 MediaTek Inc.
 * Author: Shane Chien <shane.chien@mediatek.com>
 */

#ifndef _MT_6875_AFE_COMMON_H_
#define _MT_6875_AFE_COMMON_H_

#include <linux/list.h>
#include <linux/regmap.h>
#include <sound/soc.h>

#include "../common/mtk-base-afe.h"
#include "mt6875-reg.h"

enum {
	MT6875_MEMIF_DL1,
	MT6875_MEMIF_DL12,
	MT6875_MEMIF_DL2,
	MT6875_MEMIF_DL3,
	MT6875_MEMIF_DL4,
	MT6875_MEMIF_DL5,
	MT6875_MEMIF_DL6,
	MT6875_MEMIF_DL7,
	MT6875_MEMIF_DL8,
	MT6875_MEMIF_DL9,
	MT6875_MEMIF_DAI,
	MT6875_MEMIF_DAI2,
	MT6875_MEMIF_MOD_DAI,
	MT6875_MEMIF_VUL12,
	MT6875_MEMIF_VUL2,
	MT6875_MEMIF_VUL3,
	MT6875_MEMIF_VUL4,
	MT6875_MEMIF_VUL5,
	MT6875_MEMIF_VUL6,
	MT6875_MEMIF_AWB,
	MT6875_MEMIF_AWB2,
	MT6875_MEMIF_HDMI,
	MT6875_MEMIF_NUM,
	MT6875_DAI_ADDA = MT6875_MEMIF_NUM,
	MT6875_DAI_ADDA_CH34,
	MT6875_DAI_AP_DMIC,
	MT6875_DAI_AP_DMIC_CH34,
	MT6875_DAI_VOW,
	MT6875_DAI_CONNSYS_I2S,
	MT6875_DAI_I2S_0,
	MT6875_DAI_I2S_1,
	MT6875_DAI_I2S_2,
	MT6875_DAI_I2S_3,
	MT6875_DAI_I2S_5,
	MT6875_DAI_I2S_6,
	MT6875_DAI_I2S_7,
	MT6875_DAI_I2S_8,
	MT6875_DAI_I2S_9,
	MT6875_DAI_HW_GAIN_1,
	MT6875_DAI_HW_GAIN_2,
	MT6875_DAI_SRC_1,
	MT6875_DAI_SRC_2,
	MT6875_DAI_PCM_1,
	MT6875_DAI_PCM_2,
	MT6875_DAI_TDM,
	MT6875_DAI_NUM,
};

enum {
	MT6875_IRQ_0,
	MT6875_IRQ_1,
	MT6875_IRQ_2,
	MT6875_IRQ_3,
	MT6875_IRQ_4,
	MT6875_IRQ_5,
	MT6875_IRQ_6,
	MT6875_IRQ_7,
	MT6875_IRQ_8,
	MT6875_IRQ_9,
	MT6875_IRQ_10,
	MT6875_IRQ_11,
	MT6875_IRQ_12,
	MT6875_IRQ_13,
	MT6875_IRQ_14,
	MT6875_IRQ_15,
	MT6875_IRQ_16,
	MT6875_IRQ_17,
	MT6875_IRQ_18,
	MT6875_IRQ_19,
	MT6875_IRQ_20,
	MT6875_IRQ_21,
	MT6875_IRQ_22,
	MT6875_IRQ_23,
	MT6875_IRQ_24,
	MT6875_IRQ_25,
	MT6875_IRQ_26,
	MT6875_IRQ_31,	/* used only for TDM */
	MT6875_IRQ_NUM,
};

enum {
	MTKAIF_PROTOCOL_1 = 0,
	MTKAIF_PROTOCOL_2,
	MTKAIF_PROTOCOL_2_CLK_P2,
};

enum {
	MTK_AFE_ADDA_DL_GAIN_MUTE = 0,
	MTK_AFE_ADDA_DL_GAIN_NORMAL = 0xf74f,
	/* SA suggest apply -0.3db to audio/speech path */
};

/* MCLK */
enum {
	MT6875_I2S0_MCK = 0,
	MT6875_I2S1_MCK,
	MT6875_I2S2_MCK,
	MT6875_I2S3_MCK,
	MT6875_I2S4_MCK,
	MT6875_I2S4_BCK,
	MT6875_I2S5_MCK,
	MT6875_I2S6_MCK,
	MT6875_I2S7_MCK,
	MT6875_I2S8_MCK,
	MT6875_I2S9_MCK,
	MT6875_MCK_NUM,
};

struct clk;

struct mt6875_afe_private {
	struct clk **clk;
	struct regmap *topckgen;
	struct regmap *apmixedsys;
	struct regmap *infracfg;
	int stf_positive_gain_db;
	int pm_runtime_bypass_reg_ctl;

	/* dai */
	bool dai_on[MT6875_DAI_NUM];
	void *dai_priv[MT6875_DAI_NUM];

	/* adda */
	int mtkaif_protocol;
	int mtkaif_chosen_phase[4];
	int mtkaif_phase_cycle[4];
	int mtkaif_calibration_num_phase;
	int mtkaif_dmic;
	int mtkaif_dmic_ch34;
	int mtkaif_adda6_only;

	/* mck */
	int mck_rate[MT6875_MCK_NUM];
};

int mt6875_dai_adda_register(struct mtk_base_afe *afe);
int mt6875_dai_i2s_register(struct mtk_base_afe *afe);
int mt6875_dai_hw_gain_register(struct mtk_base_afe *afe);
int mt6875_dai_src_register(struct mtk_base_afe *afe);
int mt6875_dai_pcm_register(struct mtk_base_afe *afe);
int mt6875_dai_tdm_register(struct mtk_base_afe *afe);

int mt6875_dai_i2s_set_share(struct mtk_base_afe *afe, const char *main_i2s_name,
			     const char *secondary_i2s_name);

unsigned int mt6875_general_rate_transform(struct device *dev,
					   unsigned int rate);
unsigned int mt6875_rate_transform(struct device *dev,
				   unsigned int rate, int aud_blk);

int mt6875_dai_set_priv(struct mtk_base_afe *afe, int id,
			int priv_size, const void *priv_data);

#endif
