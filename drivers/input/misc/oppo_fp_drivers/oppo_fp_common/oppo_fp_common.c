// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C), 2008-2017, OPPO Mobile Comm Corp., Ltd */
#include <linux/fs.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <soc/oppo/oppo_project.h>

#include "../include/oppo_fp_common.h"

/* Index by the three ID strap levels, with oppo,fp-id1 as the MSB. */
static const fp_vendor_t r11_sensors[] = {
	FP_FPC_1260, FP_FPC_1140, FP_FPC_1140, FP_UNKNOWN,
	FP_FPC_1260, FP_FPC_1260, FP_FPC_1260, FP_FPC_1140,
};

static const fp_vendor_t r11s_sensors[] = {
	FP_FPC_1270, FP_UNKNOWN, FP_FPC_1023, FP_FPC_1022,
	FP_FPC_1023, FP_GOODIX_3268, FP_GOODIX_5288, FP_FPC_1022,
};

static const char * const sensor_names[] = {
	[FP_FPC_1022] = "F_1022",
	[FP_FPC_1023] = "F_1023",
	[FP_FPC_1140] = "F_1140",
	[FP_FPC_1260] = "F_1260",
	[FP_FPC_1270] = "F_1270",
	[FP_GOODIX_3268] = "G_3268",
	[FP_GOODIX_5288] = "G_5288",
	[FP_UNKNOWN] = "unknown",
};

static int sensor_type = -EPROBE_DEFER;
static DEFINE_MUTEX(fp_id_lock);
static char fp_manu[FP_ID_MAX_LENGTH];

int get_fpsensor_type(void)
{
	return READ_ONCE(sensor_type);
}

static ssize_t fp_id_node_read(struct file *file, char __user *buf,
			       size_t count, loff_t *pos)
{
	ssize_t ret;

	mutex_lock(&fp_id_lock);
	ret = simple_read_from_buffer(buf, count, pos, fp_manu, strlen(fp_manu));
	mutex_unlock(&fp_id_lock);
	return ret;
}

/* The factory interface changes the reported label, never the driver. */
static ssize_t fp_id_node_write(struct file *file, const char __user *buf,
				size_t count, loff_t *pos)
{
	char label[FP_ID_MAX_LENGTH];
	size_t len = min(count, sizeof(label) - 1);

	if (!len)
		return 0;
	if (copy_from_user(label, buf, len))
		return -EFAULT;
	label[len] = '\0';
	mutex_lock(&fp_id_lock);
	strscpy(fp_manu, label, sizeof(fp_manu));
	mutex_unlock(&fp_id_lock);
	return count;
}

static const struct file_operations fp_id_node_ctrl = {
	.read = fp_id_node_read,
	.write = fp_id_node_write,
};

static int oppo_fp_common_probe(struct platform_device *pdev)
{
	static const char * const pins[] = {
		"oppo,fp-id1", "oppo,fp-id2", "oppo,fp-id3",
	};
	struct device *dev = &pdev->dev;
	struct proc_dir_entry *entry;
	unsigned int i, id = 0;
	fp_vendor_t type;
	int ret;

	ret = oppo_project_info_init();
	if (ret)
		return ret;

	for (i = 0; i < ARRAY_SIZE(pins); i++) {
		struct gpio_desc *pin;

		pin = devm_gpiod_get_from_of_node(dev, dev->of_node, pins[i],
						  0, GPIOD_IN, pins[i]);
		if (IS_ERR(pin))
			return PTR_ERR(pin);
		if (!pin)
			return -ENOENT;
		ret = gpiod_get_value_cansleep(pin);
		if (ret < 0)
			return ret;
		id = (id << 1) | ret;
	}

	switch (get_project()) {
	case OPPO_16051:
	case OPPO_16103:
	case OPPO_16118:
		type = r11_sensors[id];
		break;
	case OPPO_17011:
	case OPPO_17021:
		type = r11s_sensors[id];
		break;
	default:
		return -ENODEV;
	}

	strscpy(fp_manu, sensor_names[type], sizeof(fp_manu));
	entry = proc_create("fp_id", 0666, NULL, &fp_id_node_ctrl);
	if (!entry)
		return -ENOMEM;

	platform_set_drvdata(pdev, entry);
	WRITE_ONCE(sensor_type, type);
	dev_info(dev, "fingerprint ID %u: %s\n", id, sensor_names[type]);
	return 0;
}

static int oppo_fp_common_remove(struct platform_device *pdev)
{
	WRITE_ONCE(sensor_type, -EPROBE_DEFER);
	proc_remove(platform_get_drvdata(pdev));
	return 0;
}

static const struct of_device_id oppo_fp_common_match_table[] = {
	{ .compatible = "oppo,fp_common" },
	{}
};

static struct platform_driver oppo_fp_common_driver = {
	.probe = oppo_fp_common_probe,
	.remove = oppo_fp_common_remove,
	.driver = {
		.name = "oppo_fp_common",
		.of_match_table = oppo_fp_common_match_table,
	},
};
builtin_platform_driver(oppo_fp_common_driver);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("OPPO fingerprint module selector");
