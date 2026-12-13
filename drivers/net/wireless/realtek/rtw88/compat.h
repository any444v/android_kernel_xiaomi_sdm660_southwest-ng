/* SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause */
/*
 * Compatibility helpers for building the upstream rtw88 driver
 * (Linux v7.4) against this v4.19 kernel.
 */
#ifndef __RTW_COMPAT_H__
#define __RTW_COMPAT_H__

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/etherdevice.h>
#include <linux/iopoll.h>
#include <linux/ktime.h>
#include <linux/leds.h>
#include <linux/property.h>
#include <linux/slab.h>
#include <linux/timer.h>
#include <linux/version.h>
#include <linux/workqueue.h>
#include <net/cfg80211.h>
#include <net/mac80211.h>

/* static_assert() appeared in v5.1 */
#ifndef static_assert
#define static_assert(expr, ...) __static_assert(expr, ##__VA_ARGS__, #expr)
#define __static_assert(expr, msg, ...) _Static_assert(expr, msg)
#endif

#ifndef __nonstring
#define __nonstring
#endif

/* fsleep() appeared in v5.8 */
#ifndef fsleep
static inline void rtw_compat_fsleep(unsigned long usecs)
{
	if (usecs <= 10)
		udelay(usecs);
	else if (usecs <= 20000)
		usleep_range(usecs, 2 * usecs);
	else
		msleep(DIV_ROUND_UP(usecs, 1000));
}
#define fsleep rtw_compat_fsleep
#endif

/* read_poll_timeout() and read_poll_timeout_atomic() appeared in v5.8 */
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

#ifndef read_poll_timeout_atomic
#define read_poll_timeout_atomic(op, val, cond, delay_us, timeout_us, \
				 delay_before_read, args...) \
({ \
	u64 __timeout_us = (timeout_us); \
	s64 __left_ns = __timeout_us * NSEC_PER_USEC; \
	unsigned long __delay_us = (delay_us); \
	u64 __delay_ns = __delay_us * NSEC_PER_USEC; \
	if (delay_before_read && __delay_us) { \
		udelay(__delay_us); \
		if (__timeout_us) \
			__left_ns -= __delay_ns; \
	} \
	for (;;) { \
		(val) = op(args); \
		if (cond) \
			break; \
		if (__timeout_us && __left_ns < 0) { \
			(val) = op(args); \
			break; \
		} \
		if (__delay_us) { \
			udelay(__delay_us); \
			if (__timeout_us) \
				__left_ns -= __delay_ns; \
		} \
		cpu_relax(); \
		if (__timeout_us) \
			__left_ns--; \
	} \
	(cond) ? 0 : -ETIMEDOUT; \
})
#endif

/* kmalloc_obj() and kzalloc_obj() appeared in v7.0 */
#ifndef kmalloc_obj
#define __rtw_kmalloc_obj(obj, gfp, ...) kmalloc(sizeof(obj), gfp)
#define kmalloc_obj(...) __rtw_kmalloc_obj(__VA_ARGS__, GFP_KERNEL)
#define __rtw_kzalloc_obj(obj, gfp, ...) kzalloc(sizeof(obj), gfp)
#define kzalloc_obj(...) __rtw_kzalloc_obj(__VA_ARGS__, GFP_KERNEL)
#endif

/* abs_diff() appeared in v5.17 */
#ifndef abs_diff
#define abs_diff(a, b) ({ \
	typeof(a) __a = (a); \
	typeof(b) __b = (b); \
	(void)(&__a == &__b); \
	__a > __b ? (__a - __b) : (__b - __a); \
})
#endif

/* Timer helpers renamed in v6.2 and v6.16 */
#define timer_delete_sync del_timer_sync
#define timer_container_of from_timer

/* WQ_BH appeared in v6.9: run the RX work at high priority instead */
#define WQ_BH		WQ_HIGHPRI
#define WQ_PERCPU	0

/* RX_FLAG_NO_PSDU appeared in v4.20: such frames are dropped instead */
#define RX_FLAG_NO_PSDU	0

/* devm_kmemdup_array() appeared in v6.14 */
static inline void *rtw_compat_devm_kmemdup_array(struct device *dev,
						  const void *src, size_t n,
						  size_t size, gfp_t gfp)
{
	return devm_kmemdup(dev, src, n * size, gfp);
}
#define devm_kmemdup_array rtw_compat_devm_kmemdup_array

/* device_get_mac_address() returns an int and takes no length since v5.16 */
static inline int rtw_compat_device_get_mac_address(struct device *dev,
						    u8 *addr)
{
	return device_get_mac_address(dev, (char *)addr, ETH_ALEN) ?
	       0 : -ENOENT;
}
#define device_get_mac_address rtw_compat_device_get_mac_address

/* ieee80211_purge_tx_queue() appeared in v5.18 */
static inline void rtw_compat_purge_tx_queue(struct ieee80211_hw *hw,
					     struct sk_buff_head *skbs)
{
	struct sk_buff *skb;

	while ((skb = skb_dequeue(skbs)))
		ieee80211_free_txskb(hw, skb);
}
#define ieee80211_purge_tx_queue rtw_compat_purge_tx_queue

/* cfg80211_ssid_eq() appeared in v5.17 */
static inline bool rtw_compat_ssid_eq(struct cfg80211_ssid *a,
				      struct cfg80211_ssid *b)
{
	if (WARN_ON(!a || !b))
		return false;
	if (a->ssid_len != b->ssid_len)
		return false;
	return memcmp(a->ssid, b->ssid, a->ssid_len) ? false : true;
}
#define cfg80211_ssid_eq rtw_compat_ssid_eq

/* cfg80211_get_ies_channel_number() appeared in v5.10 */
static inline int rtw_compat_get_ies_channel_number(const u8 *ie, size_t ielen,
						    enum nl80211_band band)
{
	const struct element *tmp;

	if (band == NL80211_BAND_2GHZ) {
		tmp = cfg80211_find_elem(WLAN_EID_DS_PARAMS, ie, ielen);
		if (tmp && tmp->datalen == 1)
			return tmp->data[0];
	} else {
		struct ieee80211_ht_operation *htop;

		tmp = cfg80211_find_elem(WLAN_EID_HT_OPERATION, ie, ielen);
		if (tmp && tmp->datalen >= sizeof(*htop)) {
			htop = (void *)tmp->data;
			return htop->primary_chan;
		}
	}
	return -1;
}
#define cfg80211_get_ies_channel_number rtw_compat_get_ies_channel_number

#endif /* __RTW_COMPAT_H__ */
