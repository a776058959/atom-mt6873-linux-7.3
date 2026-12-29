/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Force-included compatibility for the 4.14 MediaTek connectivity tree.
 * Keep legacy names local to the out-of-tree build; new code should use the
 * native Linux 7.3 types and APIs directly.
 */
#ifndef STAGE15_WIFI_COMPAT_H
#define STAGE15_WIFI_COMPAT_H

#include <linux/io.h>
#include <linux/ktime.h>
#include <linux/sched/clock.h>
#include <linux/string.h>
#include <linux/time64.h>
#include <linux/timekeeping.h>
#include <linux/timer.h>

/* 7.3 defines struct timeval only for userspace in UAPI headers. */
struct timeval {
	long tv_sec;
	long tv_usec;
};

static inline void wifi_compat_do_gettimeofday(struct timeval *tv)
{
	struct timespec64 now;

	ktime_get_real_ts64(&now);
	tv->tv_sec = now.tv_sec;
	tv->tv_usec = now.tv_nsec / NSEC_PER_USEC;
}

#define do_gettimeofday(tv) wifi_compat_do_gettimeofday(tv)

/* 7.3 renamed the timer helpers but kept their behaviour. */
#define del_timer(timer) timer_delete(timer)
#define del_timer_sync(timer) timer_delete_sync(timer)
#define from_timer(var, callback_timer, timer_fieldname) \
	timer_container_of(var, callback_timer, timer_fieldname)

/* Removed bounded-copy spelling used throughout gen4m. */
static inline char *wifi_compat_strncpy(char *dst, const char *src, size_t n)
{
	strscpy(dst, src, n);
	return dst;
}
#define strncpy(dst, src, n) wifi_compat_strncpy((dst), (src), (n))

/* Removed metadata macro: it no longer emits anything in modern modules. */
#ifndef MODULE_SUPPORTED_DEVICE
#define MODULE_SUPPORTED_DEVICE(name)
#endif

/* ioremap is already non-cached; the *_nocache spelling was removed. */
#ifndef ioremap_nocache
#define ioremap_nocache(addr, size) ioremap((addr), (size))
#endif

#endif /* STAGE15_WIFI_COMPAT_H */
