/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright 2008-2013 OPPO Mobile Comm Corp., Ltd */
#ifndef _SOC_OPPO_DEVICE_INFO_H
#define _SOC_OPPO_DEVICE_INFO_H

#include <linux/errno.h>

struct manufacture_info {
	char *version;
	char *manufacture;
};

#ifdef CONFIG_OPPO_DEVICE_INFO
int register_device_proc(const char *name, const char *version,
			 const char *manufacture);
#else
static inline int register_device_proc(const char *name, const char *version,
				       const char *manufacture)
{
	return -ENODEV;
}
#endif

#endif
