/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _SOC_OPPO_PROJECT_H
#define _SOC_OPPO_PROJECT_H

#include <linux/errno.h>

enum {
	OPPO_16051 = 16051,
	OPPO_16103 = 16103,
	OPPO_16118 = 16118,
	OPPO_17011 = 17011,
	OPPO_17021 = 17021,
};

enum {
	HW_VERSION__UNKNOWN,
	HW_VERSION__10,
	HW_VERSION__11,
	HW_VERSION__12,
	HW_VERSION__13,
	HW_VERSION__14,
	HW_VERSION__15,
	HW_VERSION__16,
};

#ifdef CONFIG_OPPO_COMMON_SOFT
int oppo_project_info_init(void);
unsigned int get_project(void);
unsigned char get_PCB_Version(void);
#else
static inline int oppo_project_info_init(void) { return -ENODEV; }
static inline unsigned int get_project(void) { return 0; }
static inline unsigned char get_PCB_Version(void) { return HW_VERSION__UNKNOWN; }
#endif

#endif
