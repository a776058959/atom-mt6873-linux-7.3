// SPDX-License-Identifier: GPL-2.0
/*
 * Minimal vendor power-supply bridge for the MTK charger_bomb stack on mainline.
 * Registers the legacy 'usb', 'charger' and 'main' power supplies backed by
 * struct mt_charger (the drvdata layout expected by xmusb350 and SwitchCharging2)
 * and provides strong battery_get_* implementations reading the mainline
 * power supplies instead of the vendor PMIC/gauge drivers.
 */
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/power_supply.h>
#include <linux/slab.h>
#include <linux/string.h>

#include <mt-plat/charger_class.h>
#include <mt-plat/charger_type.h>
#include <mt-plat/mtk_battery.h>
#include "mtk_charger_intf.h"

struct atom_cti {
	int cc_orientation;
	int typec_mode;
	int usb_plug;
	int pd_active;
	int pd_verifed;
	int pd_type;
};

struct atom_chg_bridge {
	struct mt_charger mt;
	struct atom_cti cti;
	struct power_supply *identify;
	int ffc_mode;
	struct power_supply_desc bms_desc;
	struct power_supply_config bms_cfg;
	struct power_supply *bms_psy;
};

static struct atom_chg_bridge *g_bridge;

static struct power_supply *bridge_identify(struct atom_chg_bridge *b)
{
	if (!b->identify)
		b->identify = power_supply_get_by_name("Charger_Identify");
	return b->identify;
}

static int qc35_to_ps_type(int qc)
{
	switch (qc) {
	case QC35_SDP:
		return POWER_SUPPLY_TYPE_USB;
	case QC35_CDP:
		return POWER_SUPPLY_TYPE_USB_CDP;
	case QC35_DCP:
	case QC35_OCP:
		return POWER_SUPPLY_TYPE_USB_DCP;
	case QC35_HVDCP:
	case QC35_HVDCP_20:
		return POWER_SUPPLY_TYPE_USB_HVDCP;
	case QC35_HVDCP_30:
	case QC35_HVDCP_30_18:
	case QC35_HVDCP_30_27:
		return POWER_SUPPLY_TYPE_USB_HVDCP_3;
	case QC35_HVDCP_3_PLUS_18:
	case QC35_HVDCP_3_PLUS_27:
		return POWER_SUPPLY_TYPE_USB_HVDCP_3_PLUS;
	case QC35_FLOAT:
		return POWER_SUPPLY_TYPE_USB_FLOAT;
	default:
		return POWER_SUPPLY_TYPE_UNKNOWN;
	}
}

static enum power_supply_property atom_usb_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_CURRENT_MAX,
	POWER_SUPPLY_PROP_VOLTAGE_MAX,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_INPUT_CURRENT_NOW,
	POWER_SUPPLY_PROP_TYPEC_CC_ORIENTATION,
	POWER_SUPPLY_PROP_TYPEC_POWER_ROLE,
	POWER_SUPPLY_PROP_TYPE,
	POWER_SUPPLY_PROP_REAL_TYPE,
	POWER_SUPPLY_PROP_HVDCP3_TYPE,
	POWER_SUPPLY_PROP_TYPEC_MODE,
	POWER_SUPPLY_PROP_CONNECTOR_TEMP,
	POWER_SUPPLY_PROP_VBUS_DISABLE,
	POWER_SUPPLY_PROP_PD_AUTHENTICATION,
	POWER_SUPPLY_PROP_PD_ACTIVE,
	POWER_SUPPLY_PROP_FASTCHARGE_MODE,
	POWER_SUPPLY_PROP_PD_TYPE,
	POWER_SUPPLY_PROP_QUICK_CHARGE_TYPE,
	POWER_SUPPLY_PROP_TYPE_RECHECK,
	POWER_SUPPLY_PROP_PD_VERIFY_IN_PROCESS,
};

static enum power_supply_property atom_chg_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_CHARGE_TYPE,
};

static enum power_supply_property atom_main_props[] = {
	POWER_SUPPLY_PROP_TYPE,
	POWER_SUPPLY_PROP_INPUT_CURRENT_NOW,
	POWER_SUPPLY_PROP_CURRENT_NOW,
	POWER_SUPPLY_PROP_TEMP_MAX,
	POWER_SUPPLY_PROP_TEMP_MIN,
	POWER_SUPPLY_PROP_TEMP_CONNECT,
	POWER_SUPPLY_PROP_VOLTAGE_MAX,
};

static int atom_usb_get_property(struct power_supply *psy,
				 enum power_supply_property psp,
				 union power_supply_propval *val)
{
	struct mt_charger *mt = power_supply_get_drvdata(psy);
	struct atom_chg_bridge *b = container_of(mt, struct atom_chg_bridge, mt);
	union power_supply_propval pval;
	int rc;

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = b->cti.usb_plug;
		return 0;
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = (mt->chg_type != CHARGER_UNKNOWN);
		return 0;
	case POWER_SUPPLY_PROP_REAL_TYPE:
		if (b->cti.pd_active != POWER_SUPPLY_PD_INACTIVE) {
			val->intval = POWER_SUPPLY_TYPE_USB_PD;
			return 0;
		}
		if (bridge_identify(b) &&
		    !power_supply_get_property(b->identify,
				POWER_SUPPLY_PROP_QC35_CHG_TYPE, &pval)) {
			val->intval = qc35_to_ps_type(pval.intval);
			return 0;
		}
		if (mt->usb_desc.type != POWER_SUPPLY_TYPE_UNKNOWN) {
			val->intval = mt->usb_desc.type;
			return 0;
		}
		return -ENODATA;
	case POWER_SUPPLY_PROP_TYPE:
		val->intval = POWER_SUPPLY_TYPE_UNKNOWN;
		return 0;
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		val->intval = battery_get_vbus();
		return 0;
	case POWER_SUPPLY_PROP_VOLTAGE_MAX:
		val->intval = 5000000;
		return 0;
	case POWER_SUPPLY_PROP_CURRENT_MAX:
		val->intval = 500000;
		return 0;
	case POWER_SUPPLY_PROP_INPUT_CURRENT_NOW:
		val->intval = 0;
		return 0;
	case POWER_SUPPLY_PROP_TYPEC_CC_ORIENTATION:
		val->intval = 1 + b->cti.cc_orientation;
		return 0;
	case POWER_SUPPLY_PROP_TYPEC_POWER_ROLE:
		val->intval = 0;
		return 0;
	case POWER_SUPPLY_PROP_TYPEC_MODE:
		val->intval = b->cti.typec_mode;
		return 0;
	case POWER_SUPPLY_PROP_CONNECTOR_TEMP:
		val->intval = 250;
		return 0;
	case POWER_SUPPLY_PROP_VBUS_DISABLE:
		val->intval = mt->vbus_disable;
		return 0;
	case POWER_SUPPLY_PROP_PD_ACTIVE:
		val->intval = b->cti.pd_active;
		return 0;
	case POWER_SUPPLY_PROP_PD_TYPE:
		val->intval = b->cti.pd_type;
		return 0;
	case POWER_SUPPLY_PROP_PD_AUTHENTICATION:
		val->intval = b->cti.pd_verifed;
		return 0;
	case POWER_SUPPLY_PROP_FASTCHARGE_MODE:
	case POWER_SUPPLY_PROP_QUICK_CHARGE_TYPE:
	case POWER_SUPPLY_PROP_HVDCP3_TYPE:
	case POWER_SUPPLY_PROP_TYPE_RECHECK:
	case POWER_SUPPLY_PROP_PD_VERIFY_IN_PROCESS:
		val->intval = 0;
		return 0;
	default:
		return -EINVAL;
	}
}

static int atom_usb_set_property(struct power_supply *psy,
				 enum power_supply_property psp,
				 const union power_supply_propval *val)
{
	struct mt_charger *mt = power_supply_get_drvdata(psy);
	struct atom_chg_bridge *b = container_of(mt, struct atom_chg_bridge, mt);

	switch (psp) {
	case POWER_SUPPLY_PROP_VBUS_DISABLE:
		mt->vbus_disable = val->intval;
		return 0;
	case POWER_SUPPLY_PROP_PD_ACTIVE:
		b->cti.pd_active = val->intval;
		return 0;
	default:
		return 0;
	}
}

static int atom_chg_get_property(struct power_supply *psy,
				 enum power_supply_property psp,
				 union power_supply_propval *val)
{
	struct mt_charger *mt = power_supply_get_drvdata(psy);
	struct atom_chg_bridge *b = container_of(mt, struct atom_chg_bridge, mt);

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = b->cti.usb_plug;
		return 0;
	case POWER_SUPPLY_PROP_CHARGE_TYPE:
		val->intval = mt->chg_type;
		return 0;
	default:
		return -EINVAL;
	}
}

static int atom_chg_set_property(struct power_supply *psy,
				 enum power_supply_property psp,
				 const union power_supply_propval *val)
{
	struct mt_charger *mt = power_supply_get_drvdata(psy);
	struct atom_chg_bridge *b = container_of(mt, struct atom_chg_bridge, mt);

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		mt->chg_online = val->intval;
		b->cti.usb_plug = val->intval;
		return 0;
	case POWER_SUPPLY_PROP_CHARGE_TYPE:
		mt->chg_type = val->intval;
		b->cti.usb_plug = (val->intval != CHARGER_UNKNOWN);
		if (mt->usb_psy)
			power_supply_changed(mt->usb_psy);
		return 0;
	default:
		return 0;
	}
}

static int atom_main_get_property(struct power_supply *psy,
				 enum power_supply_property psp,
				 union power_supply_propval *val)
{
	struct mt_charger *mt = power_supply_get_drvdata(psy);
	struct atom_chg_bridge *b = container_of(mt, struct atom_chg_bridge, mt);

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = b->cti.usb_plug;
		return 0;
	case POWER_SUPPLY_PROP_TYPE:
		val->intval = POWER_SUPPLY_TYPE_MAINS;
		return 0;
	case POWER_SUPPLY_PROP_VOLTAGE_MAX:
		val->intval = 5000000;
		return 0;
	case POWER_SUPPLY_PROP_CURRENT_NOW:
	case POWER_SUPPLY_PROP_INPUT_CURRENT_NOW:
		val->intval = 0;
		return 0;
	case POWER_SUPPLY_PROP_TEMP_MAX:
		val->intval = 450;
		return 0;
	case POWER_SUPPLY_PROP_TEMP_MIN:
		val->intval = 0;
		return 0;
	case POWER_SUPPLY_PROP_TEMP_CONNECT:
		val->intval = 250;
		return 0;
	default:
		return -EINVAL;
	}
}

static int atom_main_set_property(struct power_supply *psy,
				 enum power_supply_property psp,
				 const union power_supply_propval *val)
{
	return 0;
}

static enum power_supply_property atom_bms_props[] = {
	POWER_SUPPLY_PROP_CAPACITY,
	POWER_SUPPLY_PROP_CAPACITY_RAW,
	POWER_SUPPLY_PROP_TEMP,
	POWER_SUPPLY_PROP_FASTCHARGE_MODE,
	POWER_SUPPLY_PROP_AUTHENTIC,
};

static int atom_bms_get_property(struct power_supply *psy,
				 enum power_supply_property psp,
				 union power_supply_propval *val)
{
	struct atom_chg_bridge *b = power_supply_get_drvdata(psy);
	int soc;

	switch (psp) {
	case POWER_SUPPLY_PROP_CAPACITY:
		soc = battery_get_soc();
		if (soc < 0)
			return -ENODATA;
		val->intval = soc;
		return 0;
	case POWER_SUPPLY_PROP_CAPACITY_RAW:
		soc = battery_get_soc();
		if (soc < 0)
			return -ENODATA;
		val->intval = soc * 100;
		return 0;
	case POWER_SUPPLY_PROP_TEMP:
		val->intval = battery_get_bat_temperature();
		return 0;
	case POWER_SUPPLY_PROP_FASTCHARGE_MODE:
		val->intval = b->ffc_mode;
		return 0;
	case POWER_SUPPLY_PROP_AUTHENTIC:
		val->intval = 1;
		return 0;
	default:
		return -EINVAL;
	}
}

static int atom_bms_set_property(struct power_supply *psy,
				 enum power_supply_property psp,
				 const union power_supply_propval *val)
{
	struct atom_chg_bridge *b = power_supply_get_drvdata(psy);

	if (psp == POWER_SUPPLY_PROP_FASTCHARGE_MODE)
		b->ffc_mode = val->intval;
	return 0;
}

/* ---- strong battery_get_* overrides for the vendor charger stack ---- */

static bool atom_read_psy_prop(const char *name,
			       enum power_supply_property prop, int *out)
{
	struct power_supply *psy = power_supply_get_by_name(name);
	union power_supply_propval val;
	int rc;

	if (!psy)
		return false;
	memset(&val, 0, sizeof(val));
	rc = power_supply_get_property(psy, prop, &val);
	power_supply_put(psy);
	if (rc)
		return false;
	*out = val.intval;
	return true;
}

signed int battery_get_vbus(void)
{
	struct atom_chg_bridge *b = g_bridge;
	union power_supply_propval val;
	int mv = 0;

	if (b && bridge_identify(b) &&
	    !power_supply_get_property(b->identify,
			POWER_SUPPLY_PROP_QC35_VIN, &val) && val.intval > 0)
		return val.intval;
	return mv;
}
EXPORT_SYMBOL_GPL(battery_get_vbus);

signed int battery_get_bat_voltage(void)
{
	int uv = 0;

	if (atom_read_psy_prop("battery", POWER_SUPPLY_PROP_VOLTAGE_NOW, &uv))
		return uv / 1000;
	return 0;
}
EXPORT_SYMBOL_GPL(battery_get_bat_voltage);

signed int battery_get_bat_current(void)
{
	int ua = 0;

	if (atom_read_psy_prop("battery", POWER_SUPPLY_PROP_CURRENT_NOW, &ua))
		return ua / 1000;
	return 0;
}
EXPORT_SYMBOL_GPL(battery_get_bat_current);

signed int battery_get_bat_current_mA(void)
{
	return battery_get_bat_current();
}
EXPORT_SYMBOL_GPL(battery_get_bat_current_mA);

static int atom_bridge_soc_estimate(void)
{
	int uv = 0, mv, soc;

	if (!atom_read_psy_prop("battery", POWER_SUPPLY_PROP_VOLTAGE_NOW, &uv) || uv <= 0)
		return -1;
	mv = uv / 1000;
	if (mv >= 4450)
		return 100;
	if (mv <= 3400)
		return 0;
	soc = (mv - 3400) * 100 / (4450 - 3400);
	return soc;
}

signed int battery_get_soc(void)
{
	int cap = 0;

	if (atom_read_psy_prop("battery", POWER_SUPPLY_PROP_CAPACITY, &cap) &&
	    cap >= 0 && cap <= 100)
		return cap;
	return atom_bridge_soc_estimate();
}
EXPORT_SYMBOL_GPL(battery_get_soc);

signed int battery_get_uisoc(void)
{
	return battery_get_soc();
}
EXPORT_SYMBOL_GPL(battery_get_uisoc);

signed int battery_get_bat_temperature(void)
{
	int temp = 0;

	if (atom_read_psy_prop("battery", POWER_SUPPLY_PROP_TEMP, &temp)) {
		/* adc-battery reports milli-degrees C; vendor expects 0.1 C */
		if (temp > 2000 || temp < -2000)
			temp /= 100;
		return temp;
	}
	return 250;
}
EXPORT_SYMBOL_GPL(battery_get_bat_temperature);

/* Vendor PMIC helpers: the battery exists (mainline battery psy); cable det from xmusb350. */
bool pmic_is_battery_exist(void)
{
	return true;
}
EXPORT_SYMBOL_GPL(pmic_is_battery_exist);

unsigned int upmu_get_rgs_chrdet(void)
{
	return g_bridge ? g_bridge->cti.usb_plug : 0;
}
EXPORT_SYMBOL_GPL(upmu_get_rgs_chrdet);


static int __init atom_charger_psy_bridge_init(void)
{
	struct atom_chg_bridge *b;
	int rc;

	b = kzalloc(sizeof(*b), GFP_KERNEL);
	if (!b)
		return -ENOMEM;
	b->mt.cti = (struct chg_type_info *)&b->cti;
	b->cti.pd_active = POWER_SUPPLY_PD_INACTIVE;
	b->mt.chg_type = CHARGER_UNKNOWN;
	b->mt.usb_desc.name = "usb";
	b->mt.usb_desc.type = POWER_SUPPLY_TYPE_UNKNOWN;
	b->mt.usb_desc.properties = atom_usb_props;
	b->mt.usb_desc.num_properties = ARRAY_SIZE(atom_usb_props);
	b->mt.usb_desc.get_property = atom_usb_get_property;
	b->mt.usb_desc.set_property = atom_usb_set_property;
	b->mt.usb_cfg.drv_data = &b->mt;
	b->mt.usb_psy = power_supply_register(NULL, &b->mt.usb_desc, &b->mt.usb_cfg);
	if (IS_ERR(b->mt.usb_psy)) {
		rc = PTR_ERR(b->mt.usb_psy);
		goto err_free;
	}
	b->mt.chg_desc.name = "charger";
	b->mt.chg_desc.type = POWER_SUPPLY_TYPE_MAINS;
	b->mt.chg_desc.properties = atom_chg_props;
	b->mt.chg_desc.num_properties = ARRAY_SIZE(atom_chg_props);
	b->mt.chg_desc.get_property = atom_chg_get_property;
	b->mt.chg_desc.set_property = atom_chg_set_property;
	b->mt.chg_cfg.drv_data = &b->mt;
	b->mt.chg_psy = power_supply_register(NULL, &b->mt.chg_desc, &b->mt.chg_cfg);
	if (IS_ERR(b->mt.chg_psy)) {
		rc = PTR_ERR(b->mt.chg_psy);
		goto err_usb;
	}
	b->mt.main_desc.name = "main";
	b->mt.main_desc.type = POWER_SUPPLY_TYPE_MAINS;
	b->mt.main_desc.properties = atom_main_props;
	b->mt.main_desc.num_properties = ARRAY_SIZE(atom_main_props);
	b->mt.main_desc.get_property = atom_main_get_property;
	b->mt.main_desc.set_property = atom_main_set_property;
	b->mt.main_cfg.drv_data = &b->mt;
	b->mt.main_psy = power_supply_register(NULL, &b->mt.main_desc, &b->mt.main_cfg);
	if (IS_ERR(b->mt.main_psy)) {
		rc = PTR_ERR(b->mt.main_psy);
		goto err_chg;
	}
	b->bms_desc.name = "bms";
	b->bms_desc.type = POWER_SUPPLY_TYPE_BATTERY;
	b->bms_desc.properties = atom_bms_props;
	b->bms_desc.num_properties = ARRAY_SIZE(atom_bms_props);
	b->bms_desc.get_property = atom_bms_get_property;
	b->bms_desc.set_property = atom_bms_set_property;
	b->bms_cfg.drv_data = b;
	b->bms_psy = power_supply_register(NULL, &b->bms_desc, &b->bms_cfg);
	if (IS_ERR(b->bms_psy)) {
		rc = PTR_ERR(b->bms_psy);
		goto err_main;
	}
	g_bridge = b;
	pr_info("atom charger psy bridge registered (usb/charger/main/bms)\n");
	return 0;
err_main:
	power_supply_unregister(b->mt.main_psy);
err_chg:
	power_supply_unregister(b->mt.chg_psy);
err_usb:
	power_supply_unregister(b->mt.usb_psy);
err_free:
	kfree(b);
	return rc;
}
subsys_initcall(atom_charger_psy_bridge_init);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("Atom MT6360 charger vendor power-supply bridge");
