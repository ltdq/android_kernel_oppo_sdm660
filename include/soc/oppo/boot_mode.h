/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _SOC_OPPO_BOOT_MODE_H
#define _SOC_OPPO_BOOT_MODE_H

#include <linux/types.h>

enum {
	MSM_BOOT_MODE__NORMAL,
	MSM_BOOT_MODE__FASTBOOT,
	MSM_BOOT_MODE__RECOVERY,
	MSM_BOOT_MODE__FACTORY,
	MSM_BOOT_MODE__RF,
	MSM_BOOT_MODE__WLAN,
	MSM_BOOT_MODE__MOS,
	MSM_BOOT_MODE__CHARGE,
	MSM_BOOT_MODE__SILENCE,
	MSM_BOOT_MODE__SAU,
	MSM_BOOT_MODE__SAFE = 999,
};

#ifdef CONFIG_OPPO_COMMON_SOFT
int get_boot_mode(void);
bool qpnp_is_power_off_charging(void);
bool qpnp_is_charger_reboot(void);
#else
static inline int get_boot_mode(void) { return MSM_BOOT_MODE__NORMAL; }
static inline bool qpnp_is_power_off_charging(void) { return false; }
static inline bool qpnp_is_charger_reboot(void) { return false; }
#endif

#endif
