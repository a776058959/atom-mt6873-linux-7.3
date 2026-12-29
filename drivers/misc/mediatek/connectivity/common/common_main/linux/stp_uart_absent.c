// SPDX-License-Identifier: GPL-2.0
/*
 * MT6875 uses the AXI Wi-Fi data path. Keep the generic WMT transport init
 * entry points linkable without registering the unused legacy TTY line
 * discipline. A platform that actually uses STP over UART must build
 * stp_uart.c instead (WMT_LEGACY_UART=y).
 */
#include <linux/export.h>
#include <linux/kernel.h>
#include "wmt_dev.h"

int mtk_wcn_stp_uart_drv_init(void)
{
	pr_info("WMT UART transport deselected for this AXI-only build\n");
	return 0;
}
EXPORT_SYMBOL(mtk_wcn_stp_uart_drv_init);

int mtk_wcn_stp_uart_drv_exit(void)
{
	return 0;
}
EXPORT_SYMBOL(mtk_wcn_stp_uart_drv_exit);
