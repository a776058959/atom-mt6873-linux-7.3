/*
 * BQ2570x battery charging driver
 *
 * Copyright (C) 2017 Texas Instruments *
 * Copyright (C) 2021 XiaoMi, Inc.
 * This package is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.

 * THIS PACKAGE IS PROVIDED ``AS IS'' AND WITHOUT ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED
 * WARRANTIES OF MERCHANTIBILITY AND FITNESS FOR A PARTICULAR PURPOSE.
 */

#define pr_fmt(fmt)	"[bq2597x] %s: " fmt, __func__

#include <linux/gpio.h>
#include <linux/i2c.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/power_supply.h>
#include <linux/slab.h>
#include <linux/kernel.h>
#include <linux/sched.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/err.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/of_regulator.h>
#include <linux/regulator/machine.h>
#include <linux/debugfs.h>
#include <linux/bitops.h>
#include <linux/math64.h>
#include <linux/atomic.h>
#include <linux/workqueue.h>
#include <linux/ktime.h>
#include <linux/jiffies.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>

#include "bq25970_reg.h"
#include <mt-plat/charger_class.h>
/*#include "bq2597x.h"*/

static int bq_charge_done;

/* Interlock exported to mt6360_charger; mirrors bq->pump_active. */
static atomic_t bq2597x_pump_active_state = ATOMIC_INIT(0);

bool bq2597x_pump_active(void)
{
	return atomic_read(&bq2597x_pump_active_state) != 0;
}
EXPORT_SYMBOL_GPL(bq2597x_pump_active);

enum {
	ADC_IBUS,
	ADC_VBUS,
	ADC_VAC,
	ADC_VOUT,
	ADC_VBAT,
	ADC_IBAT,
	ADC_TBUS,
	ADC_TBAT,
	ADC_TDIE,
	ADC_MAX_NUM,
};

/*
 * Vendor values are floats; keep the same LSB scaling with integer math
 * (units of 1e-7) instead of unforeseeable FP/NEON context in get_property.
 */
#define SC8551_ADC_LSB_SCALE	10000000LL
static const s64 sc8551_adc_lsb_scaled[] = {
	[ADC_IBUS]	= 15625000LL,	/* 1.5625 */
	[ADC_VBUS]	= 37500000LL,	/* 3.75 */
	[ADC_VAC]	= 50000000LL,	/* 5 */
	[ADC_VOUT]	= 12500000LL,	/* 1.25 */
	[ADC_VBAT]	= 12575000LL,	/* 1.2575 */
	[ADC_IBAT]	= 31250000LL,	/* 3.125 */
	[ADC_TBUS]	= 9766LL,	/* 0.0009766 */
	[ADC_TBAT]	= 9766LL,	/* 0.0009766 */
	[ADC_TDIE]	= 5000000LL,	/* 0.5 */
};

#define BQ25970_ROLE_STDALONE   0
#define BQ25970_ROLE_SLAVE	1
#define BQ25970_ROLE_MASTER	2

enum {
	BQ25970_STDALONE,
	BQ25970_SLAVE,
	BQ25970_MASTER,
};

enum {
	BQ25970,
	SC8551,
};

static int bq2597x_mode_data[] = {
	[BQ25970_STDALONE] = BQ25970_STDALONE,
	[BQ25970_MASTER] = BQ25970_ROLE_MASTER,
	[BQ25970_SLAVE] = BQ25970_ROLE_SLAVE,
};


#define	BAT_OVP_ALARM		BIT(7)
#define BAT_OCP_ALARM		BIT(6)
#define	BUS_OVP_ALARM		BIT(5)
#define	BUS_OCP_ALARM		BIT(4)
#define	BAT_UCP_ALARM		BIT(3)
#define	VBUS_INSERT		BIT(2)
#define VBAT_INSERT		BIT(1)
#define	ADC_DONE		BIT(0)

#define BAT_OVP_FAULT		BIT(7)
#define BAT_OCP_FAULT		BIT(6)
#define BUS_OVP_FAULT		BIT(5)
#define BUS_OCP_FAULT		BIT(4)
#define TBUS_TBAT_ALARM		BIT(3)
#define TS_BAT_FAULT		BIT(2)
#define	TS_BUS_FAULT		BIT(1)
#define	TS_DIE_FAULT		BIT(0)

/*below used for comm with other module*/
#define	BAT_OVP_FAULT_SHIFT			0
#define	BAT_OCP_FAULT_SHIFT			1
#define	BUS_OVP_FAULT_SHIFT			2
#define	BUS_OCP_FAULT_SHIFT			3
#define	BAT_THERM_FAULT_SHIFT			4
#define	BUS_THERM_FAULT_SHIFT			5
#define	DIE_THERM_FAULT_SHIFT			6

#define	BAT_OVP_FAULT_MASK		(1 << BAT_OVP_FAULT_SHIFT)
#define	BAT_OCP_FAULT_MASK		(1 << BAT_OCP_FAULT_SHIFT)
#define	BUS_OVP_FAULT_MASK		(1 << BUS_OVP_FAULT_SHIFT)
#define	BUS_OCP_FAULT_MASK		(1 << BUS_OCP_FAULT_SHIFT)
#define	BAT_THERM_FAULT_MASK		(1 << BAT_THERM_FAULT_SHIFT)
#define	BUS_THERM_FAULT_MASK		(1 << BUS_THERM_FAULT_SHIFT)
#define	DIE_THERM_FAULT_MASK		(1 << DIE_THERM_FAULT_SHIFT)

#define	BAT_OVP_ALARM_SHIFT			0
#define	BAT_OCP_ALARM_SHIFT			1
#define	BUS_OVP_ALARM_SHIFT			2
#define	BUS_OCP_ALARM_SHIFT			3
#define	BAT_THERM_ALARM_SHIFT			4
#define	BUS_THERM_ALARM_SHIFT			5
#define	DIE_THERM_ALARM_SHIFT			6
#define BAT_UCP_ALARM_SHIFT			7

#define	BAT_OVP_ALARM_MASK		(1 << BAT_OVP_ALARM_SHIFT)
#define	BAT_OCP_ALARM_MASK		(1 << BAT_OCP_ALARM_SHIFT)
#define	BUS_OVP_ALARM_MASK		(1 << BUS_OVP_ALARM_SHIFT)
#define	BUS_OCP_ALARM_MASK		(1 << BUS_OCP_ALARM_SHIFT)
#define	BAT_THERM_ALARM_MASK		(1 << BAT_THERM_ALARM_SHIFT)
#define	BUS_THERM_ALARM_MASK		(1 << BUS_THERM_ALARM_SHIFT)
#define	DIE_THERM_ALARM_MASK		(1 << DIE_THERM_ALARM_SHIFT)
#define	BAT_UCP_ALARM_MASK		(1 << BAT_UCP_ALARM_SHIFT)

#define VBAT_REG_STATUS_SHIFT			0
#define IBAT_REG_STATUS_SHIFT			1

#define VBAT_REG_STATUS_MASK		(1 << VBAT_REG_STATUS_SHIFT)
#define IBAT_REG_STATUS_MASK		(1 << VBAT_REG_STATUS_SHIFT)

#define bq_err(fmt, ...)								\
do {											\
	if (bq->mode == BQ25970_ROLE_MASTER)						\
		printk(KERN_ERR "[bq2597x-MASTER]:%s:" fmt, __func__, ##__VA_ARGS__);	\
	else if (bq->mode == BQ25970_ROLE_SLAVE)					\
		printk(KERN_ERR "[bq2597x-SLAVE]:%s:" fmt, __func__, ##__VA_ARGS__);	\
	else										\
		printk(KERN_ERR "[bq2597x-STANDALONE]:%s:" fmt, __func__, ##__VA_ARGS__);\
} while (0);

#define bq_info(fmt, ...)								\
do {											\
	if (bq->mode == BQ25970_ROLE_MASTER)						\
		printk(KERN_INFO "[bq2597x-MASTER]:%s:" fmt, __func__, ##__VA_ARGS__);	\
	else if (bq->mode == BQ25970_ROLE_SLAVE)					\
		printk(KERN_INFO "[bq2597x-SLAVE]:%s:" fmt, __func__, ##__VA_ARGS__);	\
	else										\
		printk(KERN_INFO "[bq2597x-STANDALONE]:%s:" fmt, __func__, ##__VA_ARGS__);\
} while (0);

#define bq_dbg(fmt, ...)								\
do {											\
	if (bq->mode == BQ25970_ROLE_MASTER)						\
		printk(KERN_DEBUG "[bq2597x-MASTER]:%s:" fmt, __func__, ##__VA_ARGS__);	\
	else if (bq->mode == BQ25970_ROLE_SLAVE)					\
		printk(KERN_DEBUG "[bq2597x-SLAVE]:%s:" fmt, __func__, ##__VA_ARGS__);	\
	else										\
		printk(KERN_DEBUG "[bq2597x-STANDALONE]:%s:" fmt, __func__, ##__VA_ARGS__);\
} while (0);

#undef bq_info
#define bq_info  bq_err
#undef bq_debug
#define bq_debug  bq_err

enum hvdcp3_type {
	HVDCP3_NONE = 0,
	HVDCP3_CLASSA_18W,
	HVDCP3_CLASSB_27W,
	HVDCP3_P_CLASSA_18W,
	HVDCP3_P_CLASSB_27W,
};

#define BUS_OVP_FOR_QC			11000
#define BUS_OVP_ALARM_FOR_QC			9500
#define BUS_OCP_FOR_QC_CLASS_A			3250
#define BUS_OCP_ALARM_FOR_QC_CLASS_A			2000

#define BUS_OCP_FOR_QC_CLASS_B			4000
#define BUS_OCP_ALARM_FOR_QC_CLASS_B			3000

#define BUS_OVP_FOR_QC35					11000
#define BUS_OVP_ALARM_FOR_QC35				9500
#define BUS_OCP_FOR_QC35_CLASS_A_P			3000
#define BUS_OCP_ALARM_FOR_QC35_CLASS_A_P	2550

/*end*/

struct bq2597x_cfg {
	bool bat_ovp_disable;
	bool bat_ocp_disable;
	bool bat_ovp_alm_disable;
	bool bat_ocp_alm_disable;

	int bat_ovp_th;
	int bat_ovp_alm_th;
	int bat_ocp_th;
	int bat_ocp_alm_th;

	bool bus_ovp_alm_disable;
	bool bus_ocp_disable;
	bool bus_ocp_alm_disable;

	int bus_ovp_th;
	int bus_ovp_alm_th;
	int bus_ocp_th;
	int bus_ocp_alm_th;

	bool bat_ucp_alm_disable;

	int bat_ucp_alm_th;
	int ac_ovp_th;

	bool bat_therm_disable;
	bool bus_therm_disable;
	bool die_therm_disable;

	int bat_therm_th; /*in %*/
	int bus_therm_th; /*in %*/
	int die_therm_th; /*in degC*/

	int sense_r_mohm;
};

struct bq2597x {
	struct device *dev;
	struct i2c_client *client;

	/* P2 read-only probe: block every register write when set from DT */
	bool readonly_mode;

	int part_no;
	int revision;

	int chip_vendor;
	int mode;

	struct mutex data_lock;
	struct mutex i2c_rw_lock;
	struct mutex charging_disable_lock;
	struct mutex irq_complete;

	bool irq_waiting;
	bool irq_disabled;
	bool resume_completed;

	bool batt_present;
	bool vbus_present;

	bool usb_present;
	bool charge_enabled;	/* Register bit status */

	/* ADC reading */
	int vbat_volt;
	int vbus_volt;
	int vout_volt;
	int vac_volt;

	int ibat_curr;
	int ibus_curr;

	int bat_temp;
	int bus_temp;
	int die_temp;

	/* alarm/fault status */
	bool bat_ovp_fault;
	bool bat_ocp_fault;
	bool bus_ovp_fault;
	bool bus_ocp_fault;

	bool bat_ovp_alarm;
	bool bat_ocp_alarm;
	bool bus_ovp_alarm;
	bool bus_ocp_alarm;

	bool bat_ucp_alarm;

	bool bat_therm_alarm;
	bool bus_therm_alarm;
	bool die_therm_alarm;

	bool bat_therm_fault;
	bool bus_therm_fault;
	bool die_therm_fault;

	bool therm_shutdown_flag;
	bool therm_shutdown_stat;

	bool vbat_reg;
	bool ibat_reg;

	int  prev_alarm;
	int  prev_fault;

	int chg_ma;
	int chg_mv;

	int charge_state;

	struct bq2597x_cfg *cfg;

	/* Always 0: the debugfs skip_reads/skip_writes knobs are removed. */
	int skip_writes;
	int skip_reads;

	/* Stage 2 controlled charge pump state */
	bool pump_armed;
	atomic_t pump_active;
	bool pump_stopping;
	const char *pump_stop_reason;
	struct delayed_work pump_monitor;
	struct mutex pump_lock;
	ktime_t pump_deadline;
	ktime_t pump_start_kt;
	ktime_t pump_last_log;
	s64 pump_elapsed_ms;
	bool pump_logged;
	int pump_contract_mv;
	int pump_adj_count;
	ktime_t pump_adjust_until;
	ktime_t pump_last_adj;
	struct power_supply *pump_tcpm;
	int pump_prev_vbat;
	bool pump_have_vbat;
	int pump_sag_mv;

	struct bq2597x_platform_data *platform_data;

	struct delayed_work monitor_work;

	struct dentry *debug_root;

	struct power_supply_desc psy_desc;
	struct power_supply_config psy_cfg;
	struct power_supply *fc2_psy;

	int hv_charge_enable;
};

static int bq2597x_set_acovp_th(struct bq2597x *bq, int threshold);
static int bq2597x_set_busovp_th(struct bq2597x *bq, int threshold);
static int bq2597x_pump_start(struct bq2597x *bq);
static int bq2597x_pump_stop(struct bq2597x *bq, const char *reason,
			     bool allow_retry);

#define BQ_PUMP_MONITOR_MS		100
#define BQ_PUMP_TIMEOUT_MS		5000
#define BQ_PUMP_VBAT_MIN_MV		3300
#define BQ_PUMP_VBAT_MAX_MV		4430
#define BQ_PUMP_VBUS_START_MAX_MV	10000
#define BQ_PUMP_VBUS_STOP_MAX_MV	10050
#define BQ_PUMP_VBUS_CONTRACT_TOL_MV	300
#define BQ_PUMP_VBUS_WIN_LOW_MV		250
#define BQ_PUMP_VBUS_WIN_HIGH_MV		400
#define BQ_PUMP_VBUS_WIN_TOL_MV		20
#define BQ_PUMP_VBUS_STOP_LOW_MV	200
#define BQ_PUMP_VBUS_STOP_HIGH_MV	550
#define BQ_PUMP_IBUS_MAX_MA		1600
#define BQ_PUMP_IBAT_MAX_MA		2800
#define BQ_PUMP_TEMP_MIN_MC		15000
#define BQ_PUMP_TEMP_MAX_MC		45000
#define BQ_PUMP_LOG_INTERVAL_MS		500
	#define BQ_PUMP_VBUS_WIN_TARGET_MV	300
	#define BQ_PUMP_LOOP_MARGIN_MV	150
	#define BQ_PUMP_SAG_MIN_MV		50
	#define BQ_PUMP_SAG_MAX_MV		500
	#define BQ_PUMP_ADJUST_INTERVAL_MS	500
	#define BQ_PUMP_ADJUST_FIRST_STEP_MV	200
	#define BQ_PUMP_ADJUST_GRACE_MS		400
	#define BQ_PUMP_ADJUST_MAX_TRIES	8
	#define BQ_PUMP_ADJUST_SETTLE_MS	300
	#define BQ_PUMP_START_GRACE_MS		600
	#define BQ_PUMP_VBAT_AGREE_MV		50
	#define BQ_PUMP_ADJUST_STEP_MV		60

/************************************************************************/
static int __bq2597x_read_byte(struct bq2597x *bq, u8 reg, u8 *data)
{
	s32 ret;

	ret = i2c_smbus_read_byte_data(bq->client, reg);
	if (ret < 0) {
		bq_err("i2c read fail: can't read from reg 0x%02X\n", reg);
		return ret;
	}

	*data = (u8) ret;

	return 0;
}

static int __bq2597x_write_byte(struct bq2597x *bq, int reg, u8 val)
{
	s32 ret;

	if (bq->readonly_mode) {
		pr_info_ratelimited(
			"[bq2597x] %s: read-only probe, skip reg 0x%02X write\n",
			__func__, reg);
		return -EPERM;
	}

	ret = i2c_smbus_write_byte_data(bq->client, reg, val);
	if (ret < 0) {
		bq_err("i2c write fail: can't write 0x%02X to reg 0x%02X: %d\n",
		       val, reg, ret);
		return ret;
	}
	return 0;
}

static int __bq2597x_read_word(struct bq2597x *bq, u8 reg, u16 *data)
{
	s32 ret;

	ret = i2c_smbus_read_word_data(bq->client, reg);
	if (ret < 0) {
		bq_err("i2c read fail: can't read from reg 0x%02X\n", reg);
		return ret;
	}

	*data = (u16) ret;

	return 0;
}

static int bq2597x_read_byte(struct bq2597x *bq, u8 reg, u8 *data)
{
	int ret;

	if (bq->skip_reads) {
		*data = 0;
		return 0;
	}

	mutex_lock(&bq->i2c_rw_lock);
	ret = __bq2597x_read_byte(bq, reg, data);
	mutex_unlock(&bq->i2c_rw_lock);

	return ret;
}

static int bq2597x_write_byte(struct bq2597x *bq, u8 reg, u8 data)
{
	int ret;

	if (bq->skip_writes)
		return 0;

	mutex_lock(&bq->i2c_rw_lock);
	ret = __bq2597x_write_byte(bq, reg, data);
	mutex_unlock(&bq->i2c_rw_lock);

	return ret;
}

static int bq2597x_read_word(struct bq2597x *bq, u8 reg, u16 *data)
{
	int ret;

	if (bq->skip_reads) {
		*data = 0;
		return 0;
	}

	mutex_lock(&bq->i2c_rw_lock);
	ret = __bq2597x_read_word(bq, reg, data);
	mutex_unlock(&bq->i2c_rw_lock);

	return ret;
}

static int bq2597x_update_bits(struct bq2597x *bq, u8 reg,
				    u8 mask, u8 data)
{
	int ret;
	u8 tmp;

	if (bq->skip_reads || bq->skip_writes)
		return 0;

	mutex_lock(&bq->i2c_rw_lock);
	ret = __bq2597x_read_byte(bq, reg, &tmp);
	if (ret) {
		bq_err("Failed: reg=%02X, ret=%d\n", reg, ret);
		goto out;
	}

	tmp &= ~mask;
	tmp |= data & mask;

	ret = __bq2597x_write_byte(bq, reg, tmp);
	if (ret)
		bq_err("Failed: reg=%02X, ret=%d\n", reg, ret);

out:
	mutex_unlock(&bq->i2c_rw_lock);
	return ret;
}

/*********************************************************************/

/* Kept for stage 2 / SC8551; the set_property path is closed in stage 1. */
static int __maybe_unused sc8551_set_charge_mode(struct bq2597x *bq, int mode)
{
	int ret;
	u8 val;

	if (bq->chip_vendor != SC8551)
		return ret;

	if (mode != SC8551_CHARGE_MODE_BYPASS && mode != SC8551_CHARGE_MODE_DIV2)
		return ret;

	val = mode << SC8551_CHARGE_MODE_SHIFT;

	ret = bq2597x_update_bits(bq, SC8551_REG_31,
				SC8551_CHARGE_MODE_MASK, val);

	/* in bypass mode, ovp will be set to half value automatically */
	/* in charge_pump mode, should set it manually */
	if (mode == SC8551_CHARGE_MODE_DIV2) {
		ret = bq2597x_set_acovp_th(bq, bq->cfg->ac_ovp_th);
		ret = bq2597x_set_busovp_th(bq, bq->cfg->bus_ovp_th);
	}

	return ret;
}

static int sc8551_get_charge_mode(struct bq2597x *bq)
{
	int ret;
	u8 val;

	if (bq->chip_vendor != SC8551)
		return -1;

	ret = bq2597x_read_byte(bq, SC8551_REG_31, &val);

	return (int)(val & SC8551_CHARGE_MODE_MASK);
}


/*********************************************************************/

static int bq2597x_enable_charge(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_CHG_ENABLE;
	else
		val = BQ2597X_CHG_DISABLE;

	val <<= BQ2597X_CHG_EN_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_0C,
				BQ2597X_CHG_EN_MASK, val);

	return ret;
}

static int bq2597x_check_charge_enabled(struct bq2597x *bq, bool *enabled)
{
	int ret;
	u8 val;

	ret = bq2597x_read_byte(bq, BQ2597X_REG_0C, &val);
	if (!ret)
		*enabled = !!(val & BQ2597X_CHG_EN_MASK);
	return ret;
}

/* Stage 1: CHG_EN may only be cleared. Retry and verify by readback. */
static int bq2597x_force_charge_off(struct bq2597x *bq)
{
	bool enabled = true;
	int ret = 0;
	int i;

	if (bq->readonly_mode)
		return -EPERM;

	for (i = 0; i < 3; i++) {
		ret = bq2597x_enable_charge(bq, false);
		if (!ret) {
			ret = bq2597x_check_charge_enabled(bq, &enabled);
			if (!ret && !enabled) {
				bq->charge_enabled = false;
				return 0;
			}
			if (!ret)
				ret = -EIO;
		}
		bq_err("failed to force CHG_EN=0 (try %d): %d\n", i + 1, ret);
	}
	bq->charge_enabled = enabled;
	return ret;
}

static int bq2597x_enable_wdt(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_WATCHDOG_ENABLE;
	else
		val = BQ2597X_WATCHDOG_DISABLE;

	val <<= BQ2597X_WATCHDOG_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_0B,
				BQ2597X_WATCHDOG_DIS_MASK, val);
	return ret;
}

static int bq2597x_set_wdt(struct bq2597x *bq, int ms)
{
	int ret;
	u8 val;

	if (ms == 500)
		val = BQ2597X_WATCHDOG_0P5S;
	else if (ms == 1000)
		val = BQ2597X_WATCHDOG_1S;
	else if (ms == 5000)
		val = BQ2597X_WATCHDOG_5S;
	else if (ms == 30000)
		val = BQ2597X_WATCHDOG_30S;
	else
		val = BQ2597X_WATCHDOG_30S;

	val <<= BQ2597X_WATCHDOG_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_0B,
				BQ2597X_WATCHDOG_MASK, val);
	return ret;
}

static int bq2597x_enable_batovp(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_BAT_OVP_ENABLE;
	else
		val = BQ2597X_BAT_OVP_DISABLE;

	val <<= BQ2597X_BAT_OVP_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_00,
				BQ2597X_BAT_OVP_DIS_MASK, val);
	return ret;
}

static int bq2597x_set_batovp_th(struct bq2597x *bq, int threshold)
{
	int ret;
	int ovp_base;
	u8 val;

	if (bq->chip_vendor == SC8551)
		ovp_base = SC8551_BAT_OVP_BASE;
	else
		ovp_base = BQ2597X_BAT_OVP_BASE;

	if (threshold < ovp_base)
		threshold = ovp_base;

	val = (threshold - ovp_base) / BQ2597X_BAT_OVP_LSB;

	val <<= BQ2597X_BAT_OVP_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_00,
				BQ2597X_BAT_OVP_MASK, val);
	return ret;
}

static int bq2597x_enable_batovp_alarm(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_BAT_OVP_ALM_ENABLE;
	else
		val = BQ2597X_BAT_OVP_ALM_DISABLE;

	val <<= BQ2597X_BAT_OVP_ALM_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_01,
				BQ2597X_BAT_OVP_ALM_DIS_MASK, val);
	return ret;
}

static int bq2597x_set_batovp_alarm_th(struct bq2597x *bq, int threshold)
{
	int ret;
	u8 val;

	if (threshold < BQ2597X_BAT_OVP_ALM_BASE)
		threshold = BQ2597X_BAT_OVP_ALM_BASE;

	val = (threshold - BQ2597X_BAT_OVP_ALM_BASE) / BQ2597X_BAT_OVP_ALM_LSB;

	val <<= BQ2597X_BAT_OVP_ALM_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_01,
				BQ2597X_BAT_OVP_ALM_MASK, val);
	return ret;
}

static int bq2597x_enable_batocp(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_BAT_OCP_ENABLE;
	else
		val = BQ2597X_BAT_OCP_DISABLE;

	val <<= BQ2597X_BAT_OCP_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_02,
				BQ2597X_BAT_OCP_DIS_MASK, val);
	return ret;
}

static int bq2597x_set_batocp_th(struct bq2597x *bq, int threshold)
{
	int ret;
	u8 val;

	if (threshold < BQ2597X_BAT_OCP_BASE)
		threshold = BQ2597X_BAT_OCP_BASE;

	val = (threshold - BQ2597X_BAT_OCP_BASE) / BQ2597X_BAT_OCP_LSB;

	val <<= BQ2597X_BAT_OCP_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_02,
				BQ2597X_BAT_OCP_MASK, val);
	return ret;
}

static int bq2597x_enable_batocp_alarm(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_BAT_OCP_ALM_ENABLE;
	else
		val = BQ2597X_BAT_OCP_ALM_DISABLE;

	val <<= BQ2597X_BAT_OCP_ALM_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_03,
				BQ2597X_BAT_OCP_ALM_DIS_MASK, val);
	return ret;
}

static int bq2597x_set_batocp_alarm_th(struct bq2597x *bq, int threshold)
{
	int ret;
	u8 val;

	if (threshold < BQ2597X_BAT_OCP_ALM_BASE)
		threshold = BQ2597X_BAT_OCP_ALM_BASE;

	val = (threshold - BQ2597X_BAT_OCP_ALM_BASE) / BQ2597X_BAT_OCP_ALM_LSB;

	val <<= BQ2597X_BAT_OCP_ALM_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_03,
				BQ2597X_BAT_OCP_ALM_MASK, val);
	return ret;
}


static int bq2597x_set_busovp_th(struct bq2597x *bq, int threshold)
{
	int ret;
	u8 val;

	if (threshold < BQ2597X_BUS_OVP_BASE)
		threshold = BQ2597X_BUS_OVP_BASE;

	val = (threshold - BQ2597X_BUS_OVP_BASE) / BQ2597X_BUS_OVP_LSB;

	val <<= BQ2597X_BUS_OVP_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_06,
				BQ2597X_BUS_OVP_MASK, val);
	return ret;
}

static int bq2597x_enable_busovp_alarm(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_BUS_OVP_ALM_ENABLE;
	else
		val = BQ2597X_BUS_OVP_ALM_DISABLE;

	val <<= BQ2597X_BUS_OVP_ALM_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_07,
				BQ2597X_BUS_OVP_ALM_DIS_MASK, val);
	return ret;
}

static int bq2597x_set_busovp_alarm_th(struct bq2597x *bq, int threshold)
{
	int ret;
	u8 val;

	if (threshold < BQ2597X_BUS_OVP_ALM_BASE)
		threshold = BQ2597X_BUS_OVP_ALM_BASE;

	val = (threshold - BQ2597X_BUS_OVP_ALM_BASE) / BQ2597X_BUS_OVP_ALM_LSB;

	val <<= BQ2597X_BUS_OVP_ALM_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_07,
				BQ2597X_BUS_OVP_ALM_MASK, val);
	return ret;
}

static int bq2597x_enable_busocp(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_BUS_OCP_ENABLE;
	else
		val = BQ2597X_BUS_OCP_DISABLE;

	val <<= BQ2597X_BUS_OCP_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_08,
				BQ2597X_BUS_OCP_DIS_MASK, val);
	return ret;
}


static int bq2597x_set_busocp_th(struct bq2597x *bq, int threshold)
{
	int ret;
	u8 val;

	if (threshold < BQ2597X_BUS_OCP_BASE)
		threshold = BQ2597X_BUS_OCP_BASE;

	val = (threshold - BQ2597X_BUS_OCP_BASE) / BQ2597X_BUS_OCP_LSB;

	val <<= BQ2597X_BUS_OCP_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_08,
				BQ2597X_BUS_OCP_MASK, val);
	return ret;
}

static int bq2597x_enable_busocp_alarm(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_BUS_OCP_ALM_ENABLE;
	else
		val = BQ2597X_BUS_OCP_ALM_DISABLE;

	val <<= BQ2597X_BUS_OCP_ALM_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_09,
				BQ2597X_BUS_OCP_ALM_DIS_MASK, val);
	return ret;
}

static int bq2597x_set_busocp_alarm_th(struct bq2597x *bq, int threshold)
{
	int ret;
	u8 val;

	if (threshold < BQ2597X_BUS_OCP_ALM_BASE)
		threshold = BQ2597X_BUS_OCP_ALM_BASE;

	val = (threshold - BQ2597X_BUS_OCP_ALM_BASE) / BQ2597X_BUS_OCP_ALM_LSB;

	val <<= BQ2597X_BUS_OCP_ALM_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_09,
				BQ2597X_BUS_OCP_ALM_MASK, val);
	return ret;
}

static int bq2597x_enable_batucp_alarm(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_BAT_UCP_ALM_ENABLE;
	else
		val = BQ2597X_BAT_UCP_ALM_DISABLE;

	val <<= BQ2597X_BAT_UCP_ALM_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_04,
				BQ2597X_BAT_UCP_ALM_DIS_MASK, val);
	return ret;
}

static int bq2597x_set_batucp_alarm_th(struct bq2597x *bq, int threshold)
{
	int ret;
	u8 val;

	if (threshold < BQ2597X_BAT_UCP_ALM_BASE)
		threshold = BQ2597X_BAT_UCP_ALM_BASE;

	val = (threshold - BQ2597X_BAT_UCP_ALM_BASE) / BQ2597X_BAT_UCP_ALM_LSB;

	val <<= BQ2597X_BAT_UCP_ALM_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_04,
				BQ2597X_BAT_UCP_ALM_MASK, val);
	return ret;
}

static int bq2597x_set_acovp_th(struct bq2597x *bq, int threshold)
{
	int ret;
	u8 val;

	if (threshold < BQ2597X_AC_OVP_BASE)
		threshold = BQ2597X_AC_OVP_BASE;

	if (threshold == BQ2597X_AC_OVP_6P5V)
		val = 0x07;
	else
		val = (threshold - BQ2597X_AC_OVP_BASE) /  BQ2597X_AC_OVP_LSB;

	val <<= BQ2597X_AC_OVP_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_05,
				BQ2597X_AC_OVP_MASK, val);

	return ret;

}

static int bq2597x_set_vdrop_th(struct bq2597x *bq, int threshold)
{
	int ret;
	u8 val;

	if (threshold == 300)
		val = BQ2597X_VDROP_THRESHOLD_300MV;
	else
		val = BQ2597X_VDROP_THRESHOLD_400MV;

	val <<= BQ2597X_VDROP_THRESHOLD_SET_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_05,
				BQ2597X_VDROP_THRESHOLD_SET_MASK,
				val);

	return ret;
}

static int bq2597x_set_vdrop_deglitch(struct bq2597x *bq, int us)
{
	int ret;
	u8 val;

	if (us == 8)
		val = BQ2597X_VDROP_DEGLITCH_8US;
	else
		val = BQ2597X_VDROP_DEGLITCH_5MS;

	val <<= BQ2597X_VDROP_DEGLITCH_SET_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_05,
				BQ2597X_VDROP_DEGLITCH_SET_MASK,
				val);
	return ret;
}

static int bq2597x_enable_bat_therm(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_TSBAT_ENABLE;
	else
		val = BQ2597X_TSBAT_DISABLE;

	val <<= BQ2597X_TSBAT_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_0C,
				BQ2597X_TSBAT_DIS_MASK, val);
	return ret;
}

/*
 * the input threshold is the raw value that would write to register directly.
 */
static int bq2597x_set_bat_therm_th(struct bq2597x *bq, u8 threshold)
{
	int ret;

	ret = bq2597x_write_byte(bq, BQ2597X_REG_29, threshold);
	return ret;
}

static int bq2597x_enable_bus_therm(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_TSBUS_ENABLE;
	else
		val = BQ2597X_TSBUS_DISABLE;

	val <<= BQ2597X_TSBUS_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_0C,
				BQ2597X_TSBUS_DIS_MASK, val);
	return ret;
}

/*
 * the input threshold is the raw value that would write to register directly.
 */
static int bq2597x_set_bus_therm_th(struct bq2597x *bq, u8 threshold)
{
	int ret;

	ret = bq2597x_write_byte(bq, BQ2597X_REG_28, threshold);
	return ret;
}


static int bq2597x_enable_die_therm(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_TDIE_ENABLE;
	else
		val = BQ2597X_TDIE_DISABLE;

	val <<= BQ2597X_TDIE_DIS_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_0C,
				BQ2597X_TDIE_DIS_MASK, val);
	return ret;
}

/*
 * please be noted that the unit here is degC
 */
static int bq2597x_set_die_therm_th(struct bq2597x *bq, u8 threshold)
{
	int ret;
	u8 val;

	/*BE careful, LSB is here is 1/LSB, so we use multiply here*/
	val = (threshold - BQ2597X_TDIE_ALM_BASE) * BQ2597X_TDIE_ALM_LSB;
	val <<= BQ2597X_TDIE_ALM_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_2A,
				BQ2597X_TDIE_ALM_MASK, val);
	return ret;
}

static int bq2597x_enable_adc(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_ADC_ENABLE;
	else
		val = BQ2597X_ADC_DISABLE;

	val <<= BQ2597X_ADC_EN_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_14,
				BQ2597X_ADC_EN_MASK, val);
	return ret;
}

static int bq2597x_set_adc_average(struct bq2597x *bq, bool avg)
{
	int ret;
	u8 val;

	if (avg)
		val = BQ2597X_ADC_AVG_ENABLE;
	else
		val = BQ2597X_ADC_AVG_DISABLE;

	val <<= BQ2597X_ADC_AVG_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_14,
				BQ2597X_ADC_AVG_MASK, val);
	return 0;
}

static int bq2597x_set_adc_scanrate(struct bq2597x *bq, bool oneshot)
{
	int ret;
	u8 val;

	if (oneshot)
		val = BQ2597X_ADC_RATE_ONESHOT;
	else
		val = BQ2597X_ADC_RATE_CONTINOUS;

	val <<= BQ2597X_ADC_RATE_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_14,
				BQ2597X_ADC_EN_MASK, val);
	return ret;
}

static int bq2597x_set_adc_bits(struct bq2597x *bq, int bits)
{
	int ret;
	u8 val;

	if (bits > 15)
		bits = 15;
	if (bits < 12)
		bits = 12;
	val = 15 - bits;

	val <<= BQ2597X_ADC_SAMPLE_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_14,
				BQ2597X_ADC_SAMPLE_MASK, val);
	return ret;
}

#define ADC_REG_BASE 0x16
static int bq2597x_get_adc_data(struct bq2597x *bq, int channel,  int *result)
{
	int ret;
	u16 val;
	s16 t;

	if (channel < 0 || channel >= ADC_MAX_NUM)
		return -EINVAL;

	ret = bq2597x_read_word(bq, ADC_REG_BASE + (channel << 1), &val);
	if (ret < 0)
		return ret;
	t = val & 0xFF;
	t <<= 8;
	t |= (val >> 8) & 0xFF;
	*result = t;

	if (bq->chip_vendor == SC8551) {
		s64 scaled = (s64)t * sc8551_adc_lsb_scaled[channel];

		*result = (int)(scaled / SC8551_ADC_LSB_SCALE);
	}

	return 0;
}

static int bq2597x_set_adc_scan(struct bq2597x *bq, int channel, bool enable)
{
	int ret;
	u8 reg;
	u8 mask;
	u8 shift;
	u8 val;

	if (channel > ADC_MAX_NUM)
		return -EINVAL;

	if (channel == ADC_IBUS) {
		reg = BQ2597X_REG_14;
		shift = BQ2597X_IBUS_ADC_DIS_SHIFT;
		mask = BQ2597X_IBUS_ADC_DIS_MASK;
	} else {
		reg = BQ2597X_REG_15;
		shift = 8 - channel;
		mask = 1 << shift;
	}

	if (enable)
		val = 0 << shift;
	else
		val = 1 << shift;

	ret = bq2597x_update_bits(bq, reg, mask, val);

	return ret;
}

static int sc8551_init_adc(struct bq2597x *bq)
{
	int ret;
	u8 val;

	ret = bq2597x_read_byte(bq, SC8551_REG_34, &val);
	if (ret)
		return ret;

	val |= 0x01;
	/* improve adc accuracy */
	ret = bq2597x_write_byte(bq, SC8551_REG_34, val);

	return ret;
}

static int bq2597x_set_alarm_int_mask(struct bq2597x *bq, u8 mask)
{
	int ret;
	u8 val;

	ret = bq2597x_read_byte(bq, BQ2597X_REG_0F, &val);
	if (ret)
		return ret;

	val |= mask;

	ret = bq2597x_write_byte(bq, BQ2597X_REG_0F, val);

	return ret;
}

static int bq2597x_clear_alarm_int_mask(struct bq2597x *bq, u8 mask)
{
	int ret;
	u8 val;

	ret = bq2597x_read_byte(bq, BQ2597X_REG_0F, &val);
	if (ret)
		return ret;

	val &= ~mask;

	ret = bq2597x_write_byte(bq, BQ2597X_REG_0F, val);

	return ret;
}

static int bq2597x_set_fault_int_mask(struct bq2597x *bq, u8 mask)
{
	int ret;
	u8 val;

	ret = bq2597x_read_byte(bq, BQ2597X_REG_12, &val);
	if (ret)
		return ret;

	val |= mask;

	ret = bq2597x_write_byte(bq, BQ2597X_REG_12, val);

	return ret;
}

static int bq2597x_clear_fault_int_mask(struct bq2597x *bq, u8 mask)
{
	int ret;
	u8 val;

	ret = bq2597x_read_byte(bq, BQ2597X_REG_12, &val);
	if (ret)
		return ret;

	val &= ~mask;

	ret = bq2597x_write_byte(bq, BQ2597X_REG_12, val);

	return ret;
}


static int bq2597x_set_sense_resistor(struct bq2597x *bq, int r_mohm)
{
	int ret;
	u8 val;

	if (r_mohm == 2)
		val = BQ2597X_SET_IBAT_SNS_RES_2MHM;
	else if (r_mohm == 5)
		val = BQ2597X_SET_IBAT_SNS_RES_5MHM;
	else
		return -EINVAL;

	val <<= BQ2597X_SET_IBAT_SNS_RES_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_2B,
				BQ2597X_SET_IBAT_SNS_RES_MASK,
				val);
	return ret;
}

static int bq2597x_set_ibus_ucp_thr(struct bq2597x *bq, int ibus_ucp_thr)
{
	int ret;
	u8 val;

	if (ibus_ucp_thr == 300)
		val = BQ2597X_IBUS_UCP_RISE_300MA;
	else if (ibus_ucp_thr == 500)
		val = BQ2597X_IBUS_UCP_RISE_500MA;
	else
		return -EINVAL;

	val <<= BQ2597X_IBUS_UCP_RISE_TH_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_2B,
				BQ2597X_IBUS_UCP_RISE_TH_MASK,
				val);
	return ret;
}

static int bq2597x_enable_regulation(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_EN_REGULATION_ENABLE;
	else
		val = BQ2597X_EN_REGULATION_DISABLE;

	val <<= BQ2597X_EN_REGULATION_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_2B,
				BQ2597X_EN_REGULATION_MASK,
				val);

	return ret;

}

static int bq2597x_enable_ucp(struct bq2597x *bq, bool enable)
{
	int ret;
	u8 val;

	if (enable)
		val = BQ2597X_IBUS_LOW_DG_5MS;
	else
		val = BQ2597X_IBUS_LOW_DG_10US;

	val <<= BQ2597X_IBUS_LOW_DG_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_2E,
				BQ2597X_IBUS_LOW_DG_MASK,
				val);

	return ret;

}

static int bq2597x_set_ss_timeout(struct bq2597x *bq, int timeout)
{
	int ret;
	u8 val;

	switch (timeout) {
	case 0:
		val = BQ2597X_SS_TIMEOUT_DISABLE;
		break;
	case 12:
		val = BQ2597X_SS_TIMEOUT_12P5MS;
		break;
	case 25:
		val = BQ2597X_SS_TIMEOUT_25MS;
		break;
	case 50:
		val = BQ2597X_SS_TIMEOUT_50MS;
		break;
	case 100:
		val = BQ2597X_SS_TIMEOUT_100MS;
		break;
	case 400:
		val = BQ2597X_SS_TIMEOUT_400MS;
		break;
	case 1500:
		val = BQ2597X_SS_TIMEOUT_1500MS;
		break;
	case 100000:
		val = BQ2597X_SS_TIMEOUT_100000MS;
		break;
	default:
		val = BQ2597X_SS_TIMEOUT_DISABLE;
		break;
	}

	val <<= BQ2597X_SS_TIMEOUT_SET_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_2B,
				BQ2597X_SS_TIMEOUT_SET_MASK,
				val);

	return ret;
}

static int bq2597x_set_ibat_reg_th(struct bq2597x *bq, int th_ma)
{
	int ret;
	u8 val;

	if (th_ma == 200)
		val = BQ2597X_IBAT_REG_200MA;
	else if (th_ma == 300)
		val = BQ2597X_IBAT_REG_300MA;
	else if (th_ma == 400)
		val = BQ2597X_IBAT_REG_400MA;
	else if (th_ma == 500)
		val = BQ2597X_IBAT_REG_500MA;
	else
		val = BQ2597X_IBAT_REG_500MA;

	val <<= BQ2597X_IBAT_REG_SHIFT;
	ret = bq2597x_update_bits(bq, BQ2597X_REG_2C,
				BQ2597X_IBAT_REG_MASK,
				val);

	return ret;

}

static int bq2597x_set_vbat_reg_th(struct bq2597x *bq, int th_mv)
{
	int ret;
	u8 val;

	if (th_mv == 50)
		val = BQ2597X_VBAT_REG_50MV;
	else if (th_mv == 100)
		val = BQ2597X_VBAT_REG_100MV;
	else if (th_mv == 150)
		val = BQ2597X_VBAT_REG_150MV;
	else
		val = BQ2597X_VBAT_REG_200MV;

	val <<= BQ2597X_VBAT_REG_SHIFT;

	ret = bq2597x_update_bits(bq, BQ2597X_REG_2C,
				BQ2597X_VBAT_REG_MASK,
				val);

	return ret;
}


static int bq2597x_check_reg_status(struct bq2597x *bq)
{
	int ret;
	u8 val;

	ret = bq2597x_read_byte(bq, BQ2597X_REG_2C, &val);
	if (!ret) {
		bq->vbat_reg = !!(val & BQ2597X_VBAT_REG_ACTIVE_STAT_MASK);
		bq->ibat_reg = !!(val & BQ2597X_IBAT_REG_ACTIVE_STAT_MASK);
	}

	return ret;
}

static int bq2597x_get_work_mode(struct bq2597x *bq, int *mode)
{
	int ret;
	u8 val;

	ret = bq2597x_read_byte(bq, BQ2597X_REG_0C, &val);

	if (ret) {
		bq_err("Failed to read operation mode register\n");
		return ret;
	}

	val = (val & BQ2597X_MS_MASK) >> BQ2597X_MS_SHIFT;
	if (val == BQ2597X_MS_MASTER)
		*mode = BQ25970_ROLE_MASTER;
	else if (val == BQ2597X_MS_SLAVE)
		*mode = BQ25970_ROLE_SLAVE;
	else
		*mode = BQ25970_ROLE_STDALONE;

	bq_info("work mode:%s\n", *mode == BQ25970_ROLE_STDALONE ? "Standalone" :
			(*mode == BQ25970_ROLE_SLAVE ? "Slave" : "Master"));
	return ret;
}

static int bq2597x_detect_device(struct bq2597x *bq)
{
	int ret;
	u8 data;

	/* SC8551 reg[2F] bit7 - bit4 is 0x50 */
	ret = bq2597x_read_byte(bq, SC8551_REG_2F, &data);
	if (ret == 0 && (data & SC8551_CHIP_VENDOR_MASK) == 0x50)
		bq->chip_vendor = SC8551;
	else
		bq->chip_vendor = BQ25970;

	ret = bq2597x_read_byte(bq, BQ2597X_REG_13, &data);
	if (ret == 0) {
		bq->part_no = (data & BQ2597X_DEV_ID_MASK);
		bq->part_no >>= BQ2597X_DEV_ID_SHIFT;
	}

	return ret;
}

static int bq2597x_parse_dt(struct bq2597x *bq, struct device *dev)
{
	int ret;
	struct device_node *np = dev->of_node;

	/* P2 read-only probe gate: no register writes, no init sequence */
	bq->readonly_mode = of_property_read_bool(np, "ti,read-only-probe");
	pr_info("[bq2597x] %s: read-only probe = %d\n", __func__,
		bq->readonly_mode);

	bq->cfg = devm_kzalloc(dev, sizeof(struct bq2597x_cfg),
					GFP_KERNEL);

	if (!bq->cfg)
		return -ENOMEM;

	bq->cfg->bat_ovp_disable = of_property_read_bool(np,
			"ti,bq2597x,bat-ovp-disable");
	bq->cfg->bat_ocp_disable = of_property_read_bool(np,
			"ti,bq2597x,bat-ocp-disable");
	bq->cfg->bat_ovp_alm_disable = of_property_read_bool(np,
			"ti,bq2597x,bat-ovp-alarm-disable");
	bq->cfg->bat_ocp_alm_disable = of_property_read_bool(np,
			"ti,bq2597x,bat-ocp-alarm-disable");
	bq->cfg->bus_ocp_disable = of_property_read_bool(np,
			"ti,bq2597x,bus-ocp-disable");
	bq->cfg->bus_ovp_alm_disable = of_property_read_bool(np,
			"ti,bq2597x,bus-ovp-alarm-disable");
	bq->cfg->bus_ocp_alm_disable = of_property_read_bool(np,
			"ti,bq2597x,bus-ocp-alarm-disable");
	bq->cfg->bat_ucp_alm_disable = of_property_read_bool(np,
			"ti,bq2597x,bat-ucp-alarm-disable");
	bq->cfg->bat_therm_disable = of_property_read_bool(np,
			"ti,bq2597x,bat-therm-disable");
	bq->cfg->bus_therm_disable = of_property_read_bool(np,
			"ti,bq2597x,bus-therm-disable");
	bq->cfg->die_therm_disable = of_property_read_bool(np,
			"ti,bq2597x,die-therm-disable");

	ret = of_property_read_u32(np, "ti,bq2597x,bat-ovp-threshold",
			&bq->cfg->bat_ovp_th);
	if (ret) {
		bq_err("failed to read bat-ovp-threshold\n");
		return ret;
	}
	ret = of_property_read_u32(np, "ti,bq2597x,bat-ovp-alarm-threshold",
			&bq->cfg->bat_ovp_alm_th);
	if (ret) {
		bq_err("failed to read bat-ovp-alarm-threshold\n");
		return ret;
	}
	ret = of_property_read_u32(np, "ti,bq2597x,bat-ocp-threshold",
			&bq->cfg->bat_ocp_th);
	if (ret) {
		bq_err("failed to read bat-ocp-threshold\n");
		return ret;
	}
	ret = of_property_read_u32(np, "ti,bq2597x,bat-ocp-alarm-threshold",
			&bq->cfg->bat_ocp_alm_th);
	if (ret) {
		bq_err("failed to read bat-ocp-alarm-threshold\n");
		return ret;
	}
	ret = of_property_read_u32(np, "ti,bq2597x,bus-ovp-threshold",
			&bq->cfg->bus_ovp_th);
	if (ret) {
		bq_err("failed to read bus-ovp-threshold\n");
		return ret;
	}
	ret = of_property_read_u32(np, "ti,bq2597x,bus-ovp-alarm-threshold",
			&bq->cfg->bus_ovp_alm_th);
	if (ret) {
		bq_err("failed to read bus-ovp-alarm-threshold\n");
		return ret;
	}
	ret = of_property_read_u32(np, "ti,bq2597x,bus-ocp-threshold",
			&bq->cfg->bus_ocp_th);
	if (ret) {
		bq_err("failed to read bus-ocp-threshold\n");
		return ret;
	}
	ret = of_property_read_u32(np, "ti,bq2597x,bus-ocp-alarm-threshold",
			&bq->cfg->bus_ocp_alm_th);
	if (ret) {
		bq_err("failed to read bus-ocp-alarm-threshold\n");
		return ret;
	}
	/*ret = of_property_read_u32(np, "ti,bq2597x,bat-ucp-alarm-threshold",
			&bq->cfg->bat_ucp_alm_th);
	if (ret) {
		bq_err("failed to read bat-ucp-alarm-threshold\n");
		return ret;
	}*/
	ret = of_property_read_u32(np, "ti,bq2597x,bat-therm-threshold",
			&bq->cfg->bat_therm_th);
	if (ret) {
		bq_err("failed to read bat-therm-threshold\n");
		return ret;
	}
	ret = of_property_read_u32(np, "ti,bq2597x,bus-therm-threshold",
			&bq->cfg->bus_therm_th);
	if (ret) {
		bq_err("failed to read bus-therm-threshold\n");
		return ret;
	}
	ret = of_property_read_u32(np, "ti,bq2597x,die-therm-threshold",
			&bq->cfg->die_therm_th);
	if (ret) {
		bq_err("failed to read die-therm-threshold\n");
		return ret;
	}

	ret = of_property_read_u32(np, "ti,bq2597x,ac-ovp-threshold",
			&bq->cfg->ac_ovp_th);
	if (ret) {
		bq_err("failed to read ac-ovp-threshold\n");
		return ret;
	}

	if (bq->chip_vendor == SC8551) {
		ret = of_property_read_u32(np, "sc8551,ac-ovp-threshold",
				&bq->cfg->ac_ovp_th);
		if (ret) {
			bq_err("failed to read sc8551 ac-ovp-threshold\n");
			return ret;
		}
	}

	ret = of_property_read_u32(np, "ti,bq2597x,sense-resistor-mohm",
			&bq->cfg->sense_r_mohm);
	if (ret) {
		bq_err("failed to read sense-resistor-mohm\n");
		return ret;
	}


	return 0;
}

static int bq2597x_init_protection(struct bq2597x *bq)
{
	int ret;

	ret = bq2597x_enable_batovp(bq, !bq->cfg->bat_ovp_disable);
	bq_info("%s bat ovp %s\n",
		bq->cfg->bat_ovp_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_enable_batocp(bq, !bq->cfg->bat_ocp_disable);
	bq_info("%s bat ocp %s\n",
		bq->cfg->bat_ocp_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_enable_batovp_alarm(bq, !bq->cfg->bat_ovp_alm_disable);
	bq_info("%s bat ovp alarm %s\n",
		bq->cfg->bat_ovp_alm_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_enable_batocp_alarm(bq, !bq->cfg->bat_ocp_alm_disable);
	bq_info("%s bat ocp alarm %s\n",
		bq->cfg->bat_ocp_alm_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_enable_batucp_alarm(bq, !bq->cfg->bat_ucp_alm_disable);
	bq_info("%s bat ocp alarm %s\n",
		bq->cfg->bat_ucp_alm_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_enable_busovp_alarm(bq, !bq->cfg->bus_ovp_alm_disable);
	bq_info("%s bus ovp alarm %s\n",
		bq->cfg->bus_ovp_alm_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_enable_busocp(bq, !bq->cfg->bus_ocp_disable);
	bq_info("%s bus ocp %s\n",
		bq->cfg->bus_ocp_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_enable_busocp_alarm(bq, !bq->cfg->bus_ocp_alm_disable);
	bq_info("%s bus ocp alarm %s\n",
		bq->cfg->bus_ocp_alm_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_enable_bat_therm(bq, !bq->cfg->bat_therm_disable);
	bq_info("%s bat therm %s\n",
		bq->cfg->bat_therm_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_enable_bus_therm(bq, !bq->cfg->bus_therm_disable);
	bq_info("%s bus therm %s\n",
		bq->cfg->bus_therm_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_enable_die_therm(bq, !bq->cfg->die_therm_disable);
	bq_info("%s die therm %s\n",
		bq->cfg->die_therm_disable ? "disable" : "enable",
		!ret ? "successfullly" : "failed");

	ret = bq2597x_set_batovp_th(bq, bq->cfg->bat_ovp_th);
	bq_info("set bat ovp th %d %s\n", bq->cfg->bat_ovp_th,
		!ret ? "successfully" : "failed");

	ret = bq2597x_set_batovp_alarm_th(bq, bq->cfg->bat_ovp_alm_th);
	bq_info("set bat ovp alarm threshold %d %s\n", bq->cfg->bat_ovp_alm_th,
		!ret ? "successfully" : "failed");

	ret = bq2597x_set_batocp_th(bq, bq->cfg->bat_ocp_th);
	bq_info("set bat ocp threshold %d %s\n", bq->cfg->bat_ocp_th,
		!ret ? "successfully" : "failed");

	ret = bq2597x_set_batocp_alarm_th(bq, bq->cfg->bat_ocp_alm_th);
	bq_info("set bat ocp alarm threshold %d %s\n", bq->cfg->bat_ocp_alm_th,
		!ret ? "successfully" : "failed");

	ret = bq2597x_set_busovp_th(bq, bq->cfg->bus_ovp_th);
	bq_info("set bus ovp threshold %d %s\n", bq->cfg->bus_ovp_th,
		!ret ? "successfully" : "failed");

	ret = bq2597x_set_busovp_alarm_th(bq, bq->cfg->bus_ovp_alm_th);
	bq_info("set bus ovp alarm threshold %d %s\n", bq->cfg->bus_ovp_alm_th,
		!ret ? "successfully" : "failed");

	ret = bq2597x_set_busocp_th(bq, bq->cfg->bus_ocp_th);
	bq_info("set bus ocp threshold %d %s\n", bq->cfg->bus_ocp_th,
		!ret ? "successfully" : "failed");

	ret = bq2597x_set_busocp_alarm_th(bq, bq->cfg->bus_ocp_alm_th);
	bq_info("set bus ocp alarm th %d %s\n", bq->cfg->bus_ocp_alm_th,
		!ret ? "successfully" : "failed");

	ret = bq2597x_set_batucp_alarm_th(bq, bq->cfg->bat_ucp_alm_th);
	bq_info("set bat ucp threshold %d %s\n", bq->cfg->bat_ucp_alm_th,
		!ret ? "successfully" : "failed");

	ret = bq2597x_set_bat_therm_th(bq, bq->cfg->bat_therm_th);
	bq_info("set die therm threshold %d %s\n", bq->cfg->bat_therm_th,
		!ret ? "successfully" : "failed");
	ret = bq2597x_set_bus_therm_th(bq, bq->cfg->bus_therm_th);
	bq_info("set bus therm threshold %d %s\n", bq->cfg->bus_therm_th,
		!ret ? "successfully" : "failed");
	ret = bq2597x_set_die_therm_th(bq, bq->cfg->die_therm_th);
	bq_info("set die therm threshold %d %s\n", bq->cfg->die_therm_th,
		!ret ? "successfully" : "failed");

	ret = bq2597x_set_acovp_th(bq, bq->cfg->ac_ovp_th);
	bq_info("set ac ovp threshold %d %s\n", bq->cfg->ac_ovp_th,
		!ret ? "successfully" : "failed");

	return 0;
}

static int bq2597x_init_adc(struct bq2597x *bq)
{
	bq2597x_set_adc_scanrate(bq, false);
	bq2597x_set_adc_bits(bq, 13);
	bq2597x_set_adc_average(bq, true);
	bq2597x_set_adc_scan(bq, ADC_IBUS, true);
	bq2597x_set_adc_scan(bq, ADC_VBUS, true);
	bq2597x_set_adc_scan(bq, ADC_VOUT, false);
	bq2597x_set_adc_scan(bq, ADC_VBAT, true);
	bq2597x_set_adc_scan(bq, ADC_IBAT, true);
	bq2597x_set_adc_scan(bq, ADC_TBUS, false);
	bq2597x_set_adc_scan(bq, ADC_TBAT, false);
	bq2597x_set_adc_scan(bq, ADC_TDIE, false);
	bq2597x_set_adc_scan(bq, ADC_VAC, true);

	if (bq->chip_vendor == SC8551)
		sc8551_init_adc(bq);

	bq2597x_enable_adc(bq, true);

	return 0;
}

static int bq2597x_init_int_src(struct bq2597x *bq)
{
	int ret;
	/*TODO:be careful ts bus and ts bat alarm bit mask is in
	 *	fault mask register, so you need call
	 *	bq2597x_set_fault_int_mask for tsbus and tsbat alarm
	 */
	ret = bq2597x_set_alarm_int_mask(bq, ADC_DONE
					| BAT_OCP_ALARM | BAT_UCP_ALARM
					| BAT_OVP_ALARM);
	if (ret) {
		bq_err("failed to set alarm mask:%d\n", ret);
		return ret;
	}
//#if 0
	ret = bq2597x_set_fault_int_mask(bq,
			TS_BUS_FAULT | TS_DIE_FAULT | TS_BAT_FAULT | BAT_OCP_FAULT);
	if (ret) {
		bq_err("failed to set fault mask:%d\n", ret);
		return ret;
	}
//#endif
	return ret;
}

static int bq2597x_init_regulation(struct bq2597x *bq)
{
	bq2597x_set_ibat_reg_th(bq, 200);
	bq2597x_set_vbat_reg_th(bq, 50);

	bq2597x_set_vdrop_deglitch(bq, 5000);
	bq2597x_set_vdrop_th(bq, 400);

	bq2597x_enable_regulation(bq, true);

	return 0;
}

static int bq2597x_init_device(struct bq2597x *bq)
{
	bq2597x_enable_wdt(bq, false);

	bq2597x_set_ss_timeout(bq, 100000);
	bq2597x_set_ibus_ucp_thr(bq, 300);
	bq2597x_enable_ucp(bq, 1);
	bq2597x_set_sense_resistor(bq, bq->cfg->sense_r_mohm);

	bq2597x_init_protection(bq);
	bq2597x_init_adc(bq);
	bq2597x_init_int_src(bq);

	bq2597x_init_regulation(bq);

	return 0;
}

static ssize_t bq2597x_show_registers(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	struct bq2597x *bq = dev_get_drvdata(dev);
	u8 addr;
	u8 val;
	u8 tmpbuf[300];
	int len;
	int idx = 0;
	int ret;

	idx = snprintf(buf, PAGE_SIZE, "%s:\n", "bq25970");
	for (addr = 0x0; addr <= 0x36; addr++) {
		ret = bq2597x_read_byte(bq, addr, &val);
		if (ret == 0) {
			len = snprintf(tmpbuf, PAGE_SIZE - idx,
					"Reg[%.2X] = 0x%.2x\n", addr, val);
			memcpy(&buf[idx], tmpbuf, len);
			idx += len;
		}
	}

	return idx;
}

static ssize_t bq2597x_store_register(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t count)
{
	/* Stage 1: the registers attribute is read-only. */
	return -EPERM;
}

static DEVICE_ATTR(registers, 0444, bq2597x_show_registers, bq2597x_store_register);

static ssize_t pump_enable_store(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t count)
{
	struct bq2597x *bq = dev_get_drvdata(dev);
	bool enable;
	int ret;

	ret = kstrtobool(buf, &enable);
	if (ret)
		return ret;
	if (enable) {
		ret = bq2597x_pump_start(bq);
		if (ret) {
			bq_err("pump_enable=1 failed: %d\n", ret);
			return ret;
		}
		bq_err("pump_enable=1: pump started\n");
		return count;
	}
	ret = bq2597x_pump_stop(bq, "user", true);
	if (ret) {
		bq_err("pump_enable=0: stop incomplete: %d\n", ret);
		return ret;
	}
	bq_err("pump_enable=0: pump stopped\n");
	return count;
}
static DEVICE_ATTR_WO(pump_enable);

static ssize_t pump_status_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	struct bq2597x *bq = dev_get_drvdata(dev);
	bool active = atomic_read(&bq->pump_active) != 0;
	s64 elapsed = active ? ktime_ms_delta(ktime_get(), bq->pump_start_kt) :
			       bq->pump_elapsed_ms;

	if (elapsed < 0)
		elapsed = 0;
	return sysfs_emit(buf, "armed=%d active=%d elapsed=%lldms reason=%s\n",
			  bq->pump_armed, active, elapsed,
			  bq->pump_stop_reason ? bq->pump_stop_reason : "none");
}
static DEVICE_ATTR_RO(pump_status);

static struct attribute *bq2597x_attributes[] = {
	&dev_attr_registers.attr,
	&dev_attr_pump_enable.attr,
	&dev_attr_pump_status.attr,
	NULL,
};

static const struct attribute_group bq2597x_attr_group = {
	.attrs = bq2597x_attributes,
};

static enum power_supply_property bq2597x_charger_props[] = {
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_CHARGING_ENABLED,
	POWER_SUPPLY_PROP_STATUS,

	POWER_SUPPLY_PROP_TI_BATTERY_PRESENT,
	POWER_SUPPLY_PROP_TI_VBUS_PRESENT,
	POWER_SUPPLY_PROP_TI_BATTERY_VOLTAGE,
	POWER_SUPPLY_PROP_TI_BATTERY_CURRENT,
	POWER_SUPPLY_PROP_TI_BATTERY_TEMPERATURE,
	POWER_SUPPLY_PROP_TI_BUS_VOLTAGE,
	POWER_SUPPLY_PROP_TI_BUS_CURRENT,
	POWER_SUPPLY_PROP_TI_BUS_TEMPERATURE,
	POWER_SUPPLY_PROP_TI_DIE_TEMPERATURE,
	POWER_SUPPLY_PROP_TI_ALARM_STATUS,
	POWER_SUPPLY_PROP_TI_FAULT_STATUS,
	POWER_SUPPLY_PROP_TI_REG_STATUS,
	POWER_SUPPLY_PROP_TI_SET_BUS_PROTECTION_FOR_QC3,
	POWER_SUPPLY_PROP_BQ_CHARGE_DONE,
	POWER_SUPPLY_PROP_HV_CHARGE_ENABLED,
	POWER_SUPPLY_PROP_MODEL_NAME,
};

static void bq2597x_check_alarm_status(struct bq2597x *bq);
static void bq2597x_check_fault_status(struct bq2597x *bq);

/*
 * Resolve the TCPM source psy without hardcoding the tcpc device suffix
 * (e.g. mt6360-tcpc.7.auto vs .7.423.auto). The MT6360 MFD creates the tcpc
 * port as a platform device from the "mediatek,mt6360-tcpc" node, and TCPM
 * names its psy "tcpm-source-psy-<port dev_name>".
 */
static struct power_supply *bq2597x_get_tcpm(void)
{
	struct device_node *np;
	struct platform_device *pdev;
	struct power_supply *psy;
	char name[128];

	np = of_find_compatible_node(NULL, NULL, "mediatek,mt6360-tcpc");
	if (!np)
		return NULL;
	pdev = of_find_device_by_node(np);
	of_node_put(np);
	if (!pdev)
		return NULL;
	snprintf(name, sizeof(name), "tcpm-source-psy-%s", dev_name(&pdev->dev));
	psy = power_supply_get_by_name(name);
	put_device(&pdev->dev);
	return psy;
}

static bool atom_vbus_online(void)
{
	struct power_supply *tcpm = bq2597x_get_tcpm();
	union power_supply_propval val = {0};
	bool on = false;

	if (!tcpm)
		return false;
	if (!power_supply_get_property(tcpm, POWER_SUPPLY_PROP_ONLINE, &val))
		on = val.intval != 0;
	power_supply_put(tcpm);
	return on;
}
static int bq2597x_charger_get_property(struct power_supply *psy,
				enum power_supply_property psp,
				union power_supply_propval *val)
{
	struct bq2597x *bq = power_supply_get_drvdata(psy);

	if (!atom_vbus_online())
		return -ENODATA;
	int result;
	int ret;
	u8 reg_val;

	switch (psp) {
	case POWER_SUPPLY_PROP_CHARGING_ENABLED:
		bq2597x_check_charge_enabled(bq, &bq->charge_enabled);
		val->intval = bq->charge_enabled;
		break;
	case POWER_SUPPLY_PROP_STATUS:
		val->intval = 0;
		break;
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = bq->usb_present;
		break;
	case POWER_SUPPLY_PROP_TI_BATTERY_PRESENT:
		ret = bq2597x_read_byte(bq, BQ2597X_REG_0D, &reg_val);
		if (!ret)
			bq->batt_present  = !!(reg_val & VBAT_INSERT);
		val->intval = bq->batt_present;
		break;
	case POWER_SUPPLY_PROP_TI_VBUS_PRESENT:
		ret = bq2597x_read_byte(bq, BQ2597X_REG_0D, &reg_val);
		if (!ret)
			bq->vbus_present  = !!(reg_val & VBUS_INSERT);
		val->intval = bq->vbus_present;
		break;
	case POWER_SUPPLY_PROP_TI_BATTERY_VOLTAGE:
		ret = bq2597x_get_adc_data(bq, ADC_VBAT, &result);
		if (!ret)
			bq->vbat_volt = result;

		val->intval = bq->vbat_volt;
		break;
	case POWER_SUPPLY_PROP_TI_BATTERY_CURRENT:
		ret = bq2597x_get_adc_data(bq, ADC_IBAT, &result);
		if (!ret)
			bq->ibat_curr = result;

		val->intval = bq->ibat_curr;
		break;
	case POWER_SUPPLY_PROP_TI_BATTERY_TEMPERATURE:
		ret = bq2597x_get_adc_data(bq, ADC_TBAT, &result);
		if (!ret)
			bq->bat_temp = result;

		val->intval = bq->bat_temp;
		break;
	case POWER_SUPPLY_PROP_TI_BUS_VOLTAGE:
		ret = bq2597x_get_adc_data(bq, ADC_VBUS, &result);
		if (!ret)
			bq->vbus_volt = result;

		val->intval = bq->vbus_volt;
		break;
	case POWER_SUPPLY_PROP_TI_BUS_CURRENT:
		ret = bq2597x_get_adc_data(bq, ADC_IBUS, &result);
		if (!ret)
			bq->ibus_curr = result;

		val->intval = bq->ibus_curr;
		break;
	case POWER_SUPPLY_PROP_TI_BUS_TEMPERATURE:
		ret = bq2597x_get_adc_data(bq, ADC_TBUS, &result);
		if (!ret)
			bq->bus_temp = result;

		val->intval = bq->bus_temp;
		break;
	case POWER_SUPPLY_PROP_TI_DIE_TEMPERATURE:
		ret = bq2597x_get_adc_data(bq, ADC_TDIE, &result);
		if (!ret)
			bq->die_temp = result;

		val->intval = bq->die_temp;
		break;
	case POWER_SUPPLY_PROP_TI_ALARM_STATUS:

		bq2597x_check_alarm_status(bq);

		val->intval = ((bq->bat_ovp_alarm << BAT_OVP_ALARM_SHIFT)
			| (bq->bat_ocp_alarm << BAT_OCP_ALARM_SHIFT)
			| (bq->bat_ucp_alarm << BAT_UCP_ALARM_SHIFT)
			| (bq->bus_ovp_alarm << BUS_OVP_ALARM_SHIFT)
			| (bq->bus_ocp_alarm << BUS_OCP_ALARM_SHIFT)
			| (bq->bat_therm_alarm << BAT_THERM_ALARM_SHIFT)
			| (bq->bus_therm_alarm << BUS_THERM_ALARM_SHIFT)
			| (bq->die_therm_alarm << DIE_THERM_ALARM_SHIFT));
		break;

	case POWER_SUPPLY_PROP_TI_FAULT_STATUS:
		bq2597x_check_fault_status(bq);

		val->intval = ((bq->bat_ovp_fault << BAT_OVP_FAULT_SHIFT)
			| (bq->bat_ocp_fault << BAT_OCP_FAULT_SHIFT)
			| (bq->bus_ovp_fault << BUS_OVP_FAULT_SHIFT)
			| (bq->bus_ocp_fault << BUS_OCP_FAULT_SHIFT)
			| (bq->bat_therm_fault << BAT_THERM_FAULT_SHIFT)
			| (bq->bus_therm_fault << BUS_THERM_FAULT_SHIFT)
			| (bq->die_therm_fault << DIE_THERM_FAULT_SHIFT));
		break;

	case POWER_SUPPLY_PROP_TI_REG_STATUS:
		bq2597x_check_reg_status(bq);
		val->intval = (bq->vbat_reg << VBAT_REG_STATUS_SHIFT) |
				(bq->ibat_reg << IBAT_REG_STATUS_SHIFT);
		break;
	case POWER_SUPPLY_PROP_TI_SET_BUS_PROTECTION_FOR_QC3:
		val->intval = 0;
		break;
	case POWER_SUPPLY_PROP_BQ_CHARGE_DONE:
		val->intval = bq_charge_done;
		break;
	case POWER_SUPPLY_PROP_HV_CHARGE_ENABLED:
		val->intval = bq->hv_charge_enable;
		break;
	case POWER_SUPPLY_PROP_MODEL_NAME:
		ret = bq2597x_get_work_mode(bq, &bq->mode);
		if (ret) {
			val->strval = "unknown";
		} else {
			if (bq->mode == BQ25970_ROLE_MASTER)
				val->strval = "bq2597x-master";
			else if (bq->mode == BQ25970_ROLE_SLAVE)
				val->strval = "bq2597x-slave";
			else
				val->strval = "bq2597x-standalone";
		}
		break;
	case POWER_SUPPLY_PROP_TI_CHARGE_MODE:
		val->intval = sc8551_get_charge_mode(bq);
		break;
	default:
		return -EINVAL;

	}

	return 0;
}

static int bq2597x_charger_set_property(struct power_supply *psy,
				       enum power_supply_property prop,
				       const union power_supply_propval *val)
{
	struct bq2597x *bq = power_supply_get_drvdata(psy);
	int ret;

	switch (prop) {
	case POWER_SUPPLY_PROP_CHARGING_ENABLED:
		if (val->intval) {
			bq_err("refusing CHARGING_ENABLED=1: pump start is not supported in stage 1\n");
			return -EPERM;
		}
		ret = bq2597x_force_charge_off(bq);
		bq_info("POWER_SUPPLY_PROP_CHARGING_ENABLED: disable ret=%d\n", ret);
		return ret;
	case POWER_SUPPLY_PROP_PRESENT:
		/* set_present(true) re-runs init_device and rewrites protection regs. */
		bq_err("refusing PRESENT write: register re-init is disabled in stage 1\n");
		return -EPERM;
	case POWER_SUPPLY_PROP_TI_SET_BUS_PROTECTION_FOR_QC3:
		bq_err("refusing bus protection write in stage 1\n");
		return -EPERM;
	case POWER_SUPPLY_PROP_TI_CHARGE_MODE:
		bq_err("refusing charge mode write in stage 1\n");
		return -EPERM;
	case POWER_SUPPLY_PROP_BQ_CHARGE_DONE:
		bq_charge_done = val->intval;
		break;
	case POWER_SUPPLY_PROP_HV_CHARGE_ENABLED:
		bq->hv_charge_enable = val->intval;
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

static int bq2597x_charger_is_writeable(struct power_supply *psy,
				       enum power_supply_property prop)
{
	int ret;

	switch (prop) {
	case POWER_SUPPLY_PROP_CHARGING_ENABLED:
	case POWER_SUPPLY_PROP_TI_SET_BUS_PROTECTION_FOR_QC3:
		ret = 1;
		break;
	default:
		ret = 0;
		break;
	}
	return ret;
}

/* ---------------- Stage 2 controlled charge pump ---------------- */

static void bq2597x_pump_set_active(struct bq2597x *bq, bool active)
{
	atomic_set(&bq->pump_active, active ? 1 : 0);
	atomic_set(&bq2597x_pump_active_state, active ? 1 : 0);
}

static int bq2597x_get_battery_temp(int *temp_mc)
{
	struct power_supply *bat;
	union power_supply_propval val = {0};
	int ret;

	bat = power_supply_get_by_name("battery");
	if (!bat)
		return -ENODEV;
	ret = power_supply_get_property(bat, POWER_SUPPLY_PROP_TEMP, &val);
	power_supply_put(bat);
	if (ret)
		return ret;
	*temp_mc = val.intval;
	return 0;
}

static void bq2597x_pump_snapshot(struct bq2597x *bq, int *vbat, int *vbus,
				  int *ibat, int *ibus, int *temp_mc)
{
	int v;

	*vbat = *vbus = *ibat = *ibus = *temp_mc = -1;
	if (!bq2597x_get_adc_data(bq, ADC_VBAT, &v))
		*vbat = v;
	if (!bq2597x_get_adc_data(bq, ADC_VBUS, &v))
		*vbus = v;
	if (!bq2597x_get_adc_data(bq, ADC_IBAT, &v))
		*ibat = v;
	if (!bq2597x_get_adc_data(bq, ADC_IBUS, &v))
		*ibus = v;
	if (!bq2597x_get_battery_temp(&v))
		*temp_mc = v;
}

/* Called with pump_lock held. Keeps the interlock until CHG_EN=0 is read back. */
static int bq2597x_pump_stop_locked(struct bq2597x *bq, const char *reason)
{
	struct charger_device *chg;
	ktime_t now = ktime_get();
	int ret, ret2;
	int vbat, vbus, ibat, ibus, temp_mc;
	s64 elapsed, stop_ms;

	if (bq->readonly_mode)
		return 0;

	if (!atomic_read(&bq->pump_active)) {
		ret = bq2597x_force_charge_off(bq);
		if (ret)
			bq_err("pump_stop(%s): CHG_EN=0 failed while inactive: %d\n",
			       reason, ret);
		return ret;
	}

	if (!bq->pump_stopping) {
		bq->pump_stopping = true;
		bq->pump_stop_reason = reason;
		elapsed = ktime_ms_delta(now, bq->pump_start_kt);
		bq_err("pump stop begin: reason=%s begin_ms=%lld elapsed=%lldms\n",
		       bq->pump_stop_reason, ktime_to_ms(ktime_get_boottime()),
		       elapsed);
	}

	ret = bq2597x_force_charge_off(bq);
	if (ret) {
		if (ktime_ms_delta(ktime_get(), bq->pump_last_log) >=
		    BQ_PUMP_LOG_INTERVAL_MS) {
			bq->pump_last_log = ktime_get();
			bq_err("pump stop(%s): CHG_EN=0 readback failed: %d; interlock held, retrying\n",
			       bq->pump_stop_reason, ret);
		}
		return ret;
	}

	now = ktime_get();
	elapsed = ktime_ms_delta(now, bq->pump_start_kt);
	stop_ms = ktime_to_ms(ktime_get_boottime());
	bq->pump_elapsed_ms = elapsed;
	bq2597x_pump_snapshot(bq, &vbat, &vbus, &ibat, &ibus, &temp_mc);
	bq->pump_stopping = false;
	bq2597x_pump_set_active(bq, false);
	if (bq->pump_tcpm) {
		power_supply_put(bq->pump_tcpm);
		bq->pump_tcpm = NULL;
	}

	/* MT6360 may be restored only after CHG_EN=0 is confirmed. */
	chg = get_charger_by_name("primary_chg");
	if (!chg) {
		bq_err("pump stopped: reason=%s stop_ms=%lld elapsed=%lldms VBAT=%dmV VBUS=%dmV IBAT=%dmA IBUS=%dmA TEMP=%dmC; primary_chg missing, not restored\n",
		       bq->pump_stop_reason, stop_ms, elapsed, vbat, vbus, ibat,
		       ibus, temp_mc);
		return 0;
	}
	ret2 = charger_dev_enable(chg, true);
	if (ret2) {
		bq_err("pump stopped: reason=%s stop_ms=%lld elapsed=%lldms VBAT=%dmV VBUS=%dmV IBAT=%dmA IBUS=%dmA TEMP=%dmC; restore MT6360 failed: %d, retrying once\n",
		       bq->pump_stop_reason, stop_ms, elapsed, vbat, vbus, ibat,
		       ibus, temp_mc, ret2);
		msleep(20);
		ret2 = charger_dev_enable(chg, true);
		if (ret2)
			bq_err("restore MT6360 retry failed: %d; vendor thread will retry\n",
			       ret2);
	} else {
		bq_err("pump stopped: reason=%s stop_ms=%lld elapsed=%lldms VBAT=%dmV VBUS=%dmV IBAT=%dmA IBUS=%dmA TEMP=%dmC; MT6360 restored\n",
		       bq->pump_stop_reason, stop_ms, elapsed, vbat, vbus, ibat,
		       ibus, temp_mc);
	}
	put_device(&chg->dev);
	return 0;
}

static void bq2597x_pump_monitor_work(struct work_struct *work)
{
	struct bq2597x *bq = container_of(work, struct bq2597x,
					  pump_monitor.work);
	const char *reason = NULL;
	union power_supply_propval val = {0};
	int ret;
	ktime_t now;
	u8 reg0c = 0, fault = 0, flag = 0;
	int vbat = 0, vbus = 0, ibat = 0, ibus = 0, temp_mc = 0;

	if (bq->readonly_mode || !atomic_read(&bq->pump_active))
		return;

	if (bq->pump_stopping) {
		mutex_lock(&bq->pump_lock);
		bq2597x_pump_stop_locked(bq, bq->pump_stop_reason);
		if (atomic_read(&bq->pump_active))
			schedule_delayed_work(&bq->pump_monitor,
				msecs_to_jiffies(BQ_PUMP_MONITOR_MS));
		mutex_unlock(&bq->pump_lock);
		return;
	}

	now = ktime_get();
	if (!reason && bq2597x_read_byte(bq, BQ2597X_REG_0C, &reg0c))
		reason = "i2c_err";
	if (!reason && !(reg0c & BQ2597X_CHG_EN_MASK))
		reason = "chg_en_off";
	if (!reason && (bq2597x_read_byte(bq, BQ2597X_REG_10, &fault) ||
				bq2597x_read_byte(bq, BQ2597X_REG_11, &flag)))
		reason = "i2c_err";
	if (!reason && (fault || flag))
		reason = "fault";
	if (!reason && (bq2597x_get_adc_data(bq, ADC_VBUS, &vbus) ||
				bq2597x_get_adc_data(bq, ADC_VBAT, &vbat) ||
				bq2597x_get_adc_data(bq, ADC_IBUS, &ibus) ||
				bq2597x_get_adc_data(bq, ADC_IBAT, &ibat)))
		reason = "i2c_err";
	if (!reason && bq2597x_get_battery_temp(&temp_mc))
		reason = "temp_err";
	if (!reason && (temp_mc < BQ_PUMP_TEMP_MIN_MC ||
				temp_mc > BQ_PUMP_TEMP_MAX_MC))
		reason = "temp";

	/*
	 * Closed-loop PPS tracking: keep the contract near 2*VBAT+300mV as
	 * the battery charges up. The bus_window trip is skipped for a short
	 * grace period after each adjustment while the source moves, and a
	 * stuck adjustment (source never converges) stops the pump.
	 */
		if (!reason && !ktime_before(now, bq->pump_adjust_until) &&
			    vbus > 4000 && vbat > 2000) {
			int sag = bq->pump_contract_mv - vbus;

			if (sag >= BQ_PUMP_SAG_MIN_MV && sag <= BQ_PUMP_SAG_MAX_MV)
				bq->pump_sag_mv = sag;
		}
	if (!reason && bq->pump_tcpm &&
	    ktime_ms_delta(now, bq->pump_start_kt) >=
				BQ_PUMP_ADJUST_SETTLE_MS &&
	    ktime_after(now, bq->pump_adjust_until) &&
	    (!bq->pump_last_adj ||
	     ktime_ms_delta(now, bq->pump_last_adj) >=
				BQ_PUMP_ADJUST_INTERVAL_MS)) {
			int desired = 2 * vbat + BQ_PUMP_VBUS_WIN_TARGET_MV +
					BQ_PUMP_LOOP_MARGIN_MV + bq->pump_sag_mv;

		desired = (desired / 20) * 20;

		/*
		 * The first VBAT samples after the MT6360 -> pump handoff can be
		 * low outliers; require two consistent reads and clamp the step
		 * so one bad sample cannot yank the contract.
		 */
		if (!bq->pump_have_vbat ||
		    abs(vbat - bq->pump_prev_vbat) > BQ_PUMP_VBAT_AGREE_MV) {
			bq->pump_prev_vbat = vbat;
			bq->pump_have_vbat = true;
			desired = 0;
		} else {
			int max_step = bq->pump_adj_count ? BQ_PUMP_ADJUST_STEP_MV :
						 BQ_PUMP_ADJUST_FIRST_STEP_MV;
			if (desired < bq->pump_contract_mv - max_step)
				desired = bq->pump_contract_mv - max_step;
			if (desired > bq->pump_contract_mv + max_step)
				desired = bq->pump_contract_mv + max_step;
		}
		if (desired > 0 && abs(desired - bq->pump_contract_mv) >= 20) {
			val.intval = desired * 1000;
			ret = power_supply_set_property(bq->pump_tcpm,
					POWER_SUPPLY_PROP_VOLTAGE_NOW, &val);
			if (ret) {
				reason = "tcpm_lost";
			} else {
				bq_err("pump monitor: PPS adjusted %d -> %dmV (VBAT=%dmV)\n",
				       bq->pump_contract_mv, desired, vbat);
				bq->pump_contract_mv = desired;
				bq->pump_adjust_until =
					ktime_add_ms(now, BQ_PUMP_ADJUST_GRACE_MS);
				bq->pump_adj_count++;
					bq->pump_last_adj = now;
			}
		}
	}

	if (!reason && vbus > BQ_PUMP_VBUS_STOP_MAX_MV)
		reason = "bus_ovp";
	if (!reason && (ktime_before(now, bq->pump_adjust_until) ||
			ktime_ms_delta(now, bq->pump_start_kt) <
			BQ_PUMP_START_GRACE_MS)) {
		/*
		 * Grace: the source is moving to the adjusted level, and the
		 * first VBAT samples after the handoff bounce; skip the window
		 * comparison during this transient. bus_ovp/OC/temperature
		 * checks above still apply.
		 */
	} else if (!reason && (vbus < 2 * vbat + BQ_PUMP_VBUS_STOP_LOW_MV ||
			      vbus > 2 * vbat + BQ_PUMP_VBUS_STOP_HIGH_MV)) {
		reason = "bus_window";
	}
	if (!reason && ibus > BQ_PUMP_IBUS_MAX_MA)
		reason = "ibus_ocp";
	if (!reason && ibat > BQ_PUMP_IBAT_MAX_MA)
		reason = "ibat_ocp";

	if (!reason && bq->pump_adj_count >= BQ_PUMP_ADJUST_MAX_TRIES)
		reason = "adjust_stuck";
	if (!reason) {
		bq->pump_adj_count = 0;
		if (!bq->pump_logged ||
		    ktime_ms_delta(now, bq->pump_last_log) >=
				BQ_PUMP_LOG_INTERVAL_MS) {
			bq->pump_logged = true;
			bq->pump_last_log = now;
			bq_err("pump monitor: CHG_EN=1 VBAT=%dmV VBUS=%dmV IBAT=%dmA IBUS=%dmA TEMP=%dmC elapsed=%lldms\n",
			       vbat, vbus, ibat, ibus, temp_mc,
			       ktime_ms_delta(now, bq->pump_start_kt));
		}
		schedule_delayed_work(&bq->pump_monitor,
				      msecs_to_jiffies(BQ_PUMP_MONITOR_MS));
		return;
	}

	bq_err("pump monitor: stop triggered: reason=%s VBAT=%dmV VBUS=%dmV IBAT=%dmA IBUS=%dmA TEMP=%dmC CHG_EN_REG=0x%02X FAULT=0x%02X FLAG=0x%02X\n",
	       reason, vbat, vbus, ibat, ibus, temp_mc, reg0c, fault, flag);
	mutex_lock(&bq->pump_lock);
	bq2597x_pump_stop_locked(bq, reason);
	if (atomic_read(&bq->pump_active))
		schedule_delayed_work(&bq->pump_monitor,
				      msecs_to_jiffies(BQ_PUMP_MONITOR_MS));
	mutex_unlock(&bq->pump_lock);
}

static int bq2597x_pump_stop(struct bq2597x *bq, const char *reason,
			     bool allow_retry)
{
	int ret;

	if (bq->readonly_mode)
		return 0;

	/* Cancel outside pump_lock: the monitor itself takes pump_lock to stop. */
	cancel_delayed_work_sync(&bq->pump_monitor);
	mutex_lock(&bq->pump_lock);
	ret = bq2597x_pump_stop_locked(bq, reason);
	if (ret && allow_retry && atomic_read(&bq->pump_active))
		schedule_delayed_work(&bq->pump_monitor,
				      msecs_to_jiffies(BQ_PUMP_MONITOR_MS));
	mutex_unlock(&bq->pump_lock);
	return ret;
}

static int bq2597x_pump_start(struct bq2597x *bq)
{
	struct power_supply *tcpm;
	struct charger_device *chg;
	union power_supply_propval val = {0};
	ktime_t now;
	u8 reg0c = 0, fault = 0, flag = 0;
	int vbat, vbus, ibat, ibus, temp_mc, contract_mv, diff;
	int ret;

	if (bq->readonly_mode || !bq->pump_armed) {
		bq_err("pump_start: not armed (readonly=%d armed=%d)\n",
		       bq->readonly_mode, bq->pump_armed);
		return -EPERM;
	}

	mutex_lock(&bq->pump_lock);
	if (atomic_read(&bq->pump_active)) {
		bq_err("pump_start: pump already active\n");
		ret = -EBUSY;
		goto out;
	}
	if (!bq->resume_completed) {
		bq_err("pump_start: device is suspended\n");
		ret = -EBUSY;
		goto out;
	}

	/* b) TCPM PPS contract: ONLINE must be 2 (PPS active). */
	tcpm = bq2597x_get_tcpm();
	if (!tcpm) {
		bq_err("pump_start: TCPM power supply not found\n");
		ret = -ENODEV;
		goto out;
	}
	ret = power_supply_get_property(tcpm, POWER_SUPPLY_PROP_ONLINE, &val);
	if (ret) {
		power_supply_put(tcpm);
		bq_err("pump_start: cannot read TCPM ONLINE: %d\n", ret);
		ret = -ENODEV;
		goto out;
	}
	if (val.intval != 2) {
		bq_err("pump_start: TCPM ONLINE=%d, PPS active (2) required\n",
		       val.intval);
		power_supply_put(tcpm);
		ret = -EAGAIN;
		goto out;
	}
	val.intval = 0;
	ret = power_supply_get_property(tcpm, POWER_SUPPLY_PROP_VOLTAGE_NOW,
					&val);
	power_supply_put(tcpm);
	if (ret) {
		bq_err("pump_start: cannot read TCPM VOLTAGE_NOW: %d\n", ret);
		ret = -ENODEV;
		goto out;
	}
	if (val.intval <= 0) {
		bq_err("pump_start: invalid TCPM VOLTAGE_NOW=%d\n", val.intval);
		ret = -ERANGE;
		goto out;
	}
	contract_mv = val.intval / 1000;

	/* c) BQ ADC, same scaled values as the ti_* power_supply properties. */
	ret = bq2597x_get_adc_data(bq, ADC_VBAT, &vbat);
	if (ret) {
		bq_err("pump_start: VBAT ADC read failed: %d\n", ret);
		goto out;
	}
	ret = bq2597x_get_adc_data(bq, ADC_VBUS, &vbus);
	if (ret) {
		bq_err("pump_start: VBUS ADC read failed: %d\n", ret);
		goto out;
	}
	ret = bq2597x_get_adc_data(bq, ADC_IBAT, &ibat);
	if (ret) {
		bq_err("pump_start: IBAT ADC read failed: %d\n", ret);
		goto out;
	}
	ret = bq2597x_get_adc_data(bq, ADC_IBUS, &ibus);
	if (ret) {
		bq_err("pump_start: IBUS ADC read failed: %d\n", ret);
		goto out;
	}
	if (vbat < BQ_PUMP_VBAT_MIN_MV || vbat > BQ_PUMP_VBAT_MAX_MV) {
		bq_err("pump_start: VBAT=%dmV outside [%d,%d]mV\n", vbat,
		       BQ_PUMP_VBAT_MIN_MV, BQ_PUMP_VBAT_MAX_MV);
		ret = -ERANGE;
		goto out;
	}
	if (vbus > BQ_PUMP_VBUS_START_MAX_MV ||
	    vbus < 2 * vbat + BQ_PUMP_VBUS_WIN_LOW_MV - BQ_PUMP_VBUS_WIN_TOL_MV ||
	    vbus > 2 * vbat + BQ_PUMP_VBUS_WIN_HIGH_MV + BQ_PUMP_VBUS_WIN_TOL_MV) {
		bq_err("pump_start: VBUS=%dmV outside [%d,%d]mV (VBAT=%dmV, %d mV tolerance)\n",
		       vbus, 2 * vbat + BQ_PUMP_VBUS_WIN_LOW_MV,
		       2 * vbat + BQ_PUMP_VBUS_WIN_HIGH_MV, vbat,
		       BQ_PUMP_VBUS_WIN_TOL_MV);
		ret = -ERANGE;
		goto out;
	}
	diff = vbus - contract_mv;
	if (diff > BQ_PUMP_VBUS_CONTRACT_TOL_MV ||
	    diff < -BQ_PUMP_VBUS_CONTRACT_TOL_MV) {
		bq_err("pump_start: VBUS=%dmV differs from TCPM contract=%dmV by >%dmV\n",
		       vbus, contract_mv, BQ_PUMP_VBUS_CONTRACT_TOL_MV);
		ret = -ERANGE;
		goto out;
	}
	/* d) Main battery temperature (milli-degC). */
	ret = bq2597x_get_battery_temp(&temp_mc);
	if (ret) {
		bq_err("pump_start: battery TEMP unavailable: %d\n", ret);
		goto out;
	}
	if (temp_mc < BQ_PUMP_TEMP_MIN_MC || temp_mc > BQ_PUMP_TEMP_MAX_MC) {
		bq_err("pump_start: battery TEMP=%dmC outside [%d,%d]mC\n", temp_mc,
		       BQ_PUMP_TEMP_MIN_MC, BQ_PUMP_TEMP_MAX_MC);
		ret = -ERANGE;
		goto out;
	}

	/* e) Raw BQ fault registers and CHG_EN must both be clear. */
	ret = bq2597x_read_byte(bq, BQ2597X_REG_0C, &reg0c);
	if (ret)
		goto out;
	if (reg0c & BQ2597X_CHG_EN_MASK) {
		bq_err("pump_start: CHG_EN already 1 (REG0C=0x%02X)\n", reg0c);
		ret = -EBUSY;
		goto out;
	}
	ret = bq2597x_read_byte(bq, BQ2597X_REG_10, &fault);
	if (ret)
		goto out;
	ret = bq2597x_read_byte(bq, BQ2597X_REG_11, &flag);
	if (ret)
		goto out;
	if (fault || flag) {
		bq_err("pump_start: fault present FAULT=0x%02X FAULT_FLAG=0x%02X\n",
		       fault, flag);
		ret = -EIO;
		goto out;
	}

	/* f) Take the interlock, then disable MT6360 and settle. */
	bq2597x_pump_set_active(bq, true);
	bq->pump_tcpm = bq2597x_get_tcpm();
	if (!bq->pump_tcpm) {
			bq_err("pump_start: TCPM disappeared before enable\n");
			bq2597x_pump_stop_locked(bq, "tcpm_lost");
			if (atomic_read(&bq->pump_active))
				schedule_delayed_work(&bq->pump_monitor,
					msecs_to_jiffies(BQ_PUMP_MONITOR_MS));
			ret = -ENODEV;
			goto out;
		}
		bq->pump_contract_mv = contract_mv;
		bq->pump_adj_count = 0;
		bq->pump_adjust_until = 0;
		bq->pump_last_adj = 0;
			bq->pump_prev_vbat = 0;
			bq->pump_have_vbat = false;
			bq->pump_sag_mv = 100;
	chg = get_charger_by_name("primary_chg");
	if (!chg) {
		bq_err("pump_start: primary_chg not found\n");
		bq2597x_pump_set_active(bq, false);
		ret = -ENODEV;
		goto out;
	}
	ret = charger_dev_enable(chg, false);
	if (ret) {
		bq_err("pump_start: disable MT6360 failed: %d\n", ret);
		bq2597x_pump_set_active(bq, false);
		put_device(&chg->dev);
		goto out;
	}
	put_device(&chg->dev);
	msleep(20);
	reg0c = 0;
	ret = bq2597x_read_byte(bq, BQ2597X_REG_0C, &reg0c);
	if (ret || (reg0c & BQ2597X_CHG_EN_MASK)) {
		if (!ret)
			ret = -EIO;
		bq_err("pump_start: CHG_EN=0 not confirmed after MT6360 off: REG0C=0x%02X ret=%d\n",
		       reg0c, ret);
		goto rollback;
	}

	/* g) Enable CHG_EN and verify bit7 before arming the monitor. */
	ret = bq2597x_enable_charge(bq, true);
	if (ret) {
		bq_err("pump_start: CHG_EN=1 write failed: %d\n", ret);
		goto rollback;
	}
	reg0c = 0;
	ret = bq2597x_read_byte(bq, BQ2597X_REG_0C, &reg0c);
	if (ret || !(reg0c & BQ2597X_CHG_EN_MASK)) {
		if (!ret)
			ret = -EIO;
		bq_err("pump_start: CHG_EN=1 readback failed: REG0C=0x%02X ret=%d\n",
		       reg0c, ret);
		goto rollback;
	}

	now = ktime_get();
	bq->pump_start_kt = now;
	bq->pump_deadline = ktime_add_ms(now, BQ_PUMP_TIMEOUT_MS);
	bq->pump_elapsed_ms = 0;
	bq->pump_logged = false;
	bq->pump_last_log = now;
	bq->pump_stopping = false;
	bq->pump_stop_reason = "running";
	schedule_delayed_work(&bq->pump_monitor,
			      msecs_to_jiffies(BQ_PUMP_MONITOR_MS));
	bq_err("pump started: start_ms=%lld contract=%dmV VBAT=%dmV VBUS=%dmV IBAT=%dmA IBUS=%dmA TEMP=%dmC timeout=%dms\n",
	       ktime_to_ms(ktime_get_boottime()), contract_mv, vbat, vbus,
	       ibat, ibus, temp_mc, BQ_PUMP_TIMEOUT_MS);
	ret = 0;
	goto out;

rollback:
	{
		int err = ret;

		bq_err("pump_start: rolling back after error %d\n", err);
		bq2597x_pump_stop_locked(bq, "enable_failed");
		if (atomic_read(&bq->pump_active))
			schedule_delayed_work(&bq->pump_monitor,
				msecs_to_jiffies(BQ_PUMP_MONITOR_MS));
		ret = err;
	}
out:
	mutex_unlock(&bq->pump_lock);
	return ret;
}


static int bq2597x_psy_register(struct bq2597x *bq)
{
	bq->psy_cfg.drv_data = bq;
	bq->psy_cfg.fwnode = dev_fwnode(bq->dev);

	if (bq->mode == BQ25970_ROLE_MASTER)
		bq->psy_desc.name = "bq2597x-master";
	else if (bq->mode == BQ25970_ROLE_SLAVE)
		bq->psy_desc.name = "bq2597x-slave";
	else
		bq->psy_desc.name = "bq2597x-standalone";

	bq->psy_desc.type = POWER_SUPPLY_TYPE_MAINS;
	bq->psy_desc.properties = bq2597x_charger_props;
	bq->psy_desc.num_properties = ARRAY_SIZE(bq2597x_charger_props);
	bq->psy_desc.get_property = bq2597x_charger_get_property;
	bq->psy_desc.set_property = bq2597x_charger_set_property;
	bq->psy_desc.property_is_writeable = bq2597x_charger_is_writeable;


	bq->fc2_psy = power_supply_register(bq->dev,
			&bq->psy_desc, &bq->psy_cfg);
	if (IS_ERR(bq->fc2_psy)) {
		bq_err("failed to register fc2_psy:%d\n",
				PTR_ERR(bq->fc2_psy));
		return PTR_ERR(bq->fc2_psy);
	}

	bq_info("%s power supply register successfully\n", bq->psy_desc.name);

	return 0;
}

static void bq2597x_dump_reg(struct bq2597x *bq)
{

	int ret;
	u8 val;
	u8 addr;

	for (addr = 0x00; addr <= 0x2B; addr++) {
		ret = bq2597x_read_byte(bq, addr, &val);
		if (!ret)
			bq_err("Reg[%02X] = 0x%02X\n", addr, val);
	}

}

static void bq2597x_dump_important_regs(struct bq2597x *bq)
{

	int ret;
	u8 val;

	ret = bq2597x_read_byte(bq, BQ2597X_REG_0A, &val);
	if (!ret)
		bq_err("dump converter state Reg [%02X] = 0x%02X\n",
				BQ2597X_REG_0A, val);

	ret = bq2597x_read_byte(bq, BQ2597X_REG_0D, &val);
	if (!ret)
		bq_err("dump int stat Reg[%02X] = 0x%02X\n",
				BQ2597X_REG_0D, val);

	ret = bq2597x_read_byte(bq, BQ2597X_REG_0E, &val);
	if (!ret)
		bq_err("dump int flag Reg[%02X] = 0x%02X\n",
				BQ2597X_REG_0E, val);

	ret = bq2597x_read_byte(bq, BQ2597X_REG_10, &val);
	if (!ret)
		bq_err("dump fault stat Reg[%02X] = 0x%02X\n",
				BQ2597X_REG_10, val);

	ret = bq2597x_read_byte(bq, BQ2597X_REG_11, &val);
	if (!ret)
		bq_err("dump fault flag Reg[%02X] = 0x%02X\n",
				BQ2597X_REG_11, val);

	ret = bq2597x_read_byte(bq, BQ2597X_REG_2D, &val);
	if (!ret)
		bq_err("dump regulation flag Reg[%02X] = 0x%02X\n",
				BQ2597X_REG_2D, val);
}

static void bq2597x_check_alarm_status(struct bq2597x *bq)
{
	int ret;
	u8 flag = 0;
	u8 stat = 0;

	mutex_lock(&bq->data_lock);

	ret = bq2597x_read_byte(bq, BQ2597X_REG_08, &flag);
	if (!ret && (flag & BQ2597X_IBUS_UCP_FALL_FLAG_MASK))
		bq_info("UCP_FLAG =0x%02X\n",
			!!(flag & BQ2597X_IBUS_UCP_FALL_FLAG_MASK));

	ret = bq2597x_read_byte(bq, BQ2597X_REG_2D, &flag);
	if (!ret && (flag & BQ2597X_VDROP_OVP_FLAG_MASK))
		bq_info("VDROP_OVP_FLAG =0x%02X\n",
			!!(flag & BQ2597X_VDROP_OVP_FLAG_MASK));

	/*read to clear alarm flag*/
	ret = bq2597x_read_byte(bq, BQ2597X_REG_0E, &flag);
	if (!ret && flag)
		bq_info("INT_FLAG =0x%02X\n", flag);

	ret = bq2597x_read_byte(bq, BQ2597X_REG_0D, &stat);
	if (!ret && stat != bq->prev_alarm) {
		bq_info("INT_STAT = 0X%02x\n", stat);
		bq->prev_alarm = stat;
		bq->bat_ovp_alarm = !!(stat & BAT_OVP_ALARM);
		bq->bat_ocp_alarm = !!(stat & BAT_OCP_ALARM);
		bq->bus_ovp_alarm = !!(stat & BUS_OVP_ALARM);
		bq->bus_ocp_alarm = !!(stat & BUS_OCP_ALARM);
		bq->batt_present  = !!(stat & VBAT_INSERT);
		bq->vbus_present  = !!(stat & VBUS_INSERT);
		bq->bat_ucp_alarm = !!(stat & BAT_UCP_ALARM);
	}


	ret = bq2597x_read_byte(bq, BQ2597X_REG_08, &stat);
	if (!ret && (stat & 0x50))
		bq_err("Reg[08]BUS_UCPOVP = 0x%02X\n", stat);

	ret = bq2597x_read_byte(bq, BQ2597X_REG_0A, &stat);
	if (!ret && (stat & 0x02))
		bq_err("Reg[0A]CONV_OCP = 0x%02X\n", stat);

	mutex_unlock(&bq->data_lock);
}

static void bq2597x_check_fault_status(struct bq2597x *bq)
{
	int ret;
	u8 flag = 0;
	u8 stat = 0;
	bool changed = false;

	mutex_lock(&bq->data_lock);

	ret = bq2597x_read_byte(bq, BQ2597X_REG_10, &stat);
	if (!ret && stat)
		bq_err("FAULT_STAT = 0x%02X\n", stat);

	ret = bq2597x_read_byte(bq, BQ2597X_REG_11, &flag);
	if (!ret && flag)
		bq_err("FAULT_FLAG = 0x%02X\n", flag);

	if (!ret && flag != bq->prev_fault) {
		changed = true;
		bq->prev_fault = flag;
		bq->bat_ovp_fault = !!(flag & BAT_OVP_FAULT);
		bq->bat_ocp_fault = !!(flag & BAT_OCP_FAULT);
		bq->bus_ovp_fault = !!(flag & BUS_OVP_FAULT);
		bq->bus_ocp_fault = !!(flag & BUS_OCP_FAULT);
		bq->bat_therm_fault = !!(flag & TS_BAT_FAULT);
		bq->bus_therm_fault = !!(flag & TS_BUS_FAULT);

		bq->bat_therm_alarm = !!(flag & TBUS_TBAT_ALARM);
		bq->bus_therm_alarm = !!(flag & TBUS_TBAT_ALARM);
	}

	mutex_unlock(&bq->data_lock);
}


/*
 * interrupt does nothing, just info event chagne, other module could get info
 * through power supply interface
 */
static irqreturn_t bq2597x_charger_interrupt(int irq, void *dev_id)
{
	struct bq2597x *bq = dev_id;

	bq_info("INT OCCURED\n");
#if 0
	mutex_lock(&bq->irq_complete);
	bq->irq_waiting = true;
	if (!bq->resume_completed) {
		dev_dbg(bq->dev, "IRQ triggered before device-resume\n");
		if (!bq->irq_disabled) {
			disable_irq_nosync(irq);
			bq->irq_disabled = true;
		}
		mutex_unlock(&bq->irq_complete);
		return IRQ_HANDLED;
	}
	bq->irq_waiting = false;
#if 0
	/* TODO */
	bq2597x_check_alarm_status(bq);
	bq2597x_check_fault_status(bq);
#endif

#if 0
	bq2597x_dump_reg(bq);
#endif
	mutex_unlock(&bq->irq_complete);
#endif
	mutex_lock(&bq->irq_complete);
	/* dump some impoartant registers and alarm fault status for debug */
	bq2597x_dump_important_regs(bq);
	bq2597x_check_alarm_status(bq);
	bq2597x_check_fault_status(bq);
	mutex_unlock(&bq->irq_complete);

	/* power_supply_changed(bq->fc2_psy); */

	return IRQ_HANDLED;
}


static void determine_initial_status(struct bq2597x *bq)
{
	if (bq->client->irq)
		bq2597x_charger_interrupt(bq->client->irq, bq);
}

static int show_registers(struct seq_file *m, void *data)
{
	struct bq2597x *bq = m->private;
	u8 addr;
	int ret;
	u8 val;

	for (addr = 0x0; addr <= 0x36; addr++) {
		ret = bq2597x_read_byte(bq, addr, &val);
		if (!ret)
			seq_printf(m, "Reg[%02X] = 0x%02X\n", addr, val);
	}
	return 0;
}


static int reg_debugfs_open(struct inode *inode, struct file *file)
{
	struct bq2597x *bq = inode->i_private;

	return single_open(file, show_registers, bq);
}


static const struct file_operations reg_debugfs_ops = {
	.open		= reg_debugfs_open,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= single_release,
};

static void create_debugfs_entry(struct bq2597x *bq)
{
	if (bq->mode == BQ25970_ROLE_MASTER)
		bq->debug_root = debugfs_create_dir("bq2597x-master", NULL);
	else if (bq->mode == BQ25970_ROLE_SLAVE)
		bq->debug_root = debugfs_create_dir("bq2597x-slave", NULL);
	else
		bq->debug_root = debugfs_create_dir("bq2597x-standalone", NULL);

	if (IS_ERR_OR_NULL(bq->debug_root)) {
		bq->debug_root = NULL;
		bq_err("debugfs unavailable, skip debugfs entries\n");
		return;
	}

	debugfs_create_file("registers",
				S_IFREG | S_IRUGO,
				bq->debug_root, bq, &reg_debugfs_ops);
}

static struct of_device_id bq2597x_charger_match_table[] = {
	{
		.compatible = "ti,bq2597x-standalone",
		.data = &bq2597x_mode_data[BQ25970_STDALONE],
	},
	{
		.compatible = "ti,bq2597x-master",
		.data = &bq2597x_mode_data[BQ25970_MASTER],
	},

	{
		.compatible = "ti,bq2597x-slave",
		.data = &bq2597x_mode_data[BQ25970_SLAVE],
	},
	{},
};
//MODULE_DEVICE_TABLE(of, bq2597x_charger_match_table);


static int bq2597x_charger_probe(struct i2c_client *client)
{
	struct bq2597x *bq;
	const struct of_device_id *match;
	struct device_node *node = client->dev.of_node;
	int ret;

	bq = devm_kzalloc(&client->dev, sizeof(struct bq2597x), GFP_KERNEL);
	if (!bq)
		return -ENOMEM;

	bq->dev = &client->dev;

	bq->client = client;
	i2c_set_clientdata(client, bq);

	mutex_init(&bq->i2c_rw_lock);
	mutex_init(&bq->data_lock);
	mutex_init(&bq->charging_disable_lock);
	mutex_init(&bq->irq_complete);
	mutex_init(&bq->pump_lock);
	atomic_set(&bq->pump_active, 0);
	atomic_set(&bq2597x_pump_active_state, 0);
	bq->pump_armed = false;
	bq->pump_stopping = false;
	bq->pump_stop_reason = "none";
	bq->pump_elapsed_ms = 0;
	bq->pump_tcpm = NULL;
	bq->pump_contract_mv = 0;
	bq->pump_adj_count = 0;
	bq->pump_adjust_until = 0;
	bq->pump_last_adj = 0;
	INIT_DELAYED_WORK(&bq->pump_monitor, bq2597x_pump_monitor_work);

	bq->resume_completed = true;
	bq->irq_waiting = false;
	bq->hv_charge_enable = 1;

	ret = bq2597x_detect_device(bq);
	if (ret) {
		bq_err("No bq2597x device found!\n");
		return -ENODEV;
	}

	match = of_match_node(bq2597x_charger_match_table, node);
	if (match == NULL) {
		bq_err("device tree match not found!\n");
		return -ENODEV;
	}

	bq2597x_get_work_mode(bq, &bq->mode);

	if (bq->mode !=  *(int *)match->data) {
		bq_err("device operation mode mismatch with dts configuration\n");
		return -EINVAL;
	}

	ret = bq2597x_parse_dt(bq, &client->dev);
	if (ret)
		return -EIO;

	if (!bq->readonly_mode) {
		ret = bq2597x_force_charge_off(bq);
		if (ret) {
			bq_err("Failed to force CHG_EN=0 before init: %d\n", ret);
			return ret;
		}
		ret = bq2597x_init_device(bq);
		if (ret) {
			bq_err("Failed to init device\n");
			bq2597x_force_charge_off(bq);
			return ret;
		}
		/* Stage 1: probe must never leave the pump enabled. */
		ret = bq2597x_force_charge_off(bq);
		if (ret) {
			bq_err("CHG_EN readback is not 0 after init: %d\n", ret);
			return ret;
		}
	}
	determine_initial_status(bq);

	ret = bq2597x_psy_register(bq);
	if (ret)
		return ret;

	/*
	 * Stage 1: no IRQ registration. The DTS has no pinctrl for the IRQ pin
	 * and ADC_DONE/alarm interrupt storms are unverified; status is read
	 * through registers/ADC only.
	 */

	if (!bq->readonly_mode) {
		device_init_wakeup(bq->dev, 1);
		create_debugfs_entry(bq);

		ret = sysfs_create_group(&bq->dev->kobj, &bq2597x_attr_group);
		if (ret) {
			bq_err("failed to register sysfs. err: %d\n", ret);
			goto err_1;
		}
	}

	/* determine_initial_status(bq); */
	if (!bq->readonly_mode)
		bq->pump_armed = true;

	bq_info("bq2597x probe successfully, Part Num:%d\n!",
				bq->part_no);

	return 0;

err_1:
	power_supply_unregister(bq->fc2_psy);
	return ret;
}


static inline bool is_device_suspended(struct bq2597x *bq)
{
	return !bq->resume_completed;
}

static int bq2597x_suspend(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct bq2597x *bq = i2c_get_clientdata(client);
	int ret;

	if (bq->readonly_mode)
		return 0;

	ret = bq2597x_pump_stop(bq, "suspend", false);
	if (ret)
		bq_err("Failed to force CHG_EN=0 on suspend: %d\n", ret);

	mutex_lock(&bq->irq_complete);
	bq->resume_completed = false;
	mutex_unlock(&bq->irq_complete);
	bq2597x_enable_adc(bq, false);
	bq_err("Suspend successfully!");

	return 0;
}

static int bq2597x_suspend_noirq(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct bq2597x *bq = i2c_get_clientdata(client);

	if (bq->irq_waiting) {
		pr_err_ratelimited("Aborting suspend, an interrupt was detected while suspending\n");
		return -EBUSY;
	}
	return 0;
}

static int bq2597x_resume(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct bq2597x *bq = i2c_get_clientdata(client);

	if (bq->readonly_mode)
		return 0;

	mutex_lock(&bq->irq_complete);
	bq->resume_completed = true;
	if (bq->irq_waiting) {
		bq->irq_disabled = false;
		enable_irq(client->irq);
		mutex_unlock(&bq->irq_complete);
		//bq2597x_charger_interrupt(client->irq, bq);
	} else {
		mutex_unlock(&bq->irq_complete);
	}

	bq2597x_enable_adc(bq, true);
	/* Resume never restarts the pump; only finish a failed stop retry. */
	if (atomic_read(&bq->pump_active) && bq->pump_stopping)
		schedule_delayed_work(&bq->pump_monitor,
				      msecs_to_jiffies(BQ_PUMP_MONITOR_MS));

	power_supply_changed(bq->fc2_psy);
	bq_err("Resume successfully!");

	return 0;
}
static void bq2597x_charger_remove(struct i2c_client *client)
{
	struct bq2597x *bq = i2c_get_clientdata(client);
	int ret;

	if (!bq->readonly_mode) {
		bq->pump_armed = false;
		ret = bq2597x_pump_stop(bq, "remove", false);
		if (ret)
			bq_err("Failed to force CHG_EN=0 on remove: %d\n", ret);
		/* No work may be pending when devm memory is released. */
		cancel_delayed_work_sync(&bq->pump_monitor);
	}

	bq2597x_enable_adc(bq, false);

	power_supply_unregister(bq->fc2_psy);

	mutex_destroy(&bq->charging_disable_lock);
	mutex_destroy(&bq->data_lock);
	mutex_destroy(&bq->i2c_rw_lock);
	mutex_destroy(&bq->irq_complete);
	mutex_destroy(&bq->pump_lock);

	debugfs_remove_recursive(bq->debug_root);

	sysfs_remove_group(&bq->dev->kobj, &bq2597x_attr_group);
}


static void bq2597x_charger_shutdown(struct i2c_client *client)
{
	struct bq2597x *bq = i2c_get_clientdata(client);

	if (!bq->readonly_mode) {
		int ret = bq2597x_pump_stop(bq, "shutdown", false);

		if (ret)
			bq_err("Failed to force CHG_EN=0 on shutdown: %d\n", ret);
		bq->pump_armed = false;
	}

	bq2597x_enable_adc(bq, false);
}

static const struct dev_pm_ops bq2597x_pm_ops = {
	.resume		= bq2597x_resume,
	.suspend_noirq = bq2597x_suspend_noirq,
	.suspend	= bq2597x_suspend,
};

static const struct i2c_device_id bq2597x_charger_id[] = {
	{"bq2597x-standalone", BQ25970_ROLE_STDALONE},
	{"bq2597x-master", BQ25970_ROLE_MASTER},
	{"bq2597x-slave", BQ25970_ROLE_SLAVE},
	{},
};

static struct i2c_driver bq2597x_charger_driver = {
	.driver		= {
		.name	= "bq2597x_charger",
		.of_match_table = bq2597x_charger_match_table,
		.pm	= &bq2597x_pm_ops,
	},
	.id_table	= bq2597x_charger_id,

	.probe		= bq2597x_charger_probe,
	.remove		= bq2597x_charger_remove,
	.shutdown	= bq2597x_charger_shutdown,
};

module_i2c_driver(bq2597x_charger_driver);

MODULE_DESCRIPTION("TI BQ2597x Charger Driver");
MODULE_LICENSE("GPL v2");
MODULE_AUTHOR("Texas Instruments");
