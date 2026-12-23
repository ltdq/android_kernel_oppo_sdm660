// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 */
#include <linux/export.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <soc/oppo/boot_mode.h>

static int ftm_mode __ro_after_init;
static bool power_off_charging __ro_after_init;
static bool charger_reboot __ro_after_init;

static int __init board_ftm_mode_init(char *mode)
{
	static const struct {
		const char *name;
		int mode;
	} modes[] __initconst = {
		{ "factory2", MSM_BOOT_MODE__FACTORY },
		{ "ftmwifi", MSM_BOOT_MODE__WLAN },
		{ "ftmmos", MSM_BOOT_MODE__MOS },
		{ "ftmrf", MSM_BOOT_MODE__RF },
		{ "ftmrecovery", MSM_BOOT_MODE__RECOVERY },
		{ "ftmsilence", MSM_BOOT_MODE__SILENCE },
		{ "ftmsau", MSM_BOOT_MODE__SAU },
		{ "ftmsafe", MSM_BOOT_MODE__SAFE },
	};
	int i;

	for (i = 0; i < ARRAY_SIZE(modes); i++) {
		if (!strcmp(mode, modes[i].name)) {
			ftm_mode = modes[i].mode;
			break;
		}
	}
	return 1;
}
__setup("oppo_ftm_mode=", board_ftm_mode_init);

static int __init board_boot_mode_init(char *mode)
{
	power_off_charging = !strcmp(mode, "charger");
	return 1;
}
__setup("androidboot.mode=", board_boot_mode_init);

static int __init oppo_charger_reboot(char *present)
{
	charger_reboot = !strcmp(present, "1");
	return 1;
}
__setup("oppo_charger_present=", oppo_charger_reboot);

int get_boot_mode(void)
{
	return ftm_mode;
}
EXPORT_SYMBOL(get_boot_mode);

bool qpnp_is_power_off_charging(void)
{
	return power_off_charging;
}
EXPORT_SYMBOL(qpnp_is_power_off_charging);

bool qpnp_is_charger_reboot(void)
{
	return charger_reboot;
}
EXPORT_SYMBOL(qpnp_is_charger_reboot);
