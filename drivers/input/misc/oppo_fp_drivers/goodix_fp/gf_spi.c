/************************************************************************************
 ** File: - SDM660.LA.1.0\android\vendor\oppo_app\fingerprints_hal\drivers\goodix_fp\gf_spi.c
 ** OPPO fingerprint driver
 ** Copyright (C), 2008-2017, OPPO Mobile Comm Corp., Ltd
 **
 ** Description:
 **      goodix fingerprint kernel device driver
 **
 ** Version: 1.0
 ** Date created: 16:20:11,12/07/2017
 ** Author: Ziqing.guo@Prd.BaseDrv
 ** TAG: BSP.Fingerprint.Basic
 **
 ** --------------------------- Revision History: --------------------------------
 **  <author>        <data>          <desc>
 **  Ziqing.guo      2017/07/12      create the file for goodix 5288
 **  Ziqing.guo      2017/08/29      fix the problem of failure after restarting fingerprintd
 **  Ziqing.guo      2017/08/31      add goodix 3268,5288
 **  Ziqing.guo      2017/09/11      add gf_cmd_wakelock
 **  Ran.Chen        2017/11/30      add vreg_step for goodix_fp
 **  Ran.Chen        2017/12/07      remove power_off in release for Power supply timing
 **  Ran.Chen        2018/01/29      modify for fp_id, Code refactoring
 ************************************************************************************/
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/init.h>
#include <linux/module.h>
#include <linux/ioctl.h>
#include <linux/fs.h>
#include <linux/device.h>
#include <linux/input.h>
#include <linux/clk.h>
#include <linux/err.h>
#include <linux/list.h>
#include <linux/errno.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/compat.h>
#include <linux/delay.h>
#include <asm/uaccess.h>
#include <linux/ktime.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/gpio.h>
#include <linux/regulator/consumer.h>
#include <linux/of_gpio.h>
#include <linux/timer.h>
#include <linux/notifier.h>
#include <linux/fb.h>
#include <linux/pm_qos.h>
#include <linux/cpufreq.h>
#include "../include/wakelock.h"
#include "gf_spi.h"
#include "../include/oppo_fp_common.h"
#include <linux/platform_device.h>

#define WAKELOCK_HOLD_TIME 500 /* in ms */
#define SENDCMD_WAKELOCK_HOLD_TIME 1000 /* in ms */

#define GF_SPIDEV_NAME "goodix,goodix_fp"
/*device name after register in charater*/
#define GF_DEV_NAME "goodix_fp"
#define GF_INPUT_NAME "qwerty"

#define CHRD_DRIVER_NAME "goodix_fp_spi"
#define CLASS_NAME "goodix_fp"

static int gf_major;
static LIST_HEAD(device_list);
static DEFINE_MUTEX(device_list_lock);
static struct wake_lock fp_wakelock;
static struct wake_lock gf_cmd_wakelock;
static struct gf_dev gf;

static const struct gf_key_map maps[] = {
	{ EV_KEY, GF_KEY_INPUT_HOME },
	{ EV_KEY, GF_KEY_INPUT_MENU },
	{ EV_KEY, GF_KEY_INPUT_BACK },
	{ EV_KEY, GF_KEY_INPUT_POWER },
#if defined(SUPPORT_NAV_EVENT)
	{ EV_KEY, GF_NAV_INPUT_UP },
	{ EV_KEY, GF_NAV_INPUT_DOWN },
	{ EV_KEY, GF_NAV_INPUT_RIGHT },
	{ EV_KEY, GF_NAV_INPUT_LEFT },
	{ EV_KEY, GF_KEY_INPUT_CAMERA },
	{ EV_KEY, GF_NAV_INPUT_CLICK },
	{ EV_KEY, GF_NAV_INPUT_DOUBLE_CLICK },
	{ EV_KEY, GF_NAV_INPUT_LONG_PRESS },
	{ EV_KEY, GF_NAV_INPUT_HEAVY },
#endif
};

static void gf_enable_irq(struct gf_dev *gf_dev)
{
	if (gf_dev->irq_enabled) {
		pr_warn("IRQ has been enabled.\n");
	} else {
		enable_irq(gf_dev->irq);
		gf_dev->irq_enabled = 1;
	}
}

static void gf_disable_irq(struct gf_dev *gf_dev)
{
	if (gf_dev->irq_enabled) {
		gf_dev->irq_enabled = 0;
		disable_irq(gf_dev->irq);
	} else {
		pr_warn("IRQ has been disabled.\n");
	}
}

static void nav_event_input(struct gf_dev *gf_dev, gf_nav_event_t nav_event)
{
	uint32_t nav_input = 0;

	switch (nav_event) {
	case GF_NAV_FINGER_DOWN:
		pr_debug("%s nav finger down\n", __func__);
		break;

	case GF_NAV_FINGER_UP:
		pr_debug("%s nav finger up\n", __func__);
		break;

	case GF_NAV_DOWN:
		nav_input = GF_NAV_INPUT_DOWN;
		pr_debug("%s nav down\n", __func__);
		break;

	case GF_NAV_UP:
		nav_input = GF_NAV_INPUT_UP;
		pr_debug("%s nav up\n", __func__);
		break;

	case GF_NAV_LEFT:
		nav_input = GF_NAV_INPUT_LEFT;
		pr_debug("%s nav left\n", __func__);
		break;

	case GF_NAV_RIGHT:
		nav_input = GF_NAV_INPUT_RIGHT;
		pr_debug("%s nav right\n", __func__);
		break;

	case GF_NAV_CLICK:
		nav_input = GF_NAV_INPUT_CLICK;
		pr_debug("%s nav click\n", __func__);
		break;

	case GF_NAV_HEAVY:
		nav_input = GF_NAV_INPUT_HEAVY;
		pr_debug("%s nav heavy\n", __func__);
		break;

	case GF_NAV_LONG_PRESS:
		nav_input = GF_NAV_INPUT_LONG_PRESS;
		pr_debug("%s nav long press\n", __func__);
		break;

	case GF_NAV_DOUBLE_CLICK:
		nav_input = GF_NAV_INPUT_DOUBLE_CLICK;
		pr_debug("%s nav double click\n", __func__);
		break;

	default:
		pr_warn("%s unknown nav event: %d\n", __func__, nav_event);
		break;
	}

	if ((nav_event != GF_NAV_FINGER_DOWN) &&
	    (nav_event != GF_NAV_FINGER_UP)) {
		input_report_key(gf_dev->input, nav_input, 1);
		input_sync(gf_dev->input);
		input_report_key(gf_dev->input, nav_input, 0);
		input_sync(gf_dev->input);
	}
}

static irqreturn_t gf_irq(int irq, void *handle)
{
#if defined(GF_NETLINK_ENABLE)
	char msg = GF_NET_EVENT_IRQ;
	wake_lock_timeout(&fp_wakelock, msecs_to_jiffies(WAKELOCK_HOLD_TIME));
	sendnlmsg(&msg);
#elif defined(GF_FASYNC)
	struct gf_dev *gf_dev = &gf;
	if (gf_dev->async)
		kill_fasync(&gf_dev->async, SIGIO, POLL_IN);
#endif

	return IRQ_HANDLED;
}

static int irq_setup(struct gf_dev *gf_dev)
{
	int status;

	status = request_threaded_irq(gf_dev->irq, NULL, gf_irq,
				      IRQF_TRIGGER_RISING | IRQF_ONESHOT, "gf",
				      gf_dev);
	if (status)
		return status;
	status = enable_irq_wake(gf_dev->irq);
	if (status) {
		free_irq(gf_dev->irq, gf_dev);
		return status;
	}
	gf_dev->irq_enabled = true;
	return 0;
}

static void irq_cleanup(struct gf_dev *gf_dev)
{
	disable_irq_wake(gf_dev->irq);
	free_irq(gf_dev->irq, gf_dev);
	gf_dev->irq_enabled = false;
}

static void gf_kernel_key_input(struct gf_dev *gf_dev, struct gf_key *gf_key)
{
	uint32_t key_input = 0;
	if (GF_KEY_HOME == gf_key->key) {
		key_input = GF_KEY_INPUT_HOME;
	} else if (GF_KEY_POWER == gf_key->key) {
		key_input = GF_KEY_INPUT_POWER;
	} else if (GF_KEY_CAMERA == gf_key->key) {
		key_input = GF_KEY_INPUT_CAMERA;
	} else {
		/* add special key define */
		key_input = gf_key->key;
	}
	pr_info("%s: received key event[%d], key=%d, value=%d\n", __func__,
		key_input, gf_key->key, gf_key->value);

	if ((GF_KEY_POWER == gf_key->key || GF_KEY_CAMERA == gf_key->key) &&
	    (gf_key->value == 1)) {
		input_report_key(gf_dev->input, key_input, 1);
		input_sync(gf_dev->input);
		input_report_key(gf_dev->input, key_input, 0);
		input_sync(gf_dev->input);
	}

	if (GF_KEY_HOME == gf_key->key) {
		input_report_key(gf_dev->input, key_input, gf_key->value);
		input_sync(gf_dev->input);
	}
}

static long gf_do_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	struct gf_dev *gf_dev = &gf;
	struct gf_key gf_key;
#if defined(SUPPORT_NAV_EVENT)
	gf_nav_event_t nav_event = GF_NAV_NONE;
#endif
	int retval = 0;
	u8 netlink_route = NETLINK_TEST;
	struct gf_ioc_chip_info info;

	if (_IOC_TYPE(cmd) != GF_IOC_MAGIC)
		return -ENODEV;

	if (_IOC_DIR(cmd) & _IOC_READ)
		retval = !access_ok(VERIFY_WRITE, (void __user *)arg,
				    _IOC_SIZE(cmd));
	else if (_IOC_DIR(cmd) & _IOC_WRITE)
		retval = !access_ok(VERIFY_READ, (void __user *)arg,
				    _IOC_SIZE(cmd));
	if (retval)
		return -EFAULT;

	if (gf_dev->device_available == 0) {
		if ((cmd == GF_IOC_ENABLE_POWER) ||
		    (cmd == GF_IOC_DISABLE_POWER)) {
			pr_info("power cmd\n");
		} else {
			pr_info("Sensor is power off currently. \n");
			return -ENODEV;
		}
	}

	switch (cmd) {
	case GF_IOC_INIT:
		pr_debug("%s GF_IOC_INIT\n", __func__);
		if (copy_to_user((void __user *)arg, (void *)&netlink_route,
				 sizeof(u8))) {
			retval = -EFAULT;
			break;
		}
		break;
	case GF_IOC_EXIT:
		pr_debug("%s GF_IOC_EXIT\n", __func__);
		break;
	case GF_IOC_DISABLE_IRQ:
		pr_debug("%s GF_IOC_DISABEL_IRQ\n", __func__);
		gf_disable_irq(gf_dev);
		break;
	case GF_IOC_ENABLE_IRQ:
		pr_debug("%s GF_IOC_ENABLE_IRQ\n", __func__);
		gf_enable_irq(gf_dev);
		break;
	case GF_IOC_RESET:
		pr_info("%s GF_IOC_RESET. \n", __func__);
		gf_hw_reset(gf_dev, 3);
		break;
	case GF_IOC_INPUT_KEY_EVENT:
		if (copy_from_user(&gf_key, (struct gf_key *)arg,
				   sizeof(struct gf_key))) {
			pr_info("Failed to copy input key event from user to kernel\n");
			retval = -EFAULT;
			break;
		}

		gf_kernel_key_input(gf_dev, &gf_key);
		break;
#if defined(SUPPORT_NAV_EVENT)
	case GF_IOC_NAV_EVENT:
		pr_debug("%s GF_IOC_NAV_EVENT\n", __func__);
		if (copy_from_user(&nav_event, (gf_nav_event_t *)arg,
				   sizeof(gf_nav_event_t))) {
			pr_info("Failed to copy nav event from user to kernel\n");
			retval = -EFAULT;
			break;
		}

		nav_event_input(gf_dev, nav_event);
		break;
#endif

	case GF_IOC_ENABLE_SPI_CLK:
	case GF_IOC_DISABLE_SPI_CLK:
		/* The secure world owns SPI on R11s. */
		break;
	case GF_IOC_ENABLE_POWER:
		return gf_power_on(gf_dev);
	case GF_IOC_DISABLE_POWER:
		return gf_power_off(gf_dev);
	case GF_IOC_ENTER_SLEEP_MODE:
		pr_debug("%s GF_IOC_ENTER_SLEEP_MODE\n", __func__);
		break;
	case GF_IOC_GET_FW_INFO:
		pr_debug("%s GF_IOC_GET_FW_INFO\n", __func__);
		break;

	case GF_IOC_REMOVE:
		/* Release the shared IRQ only when the last HAL file closes. */
		break;
	case GF_IOC_CHIP_INFO:
		pr_debug("%s GF_IOC_CHIP_INFO\n", __func__);
		if (copy_from_user(&info, (struct gf_ioc_chip_info *)arg,
				   sizeof(struct gf_ioc_chip_info))) {
			retval = -EFAULT;
			break;
		}
		pr_info("vendor_id : 0x%x\n", info.vendor_id);
		pr_info("mode : 0x%x\n", info.mode);
		pr_info("operation: 0x%x\n", info.operation);
		break;
	case GF_IOC_WAKELOCK_TIMEOUT_ENABLE:
		pr_debug("%s GF_IOC_WAKELOCK_TIMEOUT_ENABLE\n", __func__);
		wake_lock_timeout(&gf_cmd_wakelock,
				  msecs_to_jiffies(SENDCMD_WAKELOCK_HOLD_TIME));
		break;
	case GF_IOC_WAKELOCK_TIMEOUT_DISABLE:
		pr_debug("%s GF_IOC_WAKELOCK_TIMEOUT_DISABLE\n", __func__);
		wake_unlock(&gf_cmd_wakelock);
		break;
	default:
		pr_warn("unsupport cmd:0x%x\n", cmd);
		break;
	}

	return retval;
}

static long gf_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	long ret;

	mutex_lock(&device_list_lock);
	ret = list_empty(&device_list) ? -ENODEV : gf_do_ioctl(filp, cmd, arg);
	mutex_unlock(&device_list_lock);
	return ret;
}

#ifdef CONFIG_COMPAT
static long gf_compat_ioctl(struct file *filp, unsigned int cmd,
			    unsigned long arg)
{
	return gf_ioctl(filp, cmd, (unsigned long)compat_ptr(arg));
}
#endif /*CONFIG_COMPAT*/

static int gf_open(struct inode *inode, struct file *filp)
{
	struct gf_dev *dev;
	int ret = -ENXIO;

	mutex_lock(&device_list_lock);
	list_for_each_entry(dev, &device_list, device_entry) {
		if (dev->devt != inode->i_rdev)
			continue;
		if (!dev->users) {
			ret = irq_setup(dev);
			if (ret)
				break;
		}
		dev->users++;
		filp->private_data = dev;
		ret = nonseekable_open(inode, filp);
		break;
	}
	mutex_unlock(&device_list_lock);
	return ret;
}

static int gf_release(struct inode *inode, struct file *filp)
{
	struct gf_dev *dev = filp->private_data;

	mutex_lock(&device_list_lock);
	if (!--dev->users && !list_empty(&dev->device_entry)) {
		irq_cleanup(dev);
		gpio_set_value_cansleep(dev->reset_gpio, 0);
		/* The HAL can exit without issuing GF_IOC_DISABLE_POWER. */
		if (gf_power_off(dev))
			dev_err(&dev->spi->dev, "Power off failed on close\n");
	}
	mutex_unlock(&device_list_lock);
	return 0;
}

static const struct file_operations gf_fops = {
	.owner = THIS_MODULE,
	/* REVISIT switch to aio primitives, so that userspace
     * gets more complete API coverage.  It'll simplify things
     * too, except for the locking.
     */
	.unlocked_ioctl = gf_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl = gf_compat_ioctl,
#endif /*CONFIG_COMPAT*/
	.open = gf_open,
	.release = gf_release,
#ifdef GF_FASYNC
	.fasync = gf_fasync,
#endif
};

static int goodix_fb_state_chg_callback(struct notifier_block *nb,
					unsigned long val, void *data)
{
	struct gf_dev *gf_dev;
	struct fb_event *evdata = data;
	unsigned int blank;
	char msg = 0;

	if (val != FB_EARLY_EVENT_BLANK)
		return 0;
	pr_info("[info] %s go to the goodix_fb_state_chg_callback value = %d\n",
		__func__, (int)val);
	gf_dev = container_of(nb, struct gf_dev, notifier);
	if (evdata && evdata->data && val == FB_EARLY_EVENT_BLANK && gf_dev) {
		blank = *(int *)(evdata->data);
		switch (blank) {
		case FB_BLANK_POWERDOWN:
			if (READ_ONCE(gf_dev->device_available)) {
				gf_dev->fb_black = 1;
#if defined(GF_NETLINK_ENABLE)
				msg = GF_NET_EVENT_FB_BLACK;
				sendnlmsg(&msg);
#elif defined(GF_FASYNC)
				if (gf_dev->async) {
					kill_fasync(&gf_dev->async, SIGIO,
						    POLL_IN);
				}
#endif
			}
			break;
		case FB_BLANK_UNBLANK:
			if (READ_ONCE(gf_dev->device_available)) {
				gf_dev->fb_black = 0;
#if defined(GF_NETLINK_ENABLE)
				msg = GF_NET_EVENT_FB_UNBLACK;
				sendnlmsg(&msg);
#elif defined(GF_FASYNC)
				if (gf_dev->async) {
					kill_fasync(&gf_dev->async, SIGIO,
						    POLL_IN);
				}
#endif
			}
			break;
		default:
			pr_info("%s defalut\n", __func__);
			break;
		}
	}
	return NOTIFY_OK;
}

static struct notifier_block goodix_noti_block = {
	.notifier_call = goodix_fb_state_chg_callback,
};

static struct class *gf_class;

static int gf_probe(struct platform_device *pdev)
{
	struct gf_dev *dev = &gf;
	struct device *chardev;
	int type = get_fpsensor_type();
	int i, ret;

	if (type < 0)
		return type;
	if (type != FP_GOODIX_3268 && type != FP_GOODIX_5288)
		return -ENODEV;

	mutex_lock(&device_list_lock);
	if (dev->users || !list_empty(&device_list)) {
		ret = -EBUSY;
		goto unlock;
	}
	dev->spi = pdev;
	dev->device_available = false;
	dev->fb_black = 0;
	ret = gf_parse_dts(dev);
	if (ret)
		goto unlock;

	dev->input = devm_input_allocate_device(&pdev->dev);
	if (!dev->input) {
		ret = -ENOMEM;
		goto unlock;
	}
	for (i = 0; i < ARRAY_SIZE(maps); i++)
		input_set_capability(dev->input, maps[i].type, maps[i].code);

	dev->input->name = GF_INPUT_NAME;
	ret = input_register_device(dev->input);
	if (ret)
		goto unlock;

	dev->notifier = goodix_noti_block;
	ret = fb_register_client(&dev->notifier);
	if (ret)
		goto unlock;

	wake_lock_init(&fp_wakelock, WAKE_LOCK_SUSPEND, "fp_wakelock");
	wake_lock_init(&gf_cmd_wakelock, WAKE_LOCK_SUSPEND, "gf_cmd_wakelock");
	dev->devt = MKDEV(gf_major, 0);
	chardev = device_create(gf_class, &pdev->dev, dev->devt, dev,
				GF_DEV_NAME);
	if (IS_ERR(chardev)) {
		ret = PTR_ERR(chardev);
		wake_lock_destroy(&gf_cmd_wakelock);
		wake_lock_destroy(&fp_wakelock);
		fb_unregister_client(&dev->notifier);
		goto unlock;
	}
	list_add(&dev->device_entry, &device_list);
unlock:
	mutex_unlock(&device_list_lock);
	return ret;
}

static int gf_remove(struct platform_device *pdev)
{
	struct gf_dev *dev = &gf;

	mutex_lock(&device_list_lock);
	list_del_init(&dev->device_entry);
	device_destroy(gf_class, dev->devt);
	fb_unregister_client(&dev->notifier);
	if (dev->users)
		irq_cleanup(dev);
	if (gf_power_off(dev))
		dev_err(&pdev->dev, "Cannot disable sensor supply\n");
	wake_lock_destroy(&gf_cmd_wakelock);
	wake_lock_destroy(&fp_wakelock);
	mutex_unlock(&device_list_lock);
	return 0;
}

static const struct of_device_id gx_match_table[] = {
	{ .compatible = GF_SPIDEV_NAME },
	{},
};

static struct platform_driver gf_driver = {
	.driver = {
		.name = GF_DEV_NAME,
		.of_match_table = gx_match_table,
	},
	.probe = gf_probe,
	.remove = gf_remove,
};

static int __init gf_init(void)
{
	int ret;

	ret = register_chrdev(0, CHRD_DRIVER_NAME, &gf_fops);
	if (ret < 0)
		return ret;
	gf_major = ret;

	gf_class = class_create(THIS_MODULE, CLASS_NAME);
	if (IS_ERR(gf_class)) {
		ret = PTR_ERR(gf_class);
		goto unregister_chrdev;
	}

	ret = netlink_init();
	if (ret)
		goto destroy_class;

	ret = platform_driver_register(&gf_driver);
	if (!ret)
		return 0;

	netlink_exit();
destroy_class:
	class_destroy(gf_class);
unregister_chrdev:
	unregister_chrdev(gf_major, CHRD_DRIVER_NAME);
	return ret;
}
late_initcall(gf_init);

static void __exit gf_exit(void)
{
	platform_driver_unregister(&gf_driver);
	netlink_exit();
	class_destroy(gf_class);
	unregister_chrdev(gf_major, CHRD_DRIVER_NAME);
}
module_exit(gf_exit);

MODULE_AUTHOR("Jiangtao Yi, <yijiangtao@goodix.com>");
MODULE_AUTHOR("Jandy Gou, <gouqingsong@goodix.com>");
MODULE_DESCRIPTION("goodix fingerprint sensor device driver");
MODULE_LICENSE("GPL");
