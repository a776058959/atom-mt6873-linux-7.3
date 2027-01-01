// SPDX-License-Identifier: GPL-2.0
/*
 * Linux 7.3 compatibility bridge for the vendor MTK/Xiaomi charger_bomb
 * sources. Built only when CONFIG_XMUSB350_DET_CHG is enabled.
 *
 * P1 compile slice: no device tree node exists yet, so the driver never
 * probes and the weak stubs below are never called. They exist so that the
 * built-in vmlinux link resolves the vendor symbols whose real providers
 * (mtk_charger.c and the PMIC charger-detect backend) land in later slices.
 * Strong definitions added later override these weak ones.
 */
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/gpio.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/types.h>

#include <mt-plat/charger_type.h>
#include <mt-plat/mtk_battery.h>
#include <mt-plat/mtk_boot.h>
#include <mt-plat/mtk_charger.h>
#include <mt-plat/upmu_common.h>
#include "mtk_charger_intf.h"

static void charger_bomb_gpio_release(void *data)
{
	gpio_free((unsigned long)data);
}

/*
 * 7.3 dropped devm_gpio_request()/devm_gpio_free() from the legacy GPIO API.
 * Rebuild them on top of gpio_request() plus a device-managed action so the
 * request is still released both explicitly (ISP pinctrl hand-over) and on
 * driver detach.
 */
int devm_gpio_request(struct device *dev, unsigned gpio, const char *label)
{
	int ret;

	ret = gpio_request(gpio, label);
	if (ret)
		return ret;

	return devm_add_action_or_reset(dev, charger_bomb_gpio_release,
					(void *)(unsigned long)gpio);
}

void devm_gpio_free(struct device *dev, unsigned gpio)
{
	devm_release_action(dev, charger_bomb_gpio_release,
			    (void *)(unsigned long)gpio);
}

/* Provided by mtk_charger.c once the charger core slice lands. */
__weak struct charger_consumer *charger_manager_get_by_name(struct device *dev,
							    const char *supply_name)
{
	return NULL;
}

__weak int charger_manager_enable_charging(struct charger_consumer *consumer,
					   int idx, bool en)
{
	return -ENOTSUPP;
}

__weak int chg_set_fastcharge_mode(bool enable)
{
	return -ENOTSUPP;
}

/* Vendor PMIC charger-detect hooks; no mainline backend yet. */
__weak void Charger_Detect_Init(void)
{
}

__weak void Charger_Detect_Release(void)
{
}

/* Vendor PMIC query hooks; no mainline backend yet (compile-only). */
__weak bool pmic_is_battery_exist(void)
{
	return false;
}

__weak int pmic_is_bif_exist(void)
{
	return 0;
}

__weak int pmic_get_charging_current(void)
{
	return 0;
}

__weak int pmic_get_battery_voltage(void)
{
	return 0;
}

__weak int pmic_get_bif_battery_voltage(int *vbat)
{
	if (vbat)
		*vbat = 0;
	return 0;
}

__weak int pmic_enable_hw_vbus_ovp(bool enable)
{
	return -ENOTSUPP;
}

__weak void mtk_pmic_enable_chr_type_det(bool en)
{
}

__weak unsigned int upmu_get_rgs_chrdet(void)
{
	return 0;
}

__weak bool upmu_is_chr_det(void)
{
	return false;
}

/* Vendor boot-mode query; resolves to normal boot for compile-only. */
__weak enum boot_mode get_boot_mode(void)
{
	return NORMAL_BOOT;
}

/*
 * Vendor fuel-gauge query hooks (mt-plat/mtk_battery.h). No mainline
 * battery backend exists yet; compile-only stubs return zero. A real
 * backend can read the mainline battery power supplies instead.
 */
__weak signed int battery_get_bat_voltage(void)
{
	return 0;
}

__weak signed int battery_get_bat_current(void)
{
	return 0;
}

__weak signed int battery_get_bat_current_mA(void)
{
	return 0;
}

__weak signed int battery_get_soc(void)
{
	return 0;
}

__weak signed int battery_get_uisoc(void)
{
	return 0;
}

__weak signed int battery_get_bat_temperature(void)
{
	return 0;
}

__weak signed int battery_get_vbus(void)
{
	return 0;
}

/* Vendor maxim-detected flag (mtk_charger_intf.h); no backend yet. */
bool __weak suppld_maxim;
