// SPDX-License-Identifier: GPL-2.0
/*
 * mt6875-mt6359.c - minimal MT6875 (MT6873 platform) sound card
 * DL1 playback -> ADDA -> MT6359 codec AIF1 (MTKAIF protocol 2).
 * Derived from sound/soc/mediatek/mt8192/mt8192-mt6359-rt1015-rt5682.c.
 */

#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/slab.h>
#include <sound/soc.h>
#include <sound/pcm_params.h>

#include "../../codecs/cs35l41.h"
#include "../../codecs/mt6359.h"
#include "../common/mtk-afe-platform-driver.h"
#include "../common/mtk-soundcard-driver.h"
#include "mt6875-afe-common.h"
#include "mt6875-afe-clk.h"

#define DRIVER_NAME "mt6875-mt6359"
#define CARD_NAME "mt6875-mt6359"

static int mt6875_mt6359_mtkaif_calibration(struct snd_soc_pcm_runtime *rtd)
{
	struct snd_soc_component *cmpnt_afe =
		snd_soc_rtdcom_lookup(rtd, AFE_PCM_NAME);
	struct snd_soc_component *cmpnt_codec =
		snd_soc_rtd_to_codec(rtd, 0)->component;
	struct mtk_base_afe *afe = snd_soc_component_get_drvdata(cmpnt_afe);
	struct mt6875_afe_private *afe_priv = afe->platform_priv;
	int phase;
	unsigned int monitor;
	int test_done_1, test_done_2, test_done_3;
	int cycle_1, cycle_2, cycle_3;
	int prev_cycle_1, prev_cycle_2, prev_cycle_3;
	int chosen_phase_1, chosen_phase_2, chosen_phase_3;
	int counter;
	int mtkaif_calib_ok;
	int ret = 0;

	ret = pm_runtime_resume_and_get(afe->dev);
	if (ret < 0)
		return ret;

	mt6359_mtkaif_calibration_enable(cmpnt_codec);

	/* set clock protocol 2 */
	regmap_update_bits(afe->regmap, AFE_AUD_PAD_TOP, 0xff, 0x38);
	regmap_update_bits(afe->regmap, AFE_AUD_PAD_TOP, 0xff, 0x39);

	/* set test type to synchronizer pulse */
	regmap_update_bits(afe_priv->topckgen,
			   CKSYS_AUD_TOP_CFG, 0xffff, 0x4);

	mtkaif_calib_ok = true;
	afe_priv->mtkaif_calibration_num_phase = 42;	/* mt6359: 0 ~ 42 */
	afe_priv->mtkaif_chosen_phase[0] = -1;
	afe_priv->mtkaif_chosen_phase[1] = -1;
	afe_priv->mtkaif_chosen_phase[2] = -1;

	for (phase = 0;
	     phase <= afe_priv->mtkaif_calibration_num_phase &&
	     mtkaif_calib_ok;
	     phase++) {
		mt6359_set_mtkaif_calibration_phase(cmpnt_codec,
						    phase, phase, phase);

		regmap_update_bits(afe_priv->topckgen,
				   CKSYS_AUD_TOP_CFG, 0x1, 0x1);

		test_done_1 = 0;
		test_done_2 = 0;
		test_done_3 = 0;
		cycle_1 = -1;
		cycle_2 = -1;
		cycle_3 = -1;
		counter = 0;
		while (test_done_1 == 0 ||
		       test_done_2 == 0 ||
		       test_done_3 == 0) {
			regmap_read(afe_priv->topckgen,
				    CKSYS_AUD_TOP_MON, &monitor);

			test_done_1 = (monitor >> 28) & 0x1;
			test_done_2 = (monitor >> 29) & 0x1;
			test_done_3 = (monitor >> 30) & 0x1;
			if (test_done_1 == 1)
				cycle_1 = monitor & 0xf;

			if (test_done_2 == 1)
				cycle_2 = (monitor >> 4) & 0xf;

			if (test_done_3 == 1)
				cycle_3 = (monitor >> 8) & 0xf;

			/* handle if never test done */
			if (++counter > 10000) {
				dev_err(afe->dev, "%s(), test fail, cycle_1 %d, cycle_2 %d, cycle_3 %d, monitor 0x%x\n",
					__func__,
					cycle_1, cycle_2, cycle_3, monitor);
				mtkaif_calib_ok = false;
				break;
			}
		}

		if (phase == 0) {
			prev_cycle_1 = cycle_1;
			prev_cycle_2 = cycle_2;
			prev_cycle_3 = cycle_3;
		}

		if (cycle_1 != prev_cycle_1 &&
		    afe_priv->mtkaif_chosen_phase[0] < 0) {
			afe_priv->mtkaif_chosen_phase[0] = phase - 1;
			afe_priv->mtkaif_phase_cycle[0] = prev_cycle_1;
		}

		if (cycle_2 != prev_cycle_2 &&
		    afe_priv->mtkaif_chosen_phase[1] < 0) {
			afe_priv->mtkaif_chosen_phase[1] = phase - 1;
			afe_priv->mtkaif_phase_cycle[1] = prev_cycle_2;
		}

		if (cycle_3 != prev_cycle_3 &&
		    afe_priv->mtkaif_chosen_phase[2] < 0) {
			afe_priv->mtkaif_chosen_phase[2] = phase - 1;
			afe_priv->mtkaif_phase_cycle[2] = prev_cycle_3;
		}

		regmap_update_bits(afe_priv->topckgen,
				   CKSYS_AUD_TOP_CFG, 0x1, 0x0);

		if (afe_priv->mtkaif_chosen_phase[0] >= 0 &&
		    afe_priv->mtkaif_chosen_phase[1] >= 0 &&
		    afe_priv->mtkaif_chosen_phase[2] >= 0)
			break;
	}

	if (afe_priv->mtkaif_chosen_phase[0] < 0)
		chosen_phase_1 = 0;
	else
		chosen_phase_1 = afe_priv->mtkaif_chosen_phase[0];

	if (afe_priv->mtkaif_chosen_phase[1] < 0)
		chosen_phase_2 = 0;
	else
		chosen_phase_2 = afe_priv->mtkaif_chosen_phase[1];

	if (afe_priv->mtkaif_chosen_phase[2] < 0)
		chosen_phase_3 = 0;
	else
		chosen_phase_3 = afe_priv->mtkaif_chosen_phase[2];

	mt6359_set_mtkaif_calibration_phase(cmpnt_codec,
					    chosen_phase_1,
					    chosen_phase_2,
					    chosen_phase_3);

	/* disable rx fifo */
	regmap_update_bits(afe->regmap, AFE_AUD_PAD_TOP, 0xff, 0x38);

	mt6359_mtkaif_calibration_disable(cmpnt_codec);

	pm_runtime_put(afe->dev);

	dev_dbg(afe->dev, "%s(), mtkaif_chosen_phase[0/1/2]:%d/%d/%d\n",
		__func__,
		afe_priv->mtkaif_chosen_phase[0],
		afe_priv->mtkaif_chosen_phase[1],
		afe_priv->mtkaif_chosen_phase[2]);

	return ret;
}


static int mt6875_mt6359_init(struct snd_soc_pcm_runtime *rtd)
{
	struct snd_soc_component *cmpnt_afe = snd_soc_rtdcom_lookup(rtd, AFE_PCM_NAME);
	struct snd_soc_component *cmpnt_codec = snd_soc_rtd_to_codec(rtd, 0)->component;
	struct mtk_base_afe *afe = snd_soc_component_get_drvdata(cmpnt_afe);
	struct mt6875_afe_private *afe_priv = afe->platform_priv;

	mt6359_set_mtkaif_protocol(cmpnt_codec, MT6359_MTKAIF_PROTOCOL_2_CLK_P2);
	afe_priv->mtkaif_protocol = MTKAIF_PROTOCOL_2_CLK_P2;
	return mt6875_mt6359_mtkaif_calibration(rtd);
}

SND_SOC_DAILINK_DEFS(playback1,
		     DAILINK_COMP_ARRAY(COMP_CPU("DL1")),
		     DAILINK_COMP_ARRAY(COMP_DUMMY()),
		     DAILINK_COMP_ARRAY(COMP_EMPTY()));

SND_SOC_DAILINK_DEFS(primary_codec,
		     DAILINK_COMP_ARRAY(COMP_CPU("ADDA")),
		     DAILINK_COMP_ARRAY(COMP_CODEC("mt6359-sound",
						   "mt6359-snd-codec-aif1")),
		     DAILINK_COMP_ARRAY(COMP_EMPTY()));

SND_SOC_DAILINK_DEFS(playback2,
		     DAILINK_COMP_ARRAY(COMP_CPU("DL2")),
		     DAILINK_COMP_ARRAY(COMP_DUMMY()),
		     DAILINK_COMP_ARRAY(COMP_EMPTY()));

SND_SOC_DAILINK_DEFS(speaker_i2s3,
		     DAILINK_COMP_ARRAY(COMP_CPU("I2S3")),
		     DAILINK_COMP_ARRAY(COMP_CODEC("cs35l41.2-0040",
						   "cs35l41-pcm")),
		     DAILINK_COMP_ARRAY(COMP_EMPTY()));

static int mt6875_cs35l41_startup(struct snd_pcm_substream *substream)
{
	return snd_pcm_hw_constraint_mask64(substream->runtime,
					    SNDRV_PCM_HW_PARAM_FORMAT,
					    SNDRV_PCM_FMTBIT_S16_LE |
					    SNDRV_PCM_FMTBIT_S24_LE);
}

static int mt6875_cs35l41_hw_params(struct snd_pcm_substream *substream,
				    struct snd_pcm_hw_params *params)
{
	struct snd_soc_pcm_runtime *rtd = snd_soc_substream_to_rtd(substream);
	struct snd_soc_dai *cpu_dai = snd_soc_rtd_to_cpu(rtd, 0);
	struct snd_soc_dai *codec_dai = snd_soc_rtd_to_codec(rtd, 0);
	unsigned int rate = params_rate(params);
	unsigned int slot_width = params_physical_width(params) <= 16 ? 16 : 32;
	unsigned int sclk = rate * 2 * slot_width;
	unsigned int rx_slot = 0;
	int ret;

	dev_info(codec_dai->dev,
		 "speaker hw_params: rate=%u physical_width=%u slot_width=%u sclk=%u\n",
		 rate, params_physical_width(params), slot_width, sclk);

	ret = snd_soc_component_set_sysclk(codec_dai->component,
					   CS35L41_CLKID_SCLK, 0,
					   sclk, SND_SOC_CLOCK_IN);
	if (ret) {
		dev_err(codec_dai->dev, "CS35L41 set SCLK failed: %d\n", ret);
		return ret;
	}

	ret = snd_soc_dai_set_sysclk(codec_dai, CS35L41_CLKID_SCLK,
				     sclk, SND_SOC_CLOCK_IN);
	if (ret) {
		dev_err(codec_dai->dev, "CS35L41 set sysclk failed: %d\n", ret);
		return ret;
	}

	ret = snd_soc_dai_set_channel_map(codec_dai, 0, NULL, 1, &rx_slot);
	if (ret) {
		dev_err(codec_dai->dev, "CS35L41 set RX slot failed: %d\n", ret);
		return ret;
	}

	ret = snd_soc_dai_set_sysclk(cpu_dai, 0, rate * 128,
				     SND_SOC_CLOCK_OUT);
	if (ret)
		dev_err(cpu_dai->dev, "I2S3 set MCLK failed: %d\n", ret);
	return ret;
}

static const struct snd_soc_ops mt6875_cs35l41_ops = {
	.startup = mt6875_cs35l41_startup,
	.hw_params = mt6875_cs35l41_hw_params,
};

static struct snd_soc_dai_link mt6875_mt6359_dai_links[] = {
	{
		.name = "Playback_1",
		.stream_name = "Playback_1",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE, SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
		.playback_only = 1,
		SND_SOC_DAILINK_REG(playback1),
	},
	{
		.name = "Primary Codec",
		.no_pcm = 1,
		.ignore_suspend = 1,
		.init = mt6875_mt6359_init,
		SND_SOC_DAILINK_REG(primary_codec),
	},
	{
		.name = "Playback_2",
		.stream_name = "Playback_2",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE, SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
		.playback_only = 1,
		SND_SOC_DAILINK_REG(playback2),
	},
	{
		.name = "Speaker I2S3",
		.no_pcm = 1,
		.playback_only = 1,
		.ignore_suspend = 1,
		.dai_fmt = SND_SOC_DAIFMT_I2S | SND_SOC_DAIFMT_CBC_CFC |
			   SND_SOC_DAIFMT_GATED,
		.ops = &mt6875_cs35l41_ops,
		SND_SOC_DAILINK_REG(speaker_i2s3),
	},
};

static const struct snd_soc_dapm_widget mt6875_mt6359_widgets[] = {
	SND_SOC_DAPM_HP("Headphone Jack", NULL),
	SND_SOC_DAPM_SPK("Earpiece", NULL),
};

static const struct snd_soc_dapm_route mt6875_mt6359_routes[] = {
	{ "Headphone Jack", NULL, "Headphone L" },
	{ "Headphone Jack", NULL, "Headphone R" },
	{ "Earpiece", NULL, "Receiver" },
};

static const struct snd_kcontrol_new mt6875_mt6359_controls[] = {
	SOC_DAPM_PIN_SWITCH("Headphone Jack"),
	SOC_DAPM_PIN_SWITCH("Earpiece"),
};

/*
 * SX TLV mixers store a register base in min and a step count in max, so the
 * generic snd_soc_limit_volume() rejects them. Preserve max for the register
 * mask, set ASoC's platform_max limit, and clamp the live value via the
 * normal kcontrol callbacks.
 */
static int mt6875_mt6359_limit_sx_volume(struct snd_soc_card *card,
					 const char *name, int limit)
{
	struct snd_kcontrol *kctl;
	struct soc_mixer_control *mc;
	struct snd_ctl_elem_value *uctl;
	int ret;

	kctl = snd_soc_card_get_kcontrol(card, name);
	if (!kctl) {
		dev_err(card->dev, "volume control '%s' not found\n", name);
		return -ENOENT;
	}

	mc = (struct soc_mixer_control *)kctl->private_value;
	if (limit <= 0 || limit >= mc->max) {
		dev_err(card->dev, "invalid SX volume limit %d for '%s'\n",
			limit, name);
		return -EINVAL;
	}

	uctl = kzalloc(sizeof(*uctl), GFP_KERNEL);
	if (!uctl)
		return -ENOMEM;

	ret = kctl->get(kctl, uctl);
	if (ret < 0) {
		dev_err(card->dev, "failed to read '%s': %d\n", name, ret);
		goto out;
	}

	dev_info(card->dev, "%s current=%ld, limiting to %d\n", name,
		 uctl->value.integer.value[0], limit);
	mc->platform_max = limit;

	if (uctl->value.integer.value[0] > limit) {
		uctl->value.integer.value[0] = limit;
		ret = kctl->put(kctl, uctl);
		if (ret < 0) {
			dev_err(card->dev, "failed to clamp '%s': %d\n",
				name, ret);
			goto out;
		}
	}
	ret = 0;

out:
	kfree(uctl);
	return ret;
}

/*
 * The ASP path bypasses the vendor DSP protection firmware. Keep the
 * CS35L41 output gain conservatively bounded even if a userspace mixer later
 * raises its controls. Digital control value 741 is about -9.5 dB (value
 * 57 would be about -95 dB); analog raw 1 is +1.5 dB (default 0 is +0.5 dB).
 */
static int mt6875_mt6359_late_probe(struct snd_soc_card *card)
{
	int ret;

	ret = mt6875_mt6359_limit_sx_volume(card, "Digital PCM Volume", 741);
	if (ret) {
		dev_err(card->dev,
			"failed to cap Digital PCM Volume at 741 (-9.5 dB): %d\n",
			ret);
		return ret;
	}

	ret = snd_soc_limit_volume(card, "Analog PCM Volume", 1);
	if (ret) {
		dev_err(card->dev,
			"failed to cap Analog PCM Volume at +1.5 dB: %d\n",
			ret);
		return ret;
	}

	dev_info(card->dev,
		 "ASP gain caps applied: Digital PCM Volume <= 741 (-9.5 dB), Analog PCM Volume <= 1 (+1.5 dB)\n");
	return 0;
}

static struct snd_soc_card mt6875_mt6359_card = {
	.name = CARD_NAME,
	.driver_name = DRIVER_NAME,
	.owner = THIS_MODULE,
	.dai_link = mt6875_mt6359_dai_links,
	.num_links = ARRAY_SIZE(mt6875_mt6359_dai_links),
	.controls = mt6875_mt6359_controls,
	.num_controls = ARRAY_SIZE(mt6875_mt6359_controls),
	.dapm_widgets = mt6875_mt6359_widgets,
	.num_dapm_widgets = ARRAY_SIZE(mt6875_mt6359_widgets),
	.dapm_routes = mt6875_mt6359_routes,
	.num_dapm_routes = ARRAY_SIZE(mt6875_mt6359_routes),
	.late_probe = mt6875_mt6359_late_probe,
};

static int mt6875_mt6359_soc_probe(struct mtk_soc_card_data *soc_card_data, bool legacy)
{
	return 0;
}

static const struct mtk_soundcard_pdata mt6875_mt6359_pdata = {
	.card_name = CARD_NAME,
	.card_data = &(struct mtk_platform_card_data) {
		.card = &mt6875_mt6359_card,
	},
	.soc_probe = mt6875_mt6359_soc_probe,
};

static const struct of_device_id mt6875_mt6359_of_match[] = {
	{ .compatible = "mediatek,mt6875-mt6359-sound", .data = &mt6875_mt6359_pdata },
	{ }
};
MODULE_DEVICE_TABLE(of, mt6875_mt6359_of_match);

static struct platform_driver mt6875_mt6359_driver = {
	.driver = {
		.name = DRIVER_NAME,
		.of_match_table = mt6875_mt6359_of_match,
	},
	.probe = mtk_soundcard_common_probe,
};
module_platform_driver(mt6875_mt6359_driver);

MODULE_DESCRIPTION("MT6875-MT6359 minimal ALSA SoC machine driver");
MODULE_LICENSE("GPL");
