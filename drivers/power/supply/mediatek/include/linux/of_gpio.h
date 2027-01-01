/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Compile-only bridge for the MTK/Xiaomi charger_bomb port on Linux 7.3.
 *
 * 7.3 removed <linux/of_gpio.h> together with the legacy integer GPIO
 * lookup helper. The vendor xmusb350 driver still includes this header and
 * asks for raw line numbers via of_get_named_gpio(); it also calls
 * devm_gpio_request()/devm_gpio_free(), which are provided by
 * drivers/power/supply/mediatek/charger_bomb/charger_bomb_compat.c.
 *
 * No device tree node exists for this driver yet, so the lookup is never
 * reached. P2 migrates xmusb350 to GPIO descriptors before a node is added.
 */
#ifndef __LINUX_OF_GPIO_H
#define __LINUX_OF_GPIO_H

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/gpio.h>
#include <linux/of.h>
#include <linux/types.h>

static inline int of_get_named_gpio(struct device_node *np,
				     const char *propname, int index)
{
	return -ENOENT;
}

int devm_gpio_request(struct device *dev, unsigned gpio, const char *label);
void devm_gpio_free(struct device *dev, unsigned gpio);

#endif /* __LINUX_OF_GPIO_H */
