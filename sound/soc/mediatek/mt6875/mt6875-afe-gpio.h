/* SPDX-License-Identifier: GPL-2.0 */
/*
 * mt6875-afe-gpio.h  --  Mediatek 6875 afe gpio ctrl definition
 *
 * Copyright (c) 2020 MediaTek Inc.
 * Author: Shane Chien <shane.chien@mediatek.com>
 */

#ifndef _MT6875_AFE_GPIO_H_
#define _MT6875_AFE_GPIO_H_

struct device;

int mt6875_afe_gpio_init(struct device *dev);

int mt6875_afe_gpio_request(struct device *dev, bool enable,
			    int dai, int uplink);

#endif
