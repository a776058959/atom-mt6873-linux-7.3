// SPDX-License-Identifier: GPL-2.0
/*
 * Small platform bridge for the out-of-tree MT6875 build.
 *
 * The vendor build-in adapter supplies dozens of Android power/perf forwarding
 * shims. The AXI-only WMT driver references only the entries below. Native
 * Linux drivers provide the actual power, clock and storage resources; the
 * legacy Android QoS and EMI-MPU hooks are intentionally not present here.
 */
#include <linux/atomic.h>
#include <linux/errno.h>
#include <linux/export.h>
#include <linux/kernel.h>
#include <linux/mm_types.h>
#include <linux/of.h>
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/string.h>
#include "wmt_build_in_adapter.h"

static struct wmt_platform_bridge wmt_bridge;

void wmt_export_platform_bridge_register(struct wmt_platform_bridge *cb)
{
	if (cb)
		wmt_bridge = *cb;
}
EXPORT_SYMBOL(wmt_export_platform_bridge_register);

void wmt_export_platform_bridge_unregister(void)
{
	memset(&wmt_bridge, 0, sizeof(wmt_bridge));
}
EXPORT_SYMBOL(wmt_export_platform_bridge_unregister);

int mtk_wcn_cmb_stub_query_ctrl(void)
{
	return wmt_bridge.thermal_query_cb ? wmt_bridge.thermal_query_cb() : -1;
}
EXPORT_SYMBOL(mtk_wcn_cmb_stub_query_ctrl);

int mtk_wcn_cmb_stub_trigger_assert(void)
{
	dump_stack();
	return wmt_bridge.trigger_assert_cb ? wmt_bridge.trigger_assert_cb() : -1;
}
EXPORT_SYMBOL(mtk_wcn_cmb_stub_trigger_assert);

void mtk_wcn_cmb_stub_clock_fail_dump(void)
{
	if (wmt_bridge.clock_fail_dump_cb)
		wmt_bridge.clock_fail_dump_cb();
}
EXPORT_SYMBOL(mtk_wcn_cmb_stub_clock_fail_dump);

int mtk_wcn_conninfra_reg_readable(void)
{
	return wmt_bridge.conninfra_reg_readable_cb ?
	       wmt_bridge.conninfra_reg_readable_cb() : -1;
}
EXPORT_SYMBOL(mtk_wcn_conninfra_reg_readable);

int mtk_wcn_conninfra_is_bus_hang(void)
{
	return wmt_bridge.conninfra_reg_is_bus_hang_cb ?
	       wmt_bridge.conninfra_reg_is_bus_hang_cb() : -1;
}
EXPORT_SYMBOL(mtk_wcn_conninfra_is_bus_hang);

static atomic_t wmt_sdio_claim_irq_enabled = ATOMIC_INIT(0);

int wmt_export_mtk_wcn_sdio_irq_flag_set(int flag)
{
	atomic_set(&wmt_sdio_claim_irq_enabled, flag != 0);
	return atomic_read(&wmt_sdio_claim_irq_enabled);
}
EXPORT_SYMBOL(wmt_export_mtk_wcn_sdio_irq_flag_set);

void wmt_export_mtk_wcn_cmb_sdio_disable_eirq(void)
{
	/* MT6875 uses the AXI HIF; no legacy external SDIO IRQ exists. */
}
EXPORT_SYMBOL(wmt_export_mtk_wcn_cmb_sdio_disable_eirq);

unsigned int wifi_irq = 0xffffffff;
EXPORT_SYMBOL(wifi_irq);
pm_callback_t mtk_wcn_cmb_sdio_pm_cb;
EXPORT_SYMBOL(mtk_wcn_cmb_sdio_pm_cb);
void *mtk_wcn_cmb_sdio_pm_data;
EXPORT_SYMBOL(mtk_wcn_cmb_sdio_pm_data);

/*
 * 7.3 removed the legacy integer GPIO lookup API. The board DTS does not
 * define "wifi_ant_swap_gpio"; -ENOENT preserves the old absent-property
 * result. A board that actually uses antenna swapping must switch this
 * consumer to gpiod lookup.
 */
int of_get_named_gpio(struct device_node *np, const char *propname, int index)
{
	return -ENOENT;
}
EXPORT_SYMBOL(of_get_named_gpio);

void connectivity_export_show_stack(struct task_struct *tsk, unsigned long *sp)
{
	/*
	 * show_stack() is no longer exported to modules in 7.3. Preserve the
	 * useful diagnostic: dump the current stack, or print another task's
	 * saved context and stack through the exported scheduler helper.
	 */
	if (!tsk || tsk == current)
		dump_stack();
	else
		sched_show_task(tsk);
}
EXPORT_SYMBOL(connectivity_export_show_stack);

void connectivity_export_dump_gpio_info(int start, int end)
{
	pr_info("wmt compat: legacy GPIO register dump unavailable (%d..%d)\n",
		start, end);
}
EXPORT_SYMBOL(connectivity_export_dump_gpio_info);

int connectivity_export_mmc_io_rw_direct(void *card, int write, unsigned int fn,
					 unsigned int addr, u8 in, u8 *out)
{
	/* Only the unused SDIO transport calls this on MT6875. */
	return -EOPNOTSUPP;
}
EXPORT_SYMBOL(connectivity_export_mmc_io_rw_direct);

void connectivity_export_dump_thread_state(const char *name)
{
	pr_info("wmt compat: dump_thread_state(%s) requested\n",
		name ? name : "(null)");
}
EXPORT_SYMBOL(connectivity_export_dump_thread_state);

/*
 * Android's EMI MPU service is not present in mainline 7.3. Keep the names
 * linkable for the first hardware probe; permission programming must be
 * replaced with a native EMI driver before treating access isolation as
 * validated.
 */
int mtk_emimpu_init_region(void *region, unsigned int region_num)
{
	pr_info("stage15-diag: emimpu-noop init region=%p region_num=%u\n", region, region_num);
	return 0;
}
EXPORT_SYMBOL(mtk_emimpu_init_region);

int mtk_emimpu_set_addr(void *region, unsigned long long start,
			unsigned long long end)
{
	pr_info("stage15-diag: emimpu-noop set_addr region=%p start=0x%llx end=0x%llx\n",
		region, start, end);
	return 0;
}
EXPORT_SYMBOL(mtk_emimpu_set_addr);

int mtk_emimpu_set_apc(void *region, unsigned int domain, unsigned int apc)
{
	pr_info("stage15-diag: emimpu-noop set_apc region=%p domain=%u apc=0x%x\n",
		region, domain, apc);
	return 0;
}
EXPORT_SYMBOL(mtk_emimpu_set_apc);

int mtk_emimpu_set_protection(void *region)
{
	pr_info("stage15-diag: emimpu-noop set_protection region=%p\n", region);
	return 0;
}
EXPORT_SYMBOL(mtk_emimpu_set_protection);

int mtk_emimpu_lock_region(void *region, bool lock)
{
	pr_info("stage15-diag: emimpu-noop lock_region region=%p lock=%u\n", region, lock);
	return 0;
}
EXPORT_SYMBOL(mtk_emimpu_lock_region);

int mtk_emimpu_free_region(void *region)
{
	pr_info("stage15-diag: emimpu-noop free_region region=%p\n", region);
	return 0;
}
EXPORT_SYMBOL(mtk_emimpu_free_region);
