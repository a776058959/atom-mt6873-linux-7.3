// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2021 MediaTek Inc.
 */

#include <linux/devm-helpers.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/kernel.h>
#include <linux/linear_range.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/property.h>
#include <linux/regmap.h>
#include <linux/regulator/driver.h>

#if IS_ENABLED(CONFIG_MTK_CHARGER_BOMB)
#include <mt-plat/charger_class.h>
#include "mediatek/charger_bomb/mtk_charger_intf.h"
#if IS_REACHABLE(CONFIG_BQ2597X_CHARGE_PUMP)
extern bool bq2597x_pump_active(void);
#endif
#endif

#define MT6360_PMU_CHG_CTRL1	0x311
#define MT6360_PMU_CHG_CTRL2	0x312
#define MT6360_PMU_CHG_CTRL3	0x313
#define MT6360_PMU_CHG_CTRL4	0x314
#define MT6360_PMU_CHG_CTRL5	0x315
#define MT6360_PMU_CHG_CTRL6	0x316
#define MT6360_PMU_CHG_CTRL7	0x317
#define MT6360_PMU_CHG_CTRL8	0x318
#define MT6360_PMU_CHG_CTRL9	0x319
#define MT6360_PMU_CHG_CTRL10	0x31A
#define MT6360_PMU_DEVICE_TYPE	0x322
#define MT6360_PMU_USB_STATUS1	0x327
#define MT6360_PMU_CHG_STAT	0x34A
#define MT6360_PMU_CHG_CTRL19	0x361
#define MT6360_PMU_FOD_STAT	0x3E7

/* MT6360_PMU_CHG_CTRL1 */
#define MT6360_FSLP_SHFT	(3)
#define MT6360_FSLP_MASK	BIT(MT6360_FSLP_SHFT)
#define MT6360_OPA_MODE_SHFT	(0)
#define MT6360_OPA_MODE_MASK	BIT(MT6360_OPA_MODE_SHFT)
/* MT6360_PMU_CHG_CTRL2 */
#define MT6360_IINLMTSEL_SHFT	(2)
#define MT6360_IINLMTSEL_MASK	GENMASK(3, 2)
/* MT6360_PMU_CHG_CTRL3 */
#define MT6360_IAICR_SHFT	(2)
#define MT6360_IAICR_MASK	GENMASK(7, 2)
#define MT6360_ILIM_EN_MASK	BIT(0)
/* MT6360_PMU_CHG_CTRL4 */
#define MT6360_VOREG_SHFT	(1)
#define MT6360_VOREG_MASK	GENMASK(7, 1)
/* MT6360_PMU_CHG_CTRL5 */
#define MT6360_VOBST_MASK	GENMASK(7, 2)
/* MT6360_PMU_CHG_CTRL6 */
#define MT6360_VMIVR_SHFT      (1)
#define MT6360_VMIVR_MASK      GENMASK(7, 1)
/* MT6360_PMU_CHG_CTRL7 */
#define MT6360_ICHG_SHFT	(2)
#define MT6360_ICHG_MASK	GENMASK(7, 2)
/* MT6360_PMU_CHG_CTRL8 */
#define MT6360_IPREC_SHFT	(0)
#define MT6360_IPREC_MASK	GENMASK(3, 0)
/* MT6360_PMU_CHG_CTRL9 */
#define MT6360_IEOC_SHFT	(4)
#define MT6360_IEOC_MASK	GENMASK(7, 4)
/* MT6360_PMU_CHG_CTRL10 */
#define MT6360_OTG_OC_MASK	GENMASK(3, 0)
/* MT6360_PMU_DEVICE_TYPE */
#define MT6360_USBCHGEN_MASK	BIT(7)
/* MT6360_PMU_USB_STATUS1 */
#define MT6360_USB_STATUS_SHFT	(4)
#define MT6360_USB_STATUS_MASK	GENMASK(6, 4)
/* MT6360_PMU_CHG_STAT */
#define MT6360_CHG_STAT_SHFT	(6)
#define MT6360_CHG_STAT_MASK	GENMASK(7, 6)
#define MT6360_VBAT_LVL_MASK	BIT(5)
/* MT6360_PMU_CHG_CTRL19 */
#define MT6360_VINOVP_SHFT	(5)
#define MT6360_VINOVP_MASK	GENMASK(6, 5)
/* MT6360_PMU_FOD_STAT */
#define MT6360_CHRDET_EXT_MASK	BIT(4)

/* uV */
#define MT6360_VMIVR_MIN	3900000
#define MT6360_VMIVR_MAX	13400000
#define MT6360_VMIVR_STEP	100000
/* uA */
#define MT6360_ICHG_MIN		100000
#define MT6360_ICHG_MAX		5000000
#define MT6360_ICHG_STEP	100000
/* uV */
#define MT6360_VOREG_MIN	3900000
#define MT6360_VOREG_MAX	4710000
#define MT6360_VOREG_STEP	10000
/* uA */
#define MT6360_AICR_MIN		100000
#define MT6360_AICR_MAX		3250000
#define MT6360_AICR_STEP	50000
#define MT6360_AICR_SDP_UA	500000
/* uA */
#define MT6360_IPREC_MIN	100000
#define MT6360_IPREC_MAX	850000
#define MT6360_IPREC_STEP	50000
/* uA */
#define MT6360_IEOC_MIN		100000
#define MT6360_IEOC_MAX		850000
#define MT6360_IEOC_STEP	50000
/* uA, vendor MT6360 OTG OC threshold steps (CHG_CTRL10 OTG_OC field) */
static const int mt6360_otg_oc_limits[] = {
	500000, 700000, 1100000, 1300000, 1800000, 2100000, 2400000, 3000000,
};

enum {
	MT6360_RANGE_VMIVR,
	MT6360_RANGE_ICHG,
	MT6360_RANGE_VOREG,
	MT6360_RANGE_AICR,
	MT6360_RANGE_IPREC,
	MT6360_RANGE_IEOC,
	MT6360_RANGE_MAX,
};

static const struct linear_range mt6360_chg_range[MT6360_RANGE_MAX] = {
	LINEAR_RANGE_IDX(MT6360_RANGE_VMIVR, 3900000, 0, 0x5F, 100000),
	LINEAR_RANGE_IDX(MT6360_RANGE_ICHG, 100000, 0, 0x31, 100000),
	LINEAR_RANGE_IDX(MT6360_RANGE_VOREG, 3900000, 0, 0x51, 10000),
	LINEAR_RANGE_IDX(MT6360_RANGE_AICR, 100000, 0, 0x3F, 50000),
	LINEAR_RANGE_IDX(MT6360_RANGE_IPREC, 100000, 0, 0x0F, 50000),
	LINEAR_RANGE_IDX(MT6360_RANGE_IEOC, 100000, 0, 0x0F, 50000),
};

struct mt6360_chg_info {
	struct device *dev;
	struct regmap *regmap;
	struct power_supply_desc psy_desc;
	struct power_supply *psy;
	struct regulator_dev *otg_rdev;
	struct mutex chgdet_lock;
	u32 vinovp;
	bool pwr_rdy;
	bool bc12_en;
	int psy_usb_type;
	struct work_struct chrdet_work;
	struct notifier_block psy_nb;
	bool charger_class_backend;
#if IS_ENABLED(CONFIG_MTK_CHARGER_BOMB)
	struct charger_device *chg_dev;
#endif
};

enum mt6360_iinlmtsel {
	MT6360_IINLMTSEL_AICR_3250 = 0,
	MT6360_IINLMTSEL_CHG_TYPE,
	MT6360_IINLMTSEL_AICR,
	MT6360_IINLMTSEL_LOWER_LEVEL,
};

enum mt6360_pmu_chg_type {
	MT6360_CHG_TYPE_NOVBUS = 0,
	MT6360_CHG_TYPE_UNDER_GOING,
	MT6360_CHG_TYPE_SDP,
	MT6360_CHG_TYPE_SDPNSTD,
	MT6360_CHG_TYPE_DCP,
	MT6360_CHG_TYPE_CDP,
	MT6360_CHG_TYPE_DISABLE_BC12,
	MT6360_CHG_TYPE_MAX,
};

static int mt6360_get_chrdet_ext_stat(struct mt6360_chg_info *mci,
					     bool *pwr_rdy)
{
	int ret;
	unsigned int regval;

	ret = regmap_read(mci->regmap, MT6360_PMU_FOD_STAT, &regval);
	if (ret < 0)
		return ret;
	*pwr_rdy = (regval & MT6360_CHRDET_EXT_MASK) ? true : false;
	return 0;
}

static int mt6360_charger_get_online(struct mt6360_chg_info *mci,
				     union power_supply_propval *val)
{
	int ret;
	bool pwr_rdy;

	ret = mt6360_get_chrdet_ext_stat(mci, &pwr_rdy);
	if (ret < 0)
		return ret;
	val->intval = pwr_rdy ? true : false;
	return 0;
}

static int mt6360_charger_get_status(struct mt6360_chg_info *mci,
				     union power_supply_propval *val)
{
	int status, ret;
	unsigned int regval;
	bool pwr_rdy;

	ret = mt6360_get_chrdet_ext_stat(mci, &pwr_rdy);
	if (ret < 0)
		return ret;
	if (!pwr_rdy) {
		status = POWER_SUPPLY_STATUS_DISCHARGING;
		goto out;
	}

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_STAT, &regval);
	if (ret < 0)
		return ret;
	regval &= MT6360_CHG_STAT_MASK;
	regval >>= MT6360_CHG_STAT_SHFT;
	switch (regval) {
	case 0x0:
		status = POWER_SUPPLY_STATUS_NOT_CHARGING;
		break;
	case 0x1:
		status = POWER_SUPPLY_STATUS_CHARGING;
		break;
	case 0x2:
		status = POWER_SUPPLY_STATUS_FULL;
		break;
	default:
		ret = -EIO;
	}
out:
	if (!ret)
		val->intval = status;
	return ret;
}

static int mt6360_charger_get_charge_type(struct mt6360_chg_info *mci,
					  union power_supply_propval *val)
{
	int type, ret;
	unsigned int regval;
	u8 chg_stat;

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_STAT, &regval);
	if (ret < 0)
		return ret;

	chg_stat = (regval & MT6360_CHG_STAT_MASK) >> MT6360_CHG_STAT_SHFT;
	switch (chg_stat) {
	case 0x01: /* Charge in Progress */
		if (regval & MT6360_VBAT_LVL_MASK)
			type = POWER_SUPPLY_CHARGE_TYPE_FAST;
		else
			type = POWER_SUPPLY_CHARGE_TYPE_TRICKLE;
		break;
	case 0x00: /* Not Charging */
	case 0x02: /* Charge Done */
	case 0x03: /* Charge Fault */
	default:
		type = POWER_SUPPLY_CHARGE_TYPE_NONE;
		break;
	}

	val->intval = type;
	return 0;
}

static int mt6360_charger_get_ichg(struct mt6360_chg_info *mci,
				   union power_supply_propval *val)
{
	int ret;
	u32 sel, value;

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL7, &sel);
	if (ret < 0)
		return ret;
	sel = (sel & MT6360_ICHG_MASK) >> MT6360_ICHG_SHFT;
	ret = linear_range_get_value(&mt6360_chg_range[MT6360_RANGE_ICHG], sel, &value);
	if (!ret)
		val->intval = value;
	return ret;
}

static int mt6360_charger_get_max_ichg(struct mt6360_chg_info *mci,
				       union power_supply_propval *val)
{
	val->intval = MT6360_ICHG_MAX;
	return 0;
}

static int mt6360_charger_get_cv(struct mt6360_chg_info *mci,
				 union power_supply_propval *val)
{
	int ret;
	u32 sel, value;

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL4, &sel);
	if (ret < 0)
		return ret;
	sel = (sel & MT6360_VOREG_MASK) >> MT6360_VOREG_SHFT;
	ret = linear_range_get_value(&mt6360_chg_range[MT6360_RANGE_VOREG], sel, &value);
	if (!ret)
		val->intval = value;
	return ret;
}

static int mt6360_charger_get_max_cv(struct mt6360_chg_info *mci,
				     union power_supply_propval *val)
{
	val->intval = MT6360_VOREG_MAX;
	return 0;
}

static int mt6360_charger_get_aicr(struct mt6360_chg_info *mci,
				   union power_supply_propval *val)
{
	int ret;
	u32 sel, value;

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL3, &sel);
	if (ret < 0)
		return ret;
	sel = (sel & MT6360_IAICR_MASK) >> MT6360_IAICR_SHFT;
	ret = linear_range_get_value(&mt6360_chg_range[MT6360_RANGE_AICR], sel, &value);
	if (!ret)
		val->intval = value;
	return ret;
}

static int mt6360_charger_get_mivr(struct mt6360_chg_info *mci,
				   union power_supply_propval *val)
{
	int ret;
	u32 sel, value;

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL6, &sel);
	if (ret < 0)
		return ret;
	sel = (sel & MT6360_VMIVR_MASK) >> MT6360_VMIVR_SHFT;
	ret = linear_range_get_value(&mt6360_chg_range[MT6360_RANGE_VMIVR], sel, &value);
	if (!ret)
		val->intval = value;
	return ret;
}

static int mt6360_charger_get_iprechg(struct mt6360_chg_info *mci,
				      union power_supply_propval *val)
{
	int ret;
	u32 sel, value;

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL8, &sel);
	if (ret < 0)
		return ret;
	sel = (sel & MT6360_IPREC_MASK) >> MT6360_IPREC_SHFT;
	ret = linear_range_get_value(&mt6360_chg_range[MT6360_RANGE_IPREC], sel, &value);
	if (!ret)
		val->intval = value;
	return ret;
}

static int mt6360_charger_get_ieoc(struct mt6360_chg_info *mci,
				   union power_supply_propval *val)
{
	int ret;
	u32 sel, value;

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL9, &sel);
	if (ret < 0)
		return ret;
	sel = (sel & MT6360_IEOC_MASK) >> MT6360_IEOC_SHFT;
	ret = linear_range_get_value(&mt6360_chg_range[MT6360_RANGE_IEOC], sel, &value);
	if (!ret)
		val->intval = value;
	return ret;
}

static int mt6360_charger_set_online(struct mt6360_chg_info *mci,
				     const union power_supply_propval *val)
{
	u8 force_sleep = val->intval ? 0 : 1;

	return regmap_update_bits(mci->regmap,
				  MT6360_PMU_CHG_CTRL1,
				  MT6360_FSLP_MASK,
				  force_sleep << MT6360_FSLP_SHFT);
}

#if IS_ENABLED(CONFIG_MTK_CHARGER_BOMB) && IS_REACHABLE(CONFIG_BQ2597X_CHARGE_PUMP)
static bool mt6360_pump_blocks_current(void)
{
	return bq2597x_pump_active();
}
#else
static bool mt6360_pump_blocks_current(void)
{
	return false;
}
#endif

static int mt6360_charger_set_ichg(struct mt6360_chg_info *mci,
				   const union power_supply_propval *val)
{
	u32 sel;

	/* B2: keep the current setting unchanged while the BQ pump is active. */
	if (mt6360_pump_blocks_current())
		return -EBUSY;

	linear_range_get_selector_within(&mt6360_chg_range[MT6360_RANGE_ICHG], val->intval, &sel);
	return regmap_update_bits(mci->regmap,
				  MT6360_PMU_CHG_CTRL7,
				  MT6360_ICHG_MASK,
				  sel << MT6360_ICHG_SHFT);
}

static int mt6360_charger_set_cv(struct mt6360_chg_info *mci,
				 const union power_supply_propval *val)
{
	u32 sel;

	linear_range_get_selector_within(&mt6360_chg_range[MT6360_RANGE_VOREG], val->intval, &sel);
	return regmap_update_bits(mci->regmap,
				  MT6360_PMU_CHG_CTRL4,
				  MT6360_VOREG_MASK,
				  sel << MT6360_VOREG_SHFT);
}

static int mt6360_charger_set_aicr(struct mt6360_chg_info *mci,
				   const union power_supply_propval *val)
{
	u32 sel;

	/* B2: keep the current setting unchanged while the BQ pump is active. */
	if (mt6360_pump_blocks_current())
		return -EBUSY;

	linear_range_get_selector_within(&mt6360_chg_range[MT6360_RANGE_AICR], val->intval, &sel);
	return regmap_update_bits(mci->regmap,
				  MT6360_PMU_CHG_CTRL3,
				  MT6360_IAICR_MASK,
				  sel << MT6360_IAICR_SHFT);
}

#if IS_ENABLED(CONFIG_MTK_CHARGER_BOMB)
static int mt6360_charger_set_mivr(struct mt6360_chg_info *mci,
				   const union power_supply_propval *val);
static int mt6360_charger_set_ieoc(struct mt6360_chg_info *mci,
				   const union power_supply_propval *val);

#define MT6360_PMU_CHG_CTRL12	0x31C
#define MT6360_PMU_CHG_STAT1	0x3E0
#define MT6360_CHG_EN_MASK	BIT(0)
#define MT6360_BYPASS_MODE_MASK	BIT(5)
#define MT6360_TE_EN_MASK	BIT(4)
#define MT6360_TMR_EN_MASK	BIT(1)
#define MT6360_MIVR_EVT_MASK	BIT(6)

static int mt6360_cc_enable(struct charger_device *chg_dev, bool en)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	u32 val = en ? MT6360_CHG_EN_MASK : 0;

	dev_info(mci->dev, "%s: en=%d\n", __func__, en);
#if IS_REACHABLE(CONFIG_BQ2597X_CHARGE_PUMP)
	/* Pump interlock: never re-enable the switcher while the BQ pump is active. */
	if (en && bq2597x_pump_active()) {
		dev_info(mci->dev, "%s: blocked by bq pump\n", __func__);
		return -EBUSY;
	}
#endif
	return regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL2,
				  MT6360_CHG_EN_MASK | MT6360_BYPASS_MODE_MASK,
				  val);
}

static int mt6360_cc_set_ichg(struct charger_device *chg_dev, u32 uA)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = { .intval = clamp_t(u32, uA, MT6360_ICHG_MIN, MT6360_ICHG_MAX) };

	return mt6360_charger_set_ichg(mci, &val);
}

static int mt6360_cc_get_ichg(struct charger_device *chg_dev, u32 *uA)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = {0};
	int ret = mt6360_charger_get_ichg(mci, &val);

	if (!ret)
		*uA = val.intval;
	return ret;
}

static int mt6360_cc_get_min_ichg(struct charger_device *chg_dev, u32 *uA)
{
	*uA = 300000;
	return 0;
}

static int mt6360_cc_set_cv(struct charger_device *chg_dev, u32 uV)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = { .intval = clamp_t(u32, uV, MT6360_VOREG_MIN, MT6360_VOREG_MAX) };

	dev_info(mci->dev, "%s: cv=%u\n", __func__, uV);
	return mt6360_charger_set_cv(mci, &val);
}

static int mt6360_cc_get_cv(struct charger_device *chg_dev, u32 *uV)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = {0};
	int ret = mt6360_charger_get_cv(mci, &val);

	if (!ret)
		*uV = val.intval;
	return ret;
}

static int mt6360_cc_set_aicr(struct charger_device *chg_dev, u32 uA)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = { .intval = clamp_t(u32, uA, MT6360_AICR_MIN, MT6360_AICR_MAX) };

	return mt6360_charger_set_aicr(mci, &val);
}

static int mt6360_cc_get_aicr(struct charger_device *chg_dev, u32 *uA)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = {0};
	int ret = mt6360_charger_get_aicr(mci, &val);

	if (!ret)
		*uA = val.intval;
	return ret;
}

static int mt6360_cc_get_min_aicr(struct charger_device *chg_dev, u32 *uA)
{
	*uA = MT6360_AICR_MIN;
	return 0;
}

static int mt6360_cc_set_ieoc(struct charger_device *chg_dev, u32 uA)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = { .intval = clamp_t(u32, uA, MT6360_IEOC_MIN, MT6360_IEOC_MAX) };

	return mt6360_charger_set_ieoc(mci, &val);
}

static int mt6360_cc_get_ieoc(struct charger_device *chg_dev, u32 *uA)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = {0};
	int ret = mt6360_charger_get_ieoc(mci, &val);

	if (!ret)
		*uA = val.intval;
	return ret;
}

static int mt6360_cc_set_mivr(struct charger_device *chg_dev, u32 uV)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = { .intval = clamp_t(u32, uV, MT6360_VMIVR_MIN, MT6360_VMIVR_MAX) };

	return mt6360_charger_set_mivr(mci, &val);
}

static int mt6360_cc_get_mivr(struct charger_device *chg_dev, u32 *uV)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = {0};
	int ret = mt6360_charger_get_mivr(mci, &val);

	if (!ret)
		*uV = val.intval;
	return ret;
}

static int mt6360_cc_get_mivr_state(struct charger_device *chg_dev, bool *in_loop)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	unsigned int reg;
	int ret = regmap_read(mci->regmap, MT6360_PMU_CHG_STAT1, &reg);

	if (!ret)
		*in_loop = !!(reg & MT6360_MIVR_EVT_MASK);
	return ret;
}

static int mt6360_cc_enable_te(struct charger_device *chg_dev, bool en)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);

	dev_info(mci->dev, "%s: en=%d\n", __func__, en);
	return regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL2,
				  MT6360_TE_EN_MASK, en ? MT6360_TE_EN_MASK : 0);
}

static int mt6360_cc_enable_powerpath(struct charger_device *chg_dev, bool en)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);

	return regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL1,
				  MT6360_FSLP_MASK, en ? 0 : MT6360_FSLP_MASK);
}

static int mt6360_cc_is_powerpath_enabled(struct charger_device *chg_dev, bool *en)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	unsigned int reg;
	int ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL1, &reg);

	if (!ret)
		*en = !(reg & MT6360_FSLP_MASK);
	return ret;
}

static int mt6360_cc_enable_safety_timer(struct charger_device *chg_dev, bool en)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);

	return regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL12,
				  MT6360_TMR_EN_MASK, en ? MT6360_TMR_EN_MASK : 0);
}

static int mt6360_cc_is_safety_timer_enabled(struct charger_device *chg_dev, bool *en)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	unsigned int reg;
	int ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL12, &reg);

	if (!ret)
		*en = !!(reg & MT6360_TMR_EN_MASK);
	return ret;
}

static int mt6360_cc_kick_wdt(struct charger_device *chg_dev)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	unsigned int reg;

	return regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL1, &reg);
}

static int mt6360_cc_is_charging_done(struct charger_device *chg_dev, bool *done)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	union power_supply_propval val = {0};
	int ret = mt6360_charger_get_status(mci, &val);

	if (!ret)
		*done = (val.intval == POWER_SUPPLY_STATUS_FULL);
	return ret;
}

static int mt6360_cc_dump_registers(struct charger_device *chg_dev)
{
	struct mt6360_chg_info *mci = charger_get_data(chg_dev);
	unsigned int ctrl2, ctrl3, ctrl4, ctrl7, ctrl9, stat;
	int ret;

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL2, &ctrl2);
	if (ret)
		return ret;
	regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL3, &ctrl3);
	regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL4, &ctrl4);
	regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL7, &ctrl7);
	regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL9, &ctrl9);
	regmap_read(mci->regmap, MT6360_PMU_CHG_STAT, &stat);
	dev_info(mci->dev, "mt6360-chg ctrl2=%#x ctrl3=%#x ctrl4=%#x ctrl7=%#x ctrl9=%#x stat=%#x\n",
		 ctrl2, ctrl3, ctrl4, ctrl7, ctrl9, stat);
	return 0;
}

static int mt6360_cc_event(struct charger_device *chg_dev, u32 event, u32 args)
{
	switch (event) {
	case EVENT_EOC:
		charger_dev_notify(chg_dev, CHARGER_DEV_NOTIFY_EOC);
		break;
	case EVENT_RECHARGE:
		charger_dev_notify(chg_dev, CHARGER_DEV_NOTIFY_RECHG);
		break;
	default:
		break;
	}
	return 0;
}

static int mt6360_cc_plug_in(struct charger_device *chg_dev)
{
	return mt6360_cc_enable_te(chg_dev, true);
}

static int mt6360_cc_plug_out(struct charger_device *chg_dev)
{
	return mt6360_cc_enable_te(chg_dev, false);
}

static const struct charger_ops mt6360_chg_class_ops = {
	.plug_in = mt6360_cc_plug_in,
	.plug_out = mt6360_cc_plug_out,
	.enable = mt6360_cc_enable,
	.set_charging_current = mt6360_cc_set_ichg,
	.get_charging_current = mt6360_cc_get_ichg,
	.get_min_charging_current = mt6360_cc_get_min_ichg,
	.set_constant_voltage = mt6360_cc_set_cv,
	.get_constant_voltage = mt6360_cc_get_cv,
	.set_input_current = mt6360_cc_set_aicr,
	.get_input_current = mt6360_cc_get_aicr,
	.get_min_input_current = mt6360_cc_get_min_aicr,
	.set_eoc_current = mt6360_cc_set_ieoc,
	.get_eoc_current = mt6360_cc_get_ieoc,
	.set_mivr = mt6360_cc_set_mivr,
	.get_mivr = mt6360_cc_get_mivr,
	.get_mivr_state = mt6360_cc_get_mivr_state,
	.enable_termination = mt6360_cc_enable_te,
	.enable_powerpath = mt6360_cc_enable_powerpath,
	.is_powerpath_enabled = mt6360_cc_is_powerpath_enabled,
	.enable_safety_timer = mt6360_cc_enable_safety_timer,
	.is_safety_timer_enabled = mt6360_cc_is_safety_timer_enabled,
	.kick_wdt = mt6360_cc_kick_wdt,
	.is_charging_done = mt6360_cc_is_charging_done,
	.dump_registers = mt6360_cc_dump_registers,
	.event = mt6360_cc_event,
};

static const struct charger_properties mt6360_chg_class_props = {
	.alias_name = "mt6360_chg",
};

static void mt6360_chg_class_unregister(void *data)
{
	charger_device_unregister(data);
}
#endif

static bool mt6360_is_pd_psy(struct power_supply *psy)
{
	return psy->desc->type == POWER_SUPPLY_TYPE_USB &&
	       (psy->desc->usb_types & BIT(POWER_SUPPLY_USB_TYPE_PD));
}

/*
 * Follow the Type-C/PD source limit reported by TCPM. A fixed 5V/2A contract
 * must reach the charger's input current limit register; otherwise the chip
 * stays at the 500 mA SDP default even though PD has negotiated more.
 */
static int mt6360_sync_input_limit(struct mt6360_chg_info *mci,
				   struct power_supply *pd_psy)
{
	union power_supply_propval online = { .intval = 0 };
	union power_supply_propval curmax = { .intval = 0 };
	const struct linear_range *r = &mt6360_chg_range[MT6360_RANGE_AICR];
	u32 target_ua = MT6360_AICR_SDP_UA;
	unsigned int reg, old_sel, sel, old_ua, sel_ua;
	bool found;
	int ret;

	if (mci->charger_class_backend)
		return 0;

	if (pd_psy) {
		ret = power_supply_get_property(pd_psy,
						POWER_SUPPLY_PROP_ONLINE, &online);
		if (ret) {
			dev_warn_once(mci->dev, "failed to read PD online: %d\n", ret);
			online.intval = 0;
		}
		if (online.intval) {
			ret = power_supply_get_property(pd_psy,
							POWER_SUPPLY_PROP_CURRENT_MAX,
							&curmax);
			if (!ret && curmax.intval > 0)
				target_ua = clamp_t(u32, (u32)curmax.intval,
						    MT6360_AICR_MIN, MT6360_AICR_MAX);
		}
	}

	/* Round down: the input limit must never exceed the negotiated value. */
	ret = linear_range_get_selector_low(r, target_ua, &sel, &found);
	if (ret) {
		dev_err(mci->dev, "invalid input current limit %u uA\n", target_ua);
		return ret;
	}

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL3, &reg);
	if (ret)
		return ret;
	old_sel = (reg & MT6360_IAICR_MASK) >> MT6360_IAICR_SHFT;
	if (old_sel == sel)
		return 0;

	ret = regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL3,
				 MT6360_IAICR_MASK, sel << MT6360_IAICR_SHFT);
	if (ret) {
		dev_err(mci->dev, "failed to set input current limit: %d\n", ret);
		return ret;
	}

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL3, &reg);
	if (ret)
		return ret;
	if (((reg & MT6360_IAICR_MASK) >> MT6360_IAICR_SHFT) != sel) {
		dev_err(mci->dev, "input current limit readback mismatch (wrote sel %u)\n",
			sel);
		return -EIO;
	}

	linear_range_get_value(r, old_sel, &old_ua);
	linear_range_get_value(r, sel, &sel_ua);
	dev_info(mci->dev, "input current limit %u mA -> %u mA (PD online=%d current_max=%d uA)\n",
		 old_ua / 1000, sel_ua / 1000, online.intval, curmax.intval);
	return 0;
}

struct mt6360_pd_lookup {
	struct mt6360_chg_info *mci;
	bool found;
};

static int mt6360_sync_pd_lookup(struct power_supply *psy, void *data)
{
	struct mt6360_pd_lookup *lookup = data;

	if (lookup->found || !mt6360_is_pd_psy(psy))
		return 0;
	lookup->found = true;
	mt6360_sync_input_limit(lookup->mci, psy);
	return 0;
}

static void mt6360_sync_input_limit_from_psys(struct mt6360_chg_info *mci)
{
	struct mt6360_pd_lookup lookup = { .mci = mci };

	power_supply_for_each_psy(&lookup, mt6360_sync_pd_lookup);
	if (!lookup.found)
		mt6360_sync_input_limit(mci, NULL);
}

static int mt6360_psy_notify(struct notifier_block *nb, unsigned long event,
			     void *data)
{
	struct mt6360_chg_info *mci = container_of(nb, struct mt6360_chg_info,
						   psy_nb);
	struct power_supply *psy = data;

	if (event != PSY_EVENT_PROP_CHANGED || !psy || !mt6360_is_pd_psy(psy))
		return NOTIFY_DONE;

	mutex_lock(&mci->chgdet_lock);
	mt6360_sync_input_limit(mci, psy);
	mutex_unlock(&mci->chgdet_lock);
	return NOTIFY_OK;
}

static void mt6360_unreg_psy_notifier(void *data)
{
	struct mt6360_chg_info *mci = data;

	power_supply_unreg_notifier(&mci->psy_nb);
}

static int mt6360_charger_set_mivr(struct mt6360_chg_info *mci,
				   const union power_supply_propval *val)
{
	u32 sel;

	linear_range_get_selector_within(&mt6360_chg_range[MT6360_RANGE_VMIVR], val->intval, &sel);
	return regmap_update_bits(mci->regmap,
				  MT6360_PMU_CHG_CTRL3,
				  MT6360_VMIVR_MASK,
				  sel << MT6360_VMIVR_SHFT);
}

static int mt6360_charger_set_iprechg(struct mt6360_chg_info *mci,
				      const union power_supply_propval *val)
{
	u32 sel;

	linear_range_get_selector_within(&mt6360_chg_range[MT6360_RANGE_IPREC], val->intval, &sel);
	return regmap_update_bits(mci->regmap,
				  MT6360_PMU_CHG_CTRL8,
				  MT6360_IPREC_MASK,
				  sel << MT6360_IPREC_SHFT);
}

static int mt6360_charger_set_ieoc(struct mt6360_chg_info *mci,
				   const union power_supply_propval *val)
{
	u32 sel;

	linear_range_get_selector_within(&mt6360_chg_range[MT6360_RANGE_IEOC], val->intval, &sel);
	return regmap_update_bits(mci->regmap,
				  MT6360_PMU_CHG_CTRL9,
				  MT6360_IEOC_MASK,
				  sel << MT6360_IEOC_SHFT);
}

static int mt6360_charger_get_property(struct power_supply *psy,
				       enum power_supply_property psp,
				       union power_supply_propval *val)
{
	struct mt6360_chg_info *mci = power_supply_get_drvdata(psy);
	int ret = 0;

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		ret = mt6360_charger_get_online(mci, val);
		break;
	case POWER_SUPPLY_PROP_STATUS:
		ret = mt6360_charger_get_status(mci, val);
		break;
	case POWER_SUPPLY_PROP_CHARGE_TYPE:
		ret = mt6360_charger_get_charge_type(mci, val);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		ret = mt6360_charger_get_ichg(mci, val);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX:
		ret = mt6360_charger_get_max_ichg(mci, val);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		ret = mt6360_charger_get_cv(mci, val);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX:
		ret = mt6360_charger_get_max_cv(mci, val);
		break;
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		ret = mt6360_charger_get_aicr(mci, val);
		break;
	case POWER_SUPPLY_PROP_INPUT_VOLTAGE_LIMIT:
		ret = mt6360_charger_get_mivr(mci, val);
		break;
	case POWER_SUPPLY_PROP_PRECHARGE_CURRENT:
		ret = mt6360_charger_get_iprechg(mci, val);
		break;
	case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
		ret = mt6360_charger_get_ieoc(mci, val);
		break;
	case POWER_SUPPLY_PROP_USB_TYPE:
		val->intval = mci->psy_usb_type;
		break;
	default:
		ret = -ENODATA;
	}
	return ret;
}

static int mt6360_charger_set_property(struct power_supply *psy,
				       enum power_supply_property psp,
				       const union power_supply_propval *val)
{
	struct mt6360_chg_info *mci = power_supply_get_drvdata(psy);
	int ret;

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		ret = mt6360_charger_set_online(mci, val);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		ret = mt6360_charger_set_ichg(mci, val);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		ret = mt6360_charger_set_cv(mci, val);
		break;
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		ret = mt6360_charger_set_aicr(mci, val);
		break;
	case POWER_SUPPLY_PROP_INPUT_VOLTAGE_LIMIT:
		ret = mt6360_charger_set_mivr(mci, val);
		break;
	case POWER_SUPPLY_PROP_PRECHARGE_CURRENT:
		ret = mt6360_charger_set_iprechg(mci, val);
		break;
	case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
		ret = mt6360_charger_set_ieoc(mci, val);
		break;
	default:
		ret = -EINVAL;
	}
	return ret;
}

static int mt6360_charger_property_is_writeable(struct power_supply *psy,
					       enum power_supply_property psp)
{
	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
	case POWER_SUPPLY_PROP_INPUT_VOLTAGE_LIMIT:
	case POWER_SUPPLY_PROP_PRECHARGE_CURRENT:
	case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
		return 1;
	default:
		return 0;
	}
}

static enum power_supply_property mt6360_charger_properties[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_CHARGE_TYPE,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX,
	POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT,
	POWER_SUPPLY_PROP_INPUT_VOLTAGE_LIMIT,
	POWER_SUPPLY_PROP_PRECHARGE_CURRENT,
	POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT,
	POWER_SUPPLY_PROP_USB_TYPE,
};

static const struct power_supply_desc mt6360_charger_desc = {
	.type			= POWER_SUPPLY_TYPE_USB,
	.properties		= mt6360_charger_properties,
	.num_properties		= ARRAY_SIZE(mt6360_charger_properties),
	.get_property		= mt6360_charger_get_property,
	.set_property		= mt6360_charger_set_property,
	.property_is_writeable	= mt6360_charger_property_is_writeable,
	.usb_types		= BIT(POWER_SUPPLY_USB_TYPE_SDP) |
				  BIT(POWER_SUPPLY_USB_TYPE_CDP) |
				  BIT(POWER_SUPPLY_USB_TYPE_DCP) |
				  BIT(POWER_SUPPLY_USB_TYPE_UNKNOWN),
};

static int mt6360_otg_set_current_limit(struct regulator_dev *rdev,
					int min_uA, int max_uA)
{
	struct mt6360_chg_info *mci = rdev_get_drvdata(rdev);
	int sel;

	if (min_uA < 0 || max_uA < min_uA)
		return -EINVAL;

	for (sel = 0; sel < ARRAY_SIZE(mt6360_otg_oc_limits); sel++) {
		if (mt6360_otg_oc_limits[sel] >= max_uA)
			break;
	}
	if (sel == ARRAY_SIZE(mt6360_otg_oc_limits))
		return -EINVAL;

	return regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL10,
				  MT6360_OTG_OC_MASK, sel);
}

static int mt6360_otg_get_current_limit(struct regulator_dev *rdev)
{
	struct mt6360_chg_info *mci = rdev_get_drvdata(rdev);
	unsigned int sel;
	int ret;

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL10, &sel);
	if (ret)
		return ret;
	sel &= MT6360_OTG_OC_MASK;
	if (sel >= ARRAY_SIZE(mt6360_otg_oc_limits))
		return -EINVAL;

	return mt6360_otg_oc_limits[sel];
}

static const struct regulator_ops mt6360_chg_otg_ops = {
	.list_voltage = regulator_list_voltage_linear,
	.enable = regulator_enable_regmap,
	.disable = regulator_disable_regmap,
	.is_enabled = regulator_is_enabled_regmap,
	.set_voltage_sel = regulator_set_voltage_sel_regmap,
	.get_voltage_sel = regulator_get_voltage_sel_regmap,
	.set_current_limit = mt6360_otg_set_current_limit,
	.get_current_limit = mt6360_otg_get_current_limit,
};

static const struct regulator_desc mt6360_otg_rdesc = {
	.of_match = "usb-otg-vbus-regulator",
	.name = "usb-otg-vbus",
	.ops = &mt6360_chg_otg_ops,
	.owner = THIS_MODULE,
	.type = REGULATOR_VOLTAGE,
	.min_uV = 4425000,
	.uV_step = 25000,
	.n_voltages = 57,
	.vsel_reg = MT6360_PMU_CHG_CTRL5,
	.vsel_mask = MT6360_VOBST_MASK,
	.enable_reg = MT6360_PMU_CHG_CTRL1,
	.enable_mask = MT6360_OPA_MODE_MASK,
};

static irqreturn_t mt6360_pmu_attach_i_handler(int irq, void *data)
{
	struct mt6360_chg_info *mci = data;
	int ret;
	unsigned int usb_status;
	int last_usb_type;

	mutex_lock(&mci->chgdet_lock);
	if (!mci->bc12_en) {
		dev_warn(mci->dev, "Received attach interrupt, bc12 disabled, ignore irq\n");
		goto out;
	}
	last_usb_type = mci->psy_usb_type;
	/* Plug in */
	ret = regmap_read(mci->regmap, MT6360_PMU_USB_STATUS1, &usb_status);
	if (ret < 0)
		goto out;
	usb_status &= MT6360_USB_STATUS_MASK;
	usb_status >>= MT6360_USB_STATUS_SHFT;
	switch (usb_status) {
	case MT6360_CHG_TYPE_NOVBUS:
		dev_dbg(mci->dev, "Received attach interrupt, no vbus\n");
		goto out;
	case MT6360_CHG_TYPE_UNDER_GOING:
		dev_dbg(mci->dev, "Received attach interrupt, under going...\n");
		goto out;
	case MT6360_CHG_TYPE_SDP:
		mci->psy_usb_type = POWER_SUPPLY_USB_TYPE_SDP;
		break;
	case MT6360_CHG_TYPE_SDPNSTD:
		mci->psy_usb_type = POWER_SUPPLY_USB_TYPE_SDP;
		break;
	case MT6360_CHG_TYPE_CDP:
		mci->psy_usb_type = POWER_SUPPLY_USB_TYPE_CDP;
		break;
	case MT6360_CHG_TYPE_DCP:
		mci->psy_usb_type = POWER_SUPPLY_USB_TYPE_DCP;
		break;
	case MT6360_CHG_TYPE_DISABLE_BC12:
		dev_dbg(mci->dev, "Received attach interrupt, bc12 detect not enable\n");
		goto out;
	default:
		mci->psy_usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
		dev_dbg(mci->dev, "Received attach interrupt, reserved address\n");
		goto out;
	}

	dev_dbg(mci->dev, "Received attach interrupt, chg_type = %d\n", mci->psy_usb_type);
	if (last_usb_type != mci->psy_usb_type)
		power_supply_changed(mci->psy);
out:
	mutex_unlock(&mci->chgdet_lock);
	return IRQ_HANDLED;
}

static void mt6360_handle_chrdet_ext_evt(struct mt6360_chg_info *mci)
{
	int ret;
	bool pwr_rdy;

	mutex_lock(&mci->chgdet_lock);
	ret = mt6360_get_chrdet_ext_stat(mci, &pwr_rdy);
	if (ret < 0)
		goto out;
	if (mci->pwr_rdy == pwr_rdy) {
		dev_dbg(mci->dev, "Received vbus interrupt, pwr_rdy is same(%d)\n", pwr_rdy);
		goto out;
	}
	mci->pwr_rdy = pwr_rdy;
	dev_dbg(mci->dev, "Received vbus interrupt, pwr_rdy = %d\n", pwr_rdy);
	if (!pwr_rdy) {
		mci->psy_usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
		power_supply_changed(mci->psy);

	}
	ret = regmap_update_bits(mci->regmap,
				 MT6360_PMU_DEVICE_TYPE,
				 MT6360_USBCHGEN_MASK,
				 pwr_rdy ? MT6360_USBCHGEN_MASK : 0);
	if (ret < 0)
		goto out;
	mci->bc12_en = pwr_rdy;
out:
	mutex_unlock(&mci->chgdet_lock);
}

static void mt6360_chrdet_work(struct work_struct *work)
{
	struct mt6360_chg_info *mci = (struct mt6360_chg_info *)container_of(
				     work, struct mt6360_chg_info, chrdet_work);

	mt6360_handle_chrdet_ext_evt(mci);
}

static irqreturn_t mt6360_pmu_chrdet_ext_evt_handler(int irq, void *data)
{
	struct mt6360_chg_info *mci = data;

	mt6360_handle_chrdet_ext_evt(mci);
	return IRQ_HANDLED;
}

static int mt6360_chg_irq_register(struct platform_device *pdev)
{
	const struct {
		const char *name;
		irq_handler_t handler;
	} irq_descs[] = {
		{ "attach_i", mt6360_pmu_attach_i_handler },
		{ "chrdet_ext_evt", mt6360_pmu_chrdet_ext_evt_handler }
	};
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(irq_descs); i++) {
		ret = platform_get_irq_byname(pdev, irq_descs[i].name);
		if (ret < 0)
			return ret;

		ret = devm_request_threaded_irq(&pdev->dev, ret, NULL,
						irq_descs[i].handler,
						IRQF_TRIGGER_FALLING | IRQF_ONESHOT,
						irq_descs[i].name,
						platform_get_drvdata(pdev));
		if (ret < 0)
			return ret;
	}

	return 0;
}

static u32 mt6360_vinovp_trans_to_sel(u32 val)
{
	u32 vinovp_tbl[] = { 5500000, 6500000, 11000000, 14500000 };
	int i;

	/* Select the smaller and equal supported value */
	for (i = 0; i < ARRAY_SIZE(vinovp_tbl)-1; i++) {
		if (val < vinovp_tbl[i+1])
			break;
	}
	return i;
}

static int mt6360_chg_init_setting(struct mt6360_chg_info *mci)
{
	int ret;
	u32 sel;

	sel = mt6360_vinovp_trans_to_sel(mci->vinovp);
	ret = regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL19,
				  MT6360_VINOVP_MASK, sel << MT6360_VINOVP_SHFT);
	if (ret)
		return dev_err_probe(mci->dev, ret, "%s: Failed to apply vinovp\n", __func__);
	ret = regmap_update_bits(mci->regmap, MT6360_PMU_DEVICE_TYPE,
				 MT6360_USBCHGEN_MASK, 0);
	if (ret)
		return dev_err_probe(mci->dev, ret, "%s: Failed to disable bc12\n", __func__);
	ret = regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL2,
				 MT6360_IINLMTSEL_MASK,
				 MT6360_IINLMTSEL_AICR <<
					MT6360_IINLMTSEL_SHFT);
	if (ret)
		return dev_err_probe(mci->dev, ret,
				     "%s: Failed to switch iinlmtsel to aicr\n", __func__);
	usleep_range(5000, 6000);
	ret = regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL3,
				 MT6360_ILIM_EN_MASK, 0);
	if (ret)
		return dev_err_probe(mci->dev, ret,
				     "%s: Failed to disable ilim\n", __func__);
	ret = regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL10,
				 MT6360_OTG_OC_MASK, MT6360_OTG_OC_MASK);
	if (ret)
		return dev_err_probe(mci->dev, ret,
				     "%s: Failed to config otg oc to 3A\n", __func__);
	return 0;
}

static void mt6360_apply_battery_ichg(struct mt6360_chg_info *mci)
{
	struct power_supply_battery_info *info = NULL;
	const struct linear_range *r = &mt6360_chg_range[MT6360_RANGE_ICHG];
	u32 target_ua, sel, old_sel, old_ua, new_ua;
	unsigned int reg;
	bool found;
	int ret;

	ret = power_supply_get_battery_info(mci->psy, &info);
	if (ret || !info || info->constant_charge_current_max_ua <= 0) {
		dev_warn(mci->dev,
			 "battery charge-current limit unavailable (%d), keeping hardware default\n",
			 ret ? ret : -EINVAL);
		return;
	}

	target_ua = clamp_t(u32, (u32)info->constant_charge_current_max_ua,
			    MT6360_ICHG_MIN, MT6360_ICHG_MAX);

	/* Round down: never exceed the battery profile's maximum charge current. */
	ret = linear_range_get_selector_low(r, target_ua, &sel, &found);
	if (ret) {
		dev_err(mci->dev, "invalid charge current %u uA\n", target_ua);
		return;
	}

	ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL7, &reg);
	if (ret)
		return;
	old_sel = (reg & MT6360_ICHG_MASK) >> MT6360_ICHG_SHFT;
	if (old_sel != sel) {
		ret = regmap_update_bits(mci->regmap, MT6360_PMU_CHG_CTRL7,
					 MT6360_ICHG_MASK,
					 sel << MT6360_ICHG_SHFT);
		if (ret) {
			dev_err(mci->dev, "failed to set charge current: %d\n", ret);
			return;
		}

		ret = regmap_read(mci->regmap, MT6360_PMU_CHG_CTRL7, &reg);
		if (ret)
			return;
		if (((reg & MT6360_ICHG_MASK) >> MT6360_ICHG_SHFT) != sel) {
			dev_err(mci->dev,
				"charge current readback mismatch (wrote sel %u)\n",
				sel);
			return;
		}
	}

	linear_range_get_value(r, old_sel, &old_ua);
	linear_range_get_value(r, sel, &new_ua);
	dev_info(mci->dev,
		 "battery charge current %u mA -> %u mA (battery profile max %d uA)\n",
		 old_ua / 1000, new_ua / 1000,
		 info->constant_charge_current_max_ua);
}

static int mt6360_charger_probe(struct platform_device *pdev)
{
	struct mt6360_chg_info *mci;
	struct power_supply_config charger_cfg = {};
	struct regulator_config config = { };
	int ret;

	mci = devm_kzalloc(&pdev->dev, sizeof(*mci), GFP_KERNEL);
	if (!mci)
		return -ENOMEM;

	mci->dev = &pdev->dev;
	mci->vinovp = 6500000;
	mutex_init(&mci->chgdet_lock);
	platform_set_drvdata(pdev, mci);
	ret = devm_work_autocancel(&pdev->dev, &mci->chrdet_work, mt6360_chrdet_work);
	if (ret)
		return dev_err_probe(&pdev->dev, ret, "Failed to set delayed work\n");

	ret = device_property_read_u32(&pdev->dev, "richtek,vinovp-microvolt", &mci->vinovp);
	if (ret)
		dev_warn(&pdev->dev, "Failed to parse vinovp in DT, keep default 6.5v\n");
	mci->charger_class_backend = device_property_read_bool(&pdev->dev,
							      "mediatek,charger-class-backend");

	mci->regmap = dev_get_regmap(pdev->dev.parent, NULL);
	if (!mci->regmap)
		return dev_err_probe(&pdev->dev, -ENODEV, "Failed to get parent regmap\n");

	ret = mt6360_chg_init_setting(mci);
	if (ret)
		return dev_err_probe(&pdev->dev, ret, "Failed to initial setting\n");

	memcpy(&mci->psy_desc, &mt6360_charger_desc, sizeof(mci->psy_desc));
	mci->psy_desc.name = dev_name(&pdev->dev);
	charger_cfg.drv_data = mci;
	charger_cfg.fwnode = dev_fwnode(&pdev->dev);
	mci->psy = devm_power_supply_register(&pdev->dev,
					      &mci->psy_desc, &charger_cfg);
	if (IS_ERR(mci->psy))
		return dev_err_probe(&pdev->dev, PTR_ERR(mci->psy),
				     "Failed to register power supply dev\n");

	mt6360_apply_battery_ichg(mci);

#if IS_ENABLED(CONFIG_MTK_CHARGER_BOMB)
	if (mci->charger_class_backend) {
		struct charger_device *chg_dev;

		chg_dev = charger_device_register("primary_chg", &pdev->dev, mci,
						  &mt6360_chg_class_ops,
						  &mt6360_chg_class_props);
		if (IS_ERR(chg_dev))
			return dev_err_probe(&pdev->dev, PTR_ERR(chg_dev),
					     "Failed to register charger_class backend\n");
		mci->chg_dev = chg_dev;
		ret = devm_add_action_or_reset(&pdev->dev,
					       mt6360_chg_class_unregister, chg_dev);
		if (ret)
			return dev_err_probe(&pdev->dev, ret,
					     "Failed to add charger_class cleanup\n");
		dev_info(&pdev->dev, "charger_class backend registered (primary_chg)\n");
	}
#else
	if (mci->charger_class_backend)
		dev_warn(&pdev->dev, "charger-class-backend ignored: CONFIG_MTK_CHARGER_BOMB disabled\n");
#endif

	ret = mt6360_chg_irq_register(pdev);
	if (ret)
		return dev_err_probe(&pdev->dev, ret, "Failed to register irqs\n");

	config.dev = &pdev->dev;
	config.regmap = mci->regmap;
	config.driver_data = mci;
	mci->otg_rdev = devm_regulator_register(&pdev->dev, &mt6360_otg_rdesc,
						&config);
	if (IS_ERR(mci->otg_rdev))
		return PTR_ERR(mci->otg_rdev);

	mci->psy_nb.notifier_call = mt6360_psy_notify;
	ret = power_supply_reg_notifier(&mci->psy_nb);
	if (ret)
		return dev_err_probe(&pdev->dev, ret, "Failed to register psy notifier\n");
	ret = devm_add_action_or_reset(&pdev->dev, mt6360_unreg_psy_notifier, mci);
	if (ret)
		return dev_err_probe(&pdev->dev, ret, "Failed to add notifier cleanup\n");

	mutex_lock(&mci->chgdet_lock);
	mt6360_sync_input_limit_from_psys(mci);
	mutex_unlock(&mci->chgdet_lock);

	schedule_work(&mci->chrdet_work);

	return 0;
}

static const struct of_device_id __maybe_unused mt6360_charger_of_id[] = {
	{ .compatible = "mediatek,mt6360-chg", },
	{},
};
MODULE_DEVICE_TABLE(of, mt6360_charger_of_id);

static const struct platform_device_id mt6360_charger_id[] = {
	{ .name = "mt6360-chg" },
	{ }
};
MODULE_DEVICE_TABLE(platform, mt6360_charger_id);

static struct platform_driver mt6360_charger_driver = {
	.driver = {
		.name = "mt6360-chg",
		.of_match_table = mt6360_charger_of_id,
	},
	.probe = mt6360_charger_probe,
	.id_table = mt6360_charger_id,
};
module_platform_driver(mt6360_charger_driver);

MODULE_AUTHOR("Gene Chen <gene_chen@richtek.com>");
MODULE_DESCRIPTION("MT6360 Charger Driver");
MODULE_LICENSE("GPL");
