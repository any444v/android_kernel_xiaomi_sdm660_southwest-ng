/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Compatibility helpers for building the upstream rtl8xxxu driver
 * (Linux v7.4) against this v4.19 kernel.
 */
#ifndef _RTL8XXXU_COMPAT_H
#define _RTL8XXXU_COMPAT_H

#include <linux/bitfield.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/iopoll.h>
#include <linux/ktime.h>
#include <linux/leds.h>

/* fsleep() appeared in v5.8 */
#ifndef fsleep
static inline void rtl8xxxu_compat_fsleep(unsigned long usecs)
{
	if (usecs <= 10)
		udelay(usecs);
	else if (usecs <= 20000)
		usleep_range(usecs, 2 * usecs);
	else
		msleep(DIV_ROUND_UP(usecs, 1000));
}
#define fsleep rtl8xxxu_compat_fsleep
#endif

/* read_poll_timeout() appeared in v5.8 */
#ifndef read_poll_timeout
#define read_poll_timeout(op, val, cond, sleep_us, timeout_us, \
			  sleep_before_read, args...) \
({ \
	u64 __timeout_us = (timeout_us); \
	unsigned long __sleep_us = (sleep_us); \
	ktime_t __timeout = ktime_add_us(ktime_get(), __timeout_us); \
	might_sleep_if((__sleep_us) != 0); \
	if (sleep_before_read && __sleep_us) \
		usleep_range((__sleep_us >> 2) + 1, __sleep_us); \
	for (;;) { \
		(val) = op(args); \
		if (cond) \
			break; \
		if (__timeout_us && \
		    ktime_compare(ktime_get(), __timeout) > 0) { \
			(val) = op(args); \
			break; \
		} \
		if (__sleep_us) \
			usleep_range((__sleep_us >> 2) + 1, __sleep_us); \
	} \
	(cond) ? 0 : -ETIMEDOUT; \
})
#endif

/* kmalloc_obj() appeared in v7.0 */
#ifndef kmalloc_obj
#define __rtl8xxxu_kmalloc_obj(obj, gfp, ...) kmalloc(sizeof(obj), gfp)
#define kmalloc_obj(...) __rtl8xxxu_kmalloc_obj(__VA_ARGS__, GFP_KERNEL)
#endif

/* struct debugfs_short_fops appeared in v6.13 */
#define debugfs_short_fops file_operations

#endif /* _RTL8XXXU_COMPAT_H */
