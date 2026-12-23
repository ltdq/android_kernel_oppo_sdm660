/************************************************************************************
 ** File: - SDM660.LA.1.0\android\vendor\oppo_app\fingerprints_hal\drivers\goodix_fp\gf_platform.c
 ** OPPO fingerprint driver
 ** Copyright (C), 2008-2017, OPPO Mobile Comm Corp., Ltd
 **
 ** Description:
 **      goodix fingerprint kernel device driver
 **
 ** Version: 1.0
 ** Date created: 10:10:11,11/24/2017
 ** Author: Chen.ran@Prd.BaseDrv
 ** TAG: BSP.Fingerprint.Basic
 **
 ** --------------------------- Revision History: --------------------------------
 **  <author>        <data>          <desc>
 **  Ran.Chen      2017/11/20      add vreg_step for goodix_fp
 ************************************************************************************/
#include <linux/delay.h>
#include <linux/workqueue.h>
#include <linux/of_gpio.h>
#include <linux/gpio.h>
#include <linux/regulator/consumer.h>
#include <linux/timer.h>
#include <linux/err.h>

#include "gf_spi.h"

#include <linux/platform_device.h>

int gf_parse_dts(struct gf_dev *gf)
{
	struct device *dev = &gf->spi->dev;
	struct device_node *np = dev->of_node;
	int ret;

	gf->ldo = devm_regulator_get(dev, "ldo5");
	if (IS_ERR(gf->ldo))
		return PTR_ERR(gf->ldo);

	ret = regulator_set_voltage(gf->ldo, 2960000, 2960000);
	if (ret)
		return ret;
	ret = regulator_set_load(gf->ldo, 150000);
	if (ret < 0)
		return ret;

	gf->reset_gpio = of_get_named_gpio(np, "goodix,gpio_reset", 0);
	if (gf->reset_gpio < 0)
		return gf->reset_gpio;
	ret = devm_gpio_request_one(dev, gf->reset_gpio, GPIOF_OUT_INIT_LOW,
				    "goodix_reset");
	if (ret)
		return ret;

	gf->irq_gpio = of_get_named_gpio(np, "goodix,gpio_irq", 0);
	if (gf->irq_gpio < 0)
		return gf->irq_gpio;
	ret = devm_gpio_request_one(dev, gf->irq_gpio, GPIOF_IN, "goodix_irq");
	if (ret)
		return ret;

	gf->irq = gpio_to_irq(gf->irq_gpio);
	return gf->irq < 0 ? gf->irq : 0;
}

int gf_power_on(struct gf_dev *gf)
{
	int ret;

	if (gf->device_available)
		return 0;

	ret = regulator_enable(gf->ldo);
	if (ret)
		return ret;
	msleep(30);
	WRITE_ONCE(gf->device_available, true);
	return 0;
}

int gf_power_off(struct gf_dev *gf)
{
	int ret;

	if (!gf->device_available)
		return 0;

	ret = regulator_disable(gf->ldo);
	if (ret)
		return ret;
	WRITE_ONCE(gf->device_available, false);
	msleep(30);
	return 0;
}

int gf_hw_reset(struct gf_dev *gf, unsigned int delay_ms)
{
	gpio_set_value_cansleep(gf->reset_gpio, 0);
	usleep_range(5000, 5500);
	gpio_set_value_cansleep(gf->reset_gpio, 1);
	msleep(delay_ms);
	return 0;
}
