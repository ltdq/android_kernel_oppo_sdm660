// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 */
#include <linux/export.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <soc/oppo/device_info.h>

static struct proc_dir_entry *g_parent;

static int devinfo_read_func(struct seq_file *s, void *v)
{
	const struct manufacture_info *info = s->private;

	seq_printf(s, "Device version:\t\t%s\n", info->version);
	seq_printf(s, "Device manufacture:\t\t%s\n", info->manufacture);
	return 0;
}

int register_device_proc(const char *name, const char *version,
			 const char *manufacture)
{
	struct manufacture_info *info;

	if (!g_parent)
		return -ENODEV;
	if (!name || !version || !manufacture)
		return -EINVAL;

	/* Probes can pass stack strings. The proc entry lives until reboot. */
	info = kzalloc(sizeof(*info), GFP_KERNEL);
	if (!info)
		return -ENOMEM;
	info->version = kstrdup(version, GFP_KERNEL);
	info->manufacture = kstrdup(manufacture, GFP_KERNEL);
	if (!info->version || !info->manufacture ||
	    !proc_create_single_data(name, 0444, g_parent, devinfo_read_func,
				     info)) {
		kfree(info->manufacture);
		kfree(info->version);
		kfree(info);
		return -ENOMEM;
	}
	return 0;
}
EXPORT_SYMBOL(register_device_proc);

static int __init device_info_init(void)
{
	g_parent = proc_mkdir("devinfo", NULL);
	return g_parent ? 0 : -ENOMEM;
}
arch_initcall(device_info_init);
