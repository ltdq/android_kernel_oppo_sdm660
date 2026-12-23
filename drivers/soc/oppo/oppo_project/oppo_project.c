// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 */
#include <linux/export.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/soc/qcom/smem.h>
#include <soc/oppo/oppo_project.h>

#define SMEM_PROJECT	135	/* SMEM_ID_VENDOR1 */

/* The SDM660 bootloader publishes the original 12-byte CDT record. */
struct project_info {
	u32 project;
	u8 modem;
	u8 operator;
	u8 pcb;
	u8 bootmode;
	u8 pmic_ocp[4];
};

static const struct project_info *project_info;

int oppo_project_info_init(void)
{
	const struct project_info *info;
	size_t size;

	BUILD_BUG_ON(sizeof(*info) != 12);
	if (READ_ONCE(project_info))
		return 0;

	info = qcom_smem_get(QCOM_SMEM_HOST_ANY, SMEM_PROJECT, &size);
	if (IS_ERR(info))
		return PTR_ERR(info);
	if (size < sizeof(*info))
		return -EINVAL;

	WRITE_ONCE(project_info, info);
	return 0;
}
EXPORT_SYMBOL(oppo_project_info_init);

unsigned int get_project(void)
{
	if (oppo_project_info_init())
		return 0;
	return READ_ONCE(project_info)->project;
}
EXPORT_SYMBOL(get_project);

unsigned char get_PCB_Version(void)
{
	if (oppo_project_info_init())
		return HW_VERSION__UNKNOWN;
	return READ_ONCE(project_info)->pcb;
}
EXPORT_SYMBOL(get_PCB_Version);

enum project_field {
	PROJECT_VERSION,
	PCB_VERSION,
	MODEM_TYPE,
	OPERATOR_NAME,
};

static int project_read_func(struct seq_file *s, void *v)
{
	const struct project_info *info;
	unsigned int value;
	int ret;

	ret = oppo_project_info_init();
	if (ret)
		return ret;
	info = READ_ONCE(project_info);
	switch ((unsigned long)s->private) {
	case PROJECT_VERSION:
		value = info->project;
		break;
	case PCB_VERSION:
		value = info->pcb;
		break;
	case MODEM_TYPE:
		value = info->modem;
		break;
	case OPERATOR_NAME:
		value = info->operator;
		break;
	default:
		return -EINVAL;
	}
	seq_printf(s, "%u", value);
	return 0;
}

static int __init oppo_project_init(void)
{
	static const char * const names[] __initconst = {
		[PROJECT_VERSION] = "prjVersion",
		[PCB_VERSION] = "pcbVersion",
		[MODEM_TYPE] = "modemType",
		[OPERATOR_NAME] = "operatorName",
	};
	struct proc_dir_entry *parent;
	unsigned long i;

	parent = proc_mkdir("oppoVersion", NULL);
	if (!parent)
		return -ENOMEM;
	for (i = 0; i < ARRAY_SIZE(names); i++) {
		if (!proc_create_single_data(names[i], 0444, parent,
					     project_read_func, (void *)i)) {
			proc_remove(parent);
			return -ENOMEM;
		}
	}
	return 0;
}
arch_initcall(oppo_project_init);
