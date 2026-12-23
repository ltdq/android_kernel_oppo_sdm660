/************************************************************************************
 ** File: - SDM660.LA.1.0\android\kernel\msm-4.4\drivers\input\misc\fpc1020_tee.c
 ** OPPO fingerprint driver
 ** Copyright (C), 2008-2017, OPPO Mobile Comm Corp., Ltd
 **
 ** Description:
 **                  fpc fingerprint kernel device driver
 **
 ** Version: 1.0
 ** Date created: 18:03:11, 13/10/2017
 ** Author: Ziqing.guo@Prd.BaseDrv
 ** TAG: BSP.Fingerprint.Basic
 **
 ** --------------------------- Revision History: --------------------------------
 **  <author>                      <data>                                  <desc>
 **  Ziqing.guo                  2017/10/13                  create the file, this file is common for 1140 and 1260
 **  Ziqing.guo                  2017/10/22                  disable irq by default, controlled by hal service
 **  Ziqing.guo                  2017/10/23                  add reference to the sensor type
 **  Ziqing.guo                  2017/11/15                  fix the problem of spin lock not initialized
 **  Ziqing.guo                  2017/11/23                  add to destroy the wakelock
 **  Ziqing.guo                  2018/03/13                  add fix for coverity 21935, 21734 (Uninitialized scalar variable)
 **  Ran.Chen                    2018/06/26                  add for 1023_2060_GLASS
 **  Yang.Tan                    2018/11/09                  add for 18531 fpc1511
 **  Hongyu.Lu                   2019/04/19                  add for SM6125 fpc1511
 ************************************************************************************/

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/regulator/consumer.h>
#include <linux/pinctrl/consumer.h>
#include "../include/wakelock.h"
#include "../include/oppo_fp_common.h"

#define FPC_TTW_HOLD_TIME 1000
#define FPC_IRQ_WAKELOCK_TIMEOUT 500

#define WAKELOCK_DISABLE 0
#define WAKELOCK_ENABLE 1
#define WAKELOCK_TIMEOUT_ENABLE 2
#define WAKELOCK_TIMEOUT_DISABLE 3

struct fpc1020_data {
	struct device *dev;
	int irq_gpio;
	int irq_num;
	struct mutex lock;
	bool irq_enabled;
	struct wake_lock ttw_wl;
	struct wake_lock fpc_wl;
	struct wake_lock fpc_irq_wl;
	struct regulator *vdd_io;
	bool powered;
};

static int fpc1020_request_named_gpio(struct fpc1020_data *fpc1020,
				      const char *label, int *gpio)
{
	struct device *dev = fpc1020->dev;
	struct device_node *np = dev->of_node;
	int rc = of_get_named_gpio(np, label, 0);
	if (rc < 0) {
		dev_err(dev, "failed to get '%s'\n", label);
		return rc;
	}

	*gpio = rc;

	rc = devm_gpio_request_one(dev, *gpio, GPIOF_IN, label);
	if (rc) {
		dev_err(dev, "failed to request gpio %d\n", *gpio);
		return rc;
	}

	/*dev_info(dev, "%s - gpio: %d\n", label, *gpio);*/
	return 0;
}

static int fpc1020_set_power(struct fpc1020_data *fpc1020, bool enable)
{
	int ret = 0;

	mutex_lock(&fpc1020->lock);
	if (enable != fpc1020->powered) {
		if (enable)
			ret = regulator_enable(fpc1020->vdd_io);
		else
			ret = regulator_disable(fpc1020->vdd_io);
		if (!ret)
			fpc1020->powered = enable;
	}
	mutex_unlock(&fpc1020->lock);

	return ret;
}

static int fpc1020_enable_irq(struct fpc1020_data *fpc1020, bool enable)
{
	int ret = 0;

	mutex_lock(&fpc1020->lock);
	if (fpc1020->irq_enabled == enable)
		goto out;

	ret = irq_set_irq_wake(fpc1020->irq_num, enable);
	if (ret)
		goto out;

	if (enable)
		enable_irq(fpc1020->irq_num);
	else
		disable_irq(fpc1020->irq_num);
	fpc1020->irq_enabled = enable;
out:
	mutex_unlock(&fpc1020->lock);
	return ret;
}

/**
 * sysf node to check the interrupt status of the sensor, the interrupt
 * handler should perform sysf_notify to allow userland to poll the node.
 */
static ssize_t irq_get(struct device *device,
		       struct device_attribute *attribute, char *buffer)
{
	struct fpc1020_data *fpc1020 = dev_get_drvdata(device);
	int irq = gpio_get_value(fpc1020->irq_gpio);
	return scnprintf(buffer, PAGE_SIZE, "%i\n", irq);
}

/**
 * writing to the irq node will just drop a printk message
 * and return success, used for latency measurement.
 */
static ssize_t irq_ack(struct device *device,
		       struct device_attribute *attribute, const char *buffer,
		       size_t count)
{
	struct fpc1020_data *fpc1020 = dev_get_drvdata(device);
	dev_dbg(fpc1020->dev, "%s\n", __func__);
	return count;
}

static ssize_t regulator_enable_set(struct device *dev,
				    struct device_attribute *attribute,
				    const char *buffer, size_t count)
{
	int op = 0;
	bool enable = false;
	int rc = 0;
	struct fpc1020_data *fpc1020 = dev_get_drvdata(dev);
	if (1 == sscanf(buffer, "%d", &op)) {
		if (op == 1) {
			enable = true;
		} else if (op == 0) {
			enable = false;
		}
	} else {
		printk("invalid content: '%s', length = %zd\n", buffer, count);
		return -EINVAL;
	}
	rc = fpc1020_set_power(fpc1020, enable);
	return rc ? rc : count;
}

/* ziqing.guo@BasicDrv.Sensor, 2016/01/26, modify for enable/disable irq */
static ssize_t irq_enable_set(struct device *dev,
			      struct device_attribute *attribute,
			      const char *buffer, size_t count)
{
	int op = 0;
	bool enable = false;
	int rc = 0;
	struct fpc1020_data *fpc1020 = dev_get_drvdata(dev);
	if (1 == sscanf(buffer, "%d", &op)) {
		if (op == 1) {
			enable = true;
		} else if (op == 0) {
			enable = false;
		}
	} else {
		printk("invalid content: '%s', length = %zd\n", buffer, count);
		return -EINVAL;
	}
	rc = fpc1020_enable_irq(fpc1020, enable);
	return rc ? rc : count;
}

static ssize_t irq_enable_get(struct device *dev,
			      struct device_attribute *attribute, char *buffer)
{
	struct fpc1020_data *fpc1020 = dev_get_drvdata(dev);
	return scnprintf(buffer, PAGE_SIZE, "%i\n", READ_ONCE(fpc1020->irq_enabled));
}

static ssize_t wakelock_enable_set(struct device *dev,
				   struct device_attribute *attribute,
				   const char *buffer, size_t count)
{
	int op = 0;
	struct fpc1020_data *fpc1020 = dev_get_drvdata(dev);
	if (1 == sscanf(buffer, "%d", &op)) {
		if (op == WAKELOCK_ENABLE) {
			wake_lock(&fpc1020->fpc_wl);
			/*dev_info(dev, "%s, fpc wake_lock\n", __func__);*/
		} else if (op == WAKELOCK_DISABLE) {
			wake_unlock(&fpc1020->fpc_wl);
			/*dev_info(dev, "%s, fpc wake_unlock\n", __func__);*/
		} else if (op == WAKELOCK_TIMEOUT_ENABLE) {
			wake_lock_timeout(&fpc1020->ttw_wl,
					  msecs_to_jiffies(FPC_TTW_HOLD_TIME));
			/*dev_info(dev, "%s, fpc wake_lock timeout\n", __func__);*/
		} else if (op == WAKELOCK_TIMEOUT_DISABLE) {
			wake_unlock(&fpc1020->ttw_wl);
			/*dev_info(dev, "%s, fpc wake_unlock timeout\n", __func__);*/
		}
	} else {
		printk("invalid content: '%s', length = %zd\n", buffer, count);
		return -EINVAL;
	}

	return count;
}

static DEVICE_ATTR(irq, S_IRUSR | S_IWUSR, irq_get, irq_ack);
static DEVICE_ATTR(regulator_enable, S_IWUSR, NULL, regulator_enable_set);

/* ziqing.guo@BasicDrv.Sensor, 2016/01/26, modify for enable/disable irq */
static DEVICE_ATTR(irq_enable, S_IWUSR, irq_enable_get, irq_enable_set);

static DEVICE_ATTR(wakelock_enable, S_IWUSR, NULL, wakelock_enable_set);

static struct attribute *attributes[] = {
	/*
           &dev_attr_hw_reset.attr,
           */
	&dev_attr_irq.attr, &dev_attr_regulator_enable.attr,
	&dev_attr_irq_enable.attr, &dev_attr_wakelock_enable.attr, NULL
};

static const struct attribute_group attribute_group = {
	.attrs = attributes,
};

static irqreturn_t fpc1020_irq_handler(int irq, void *handle)
{
	struct fpc1020_data *fpc1020 = handle;
	dev_info(fpc1020->dev, "%s\n", __func__);

	/* Make sure 'wakeup_enabled' is updated before using it
         ** since this is interrupt context (other thread...) */
	smp_rmb();
	/*
           if (fpc1020->wakeup_enabled ) {
           wake_lock_timeout(&fpc1020->ttw_wl, msecs_to_jiffies(FPC_TTW_HOLD_TIME));
           }
           */

	wake_lock_timeout(&fpc1020->fpc_irq_wl,
			  msecs_to_jiffies(FPC_IRQ_WAKELOCK_TIMEOUT));

	sysfs_notify(&fpc1020->dev->kobj, NULL, dev_attr_irq.attr.name);

	return IRQ_HANDLED;
}

static int fpc1020_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct fpc1020_data *fpc1020;
	int rc, irqf;
	int type = get_fpsensor_type();

	if (type < 0)
		return type;
	switch (type) {
	case FP_FPC_1022:
	case FP_FPC_1023:
	case FP_FPC_1140:
	case FP_FPC_1260:
	case FP_FPC_1270:
		break;
	default:
		return -ENODEV;
	}

	fpc1020 = devm_kzalloc(dev, sizeof(*fpc1020), GFP_KERNEL);
	if (!fpc1020)
		return -ENOMEM;

	fpc1020->dev = dev;
	dev_set_drvdata(dev, fpc1020);
	fpc1020->vdd_io = devm_regulator_get(dev, "vdd_io");
	if (IS_ERR(fpc1020->vdd_io))
		return PTR_ERR(fpc1020->vdd_io);

	rc = regulator_set_voltage(fpc1020->vdd_io, 1800000, 1800000);
	if (rc)
		return rc;
	rc = regulator_set_load(fpc1020->vdd_io, 10000);
	if (rc < 0)
		return rc;

	wake_lock_init(&fpc1020->ttw_wl, WAKE_LOCK_SUSPEND, "fpc_ttw_wl");
	wake_lock_init(&fpc1020->fpc_wl, WAKE_LOCK_SUSPEND, "fpc_wl");
	wake_lock_init(&fpc1020->fpc_irq_wl, WAKE_LOCK_SUSPEND, "fpc_irq_wl");

	rc = fpc1020_request_named_gpio(fpc1020, "fpc,irq-gpio",
					&fpc1020->irq_gpio);
	if (rc) {
		goto ERR_AFTER_WAKELOCK;
	}

	/*dev_info(fpc1020->dev, "fpc1020 requested gpio finished \n");*/

	irqf = IRQF_TRIGGER_RISING | IRQF_ONESHOT;
	mutex_init(&fpc1020->lock);
	fpc1020->irq_num = gpio_to_irq(fpc1020->irq_gpio);
	if (fpc1020->irq_num < 0) {
		rc = fpc1020->irq_num;
		goto ERR_AFTER_WAKELOCK;
	}
	rc = devm_request_threaded_irq(dev, fpc1020->irq_num,
				       NULL, fpc1020_irq_handler, irqf,
				       dev_name(dev), fpc1020);
	if (rc) {
		dev_err(dev, "could not request irq %d\n",
			gpio_to_irq(fpc1020->irq_gpio));
		goto ERR_AFTER_WAKELOCK;
	}
	/* Keep IRQ delivery under HAL control. */
	disable_irq(fpc1020->irq_num);
	rc = fpc1020_set_power(fpc1020, true);
	if (rc)
		goto ERR_IRQ;

	rc = sysfs_create_group(&dev->kobj, &attribute_group);
	if (rc) {
		fpc1020_set_power(fpc1020, false);
		goto ERR_IRQ;
	}
	return 0;

ERR_IRQ:
	devm_free_irq(dev, fpc1020->irq_num, fpc1020);
ERR_AFTER_WAKELOCK:
	wake_lock_destroy(&fpc1020->ttw_wl);
	wake_lock_destroy(&fpc1020->fpc_wl);
	wake_lock_destroy(&fpc1020->fpc_irq_wl);
	return rc;
}

static int fpc1020_remove(struct platform_device *pdev)
{
	struct fpc1020_data *fpc1020 = platform_get_drvdata(pdev);

	sysfs_remove_group(&pdev->dev.kobj, &attribute_group);
	fpc1020_enable_irq(fpc1020, false);
	devm_free_irq(&pdev->dev, fpc1020->irq_num, fpc1020);
	fpc1020_set_power(fpc1020, false);
	wake_lock_destroy(&fpc1020->ttw_wl);
	wake_lock_destroy(&fpc1020->fpc_wl);
	wake_lock_destroy(&fpc1020->fpc_irq_wl);
	return 0;
}

static const struct of_device_id fpc1020_of_match[] = {
	{ .compatible = "fpc,fpc1020" },
	{}
};
MODULE_DEVICE_TABLE(of, fpc1020_of_match);

static struct platform_driver fpc1020_driver = {
	.driver = {
		.name = "fpc1020",
		.owner = THIS_MODULE,
		.of_match_table = fpc1020_of_match,
	},
	.probe = fpc1020_probe,
	.remove = fpc1020_remove,
};

static int __init fpc1020_init(void)
{
	if (platform_driver_register(&fpc1020_driver)) {
		pr_err("platform_driver_register fail");
		return -EINVAL;
	}
	return 0;
}

static void __exit fpc1020_exit(void)
{
	platform_driver_unregister(&fpc1020_driver);
}

late_initcall(fpc1020_init);
module_exit(fpc1020_exit);

MODULE_LICENSE("GPL v2");
MODULE_AUTHOR("Aleksej Makarov");
MODULE_AUTHOR("Henrik Tillman <henrik.tillman@fingerprints.com>");
MODULE_DESCRIPTION("FPC1020 Fingerprint sensor device driver.");
