/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Compile-only bridge for the one remaining legacy of_get_named_gpio() caller
 * in the WMT platform code. The declaration deliberately has no fake stub:
 * runtime/link work must migrate that caller to GPIO descriptors.
 */
#ifndef STAGE15_OF_GPIO_H
#define STAGE15_OF_GPIO_H

#include <linux/of.h>

int of_get_named_gpio(struct device_node *np, const char *propname, int index);

#endif /* STAGE15_OF_GPIO_H */
