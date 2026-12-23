/* Copyright (C), 2008-2012, OPPO Mobile Comm Corp., Ltd */

#define VOOC_MCU_STM8S

#include <asm/unaligned.h>
#include <linux/uaccess.h>
#include <linux/proc_fs.h>
#include <linux/i2c.h>
#include <linux/debugfs.h>
#include <linux/gpio.h>
#include <linux/errno.h>
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/interrupt.h>
#include <linux/slab.h>
#include <linux/power_supply.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/bitops.h>
#include <linux/mutex.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/of_regulator.h>
#include <linux/regulator/machine.h>
#include <soc/oppo/device_info.h>
#include "oppo_vooc_fw.h"

#define ERASE_COUNT 192 /*0x8800-0x9FFF*/

#define STM8S_BLOCK_SIZE 32
#define STM8S_RECORD_SIZE (2 + STM8S_BLOCK_SIZE)
#define STM8S_FIRST_ADDR 0x8800
#define STM8S_LAST_ADDR 0x9fe0

static struct oppo_vooc_chip *the_chip;

static int stm8s_select_firmware(struct oppo_vooc_chip *chip)
{
	struct device_node *node = chip->dev->of_node;
	u32 type = VOOC_FW_TYPE_STM8S_4400_ORI, low_temp = 165;
	const u8 *image;
	unsigned int size, off, expected;
	int rc;

	if (!of_property_read_bool(node, "qcom,oppo_batt_4400mv"))
		return -EINVAL;

	/* The stock 16103 and 16118 DTBs omit both optional properties. */
	if (of_find_property(node, "qcom,vooc-fw-type", NULL)) {
		rc = of_property_read_u32(node, "qcom,vooc-fw-type", &type);
		if (rc)
			return rc;
	}
	if (of_find_property(node, "qcom,vooc-low-temp", NULL)) {
		rc = of_property_read_u32(node, "qcom,vooc-low-temp", &low_temp);
		if (rc || low_temp > INT_MAX)
			return -EINVAL;
	}
	chip->vooc_low_temp = low_temp;

	switch (type) {
	case VOOC_FW_TYPE_STM8S_4400_ORI:
		image = Stm8s_firmware_data_4400mv;
		size = sizeof(Stm8s_firmware_data_4400mv);
		break;
	case VOOC_FW_TYPE_STM8S_4400_AVOID_FG_I2C_ERR:
		image = Stm8s_fw_data_4400_avoid_fg_i2c_err;
		size = sizeof(Stm8s_fw_data_4400_avoid_fg_i2c_err);
		break;
	case VOOC_FW_TYPE_STM8S_4400_AVOID_OVER_TEMP:
		image = Stm8s_fw_data_4400_avoid_over_temp;
		size = sizeof(Stm8s_fw_data_4400_avoid_over_temp);
		break;
	default:
		return -EINVAL;
	}

	/* The program is contiguous, followed by a gap and a validity row. */
	if (size < 2 * STM8S_RECORD_SIZE || size % STM8S_RECORD_SIZE ||
	    image[2] != 0x82 || image[size - 2] != 0x55 || image[size - 1] != 0x34)
		return -EINVAL;
	expected = STM8S_FIRST_ADDR;
	for (off = 0; off < size - STM8S_RECORD_SIZE; off += STM8S_RECORD_SIZE) {
		if (expected >= STM8S_LAST_ADDR ||
		    get_unaligned_le16(image + off) != expected)
			return -EINVAL;
		expected += STM8S_BLOCK_SIZE;
	}
	if (get_unaligned_le16(image + off) != STM8S_LAST_ADDR)
		return -EINVAL;

	chip->firmware_data = image;
	chip->fw_data_count = size;
	chip->fw_data_version = image[size - 4];
	return 0;
}

static int stm8s_set_addr(struct i2c_client *client, u16 addr)
{
	u8 data[] = { addr >> 8, addr & 0xff };

	return i2c_smbus_write_i2c_block_data(client, 0x01, sizeof(data), data);
}

static int stm8s_read(struct i2c_client *client, u8 reg, u8 len, u8 *buf)
{
	int rc = i2c_smbus_read_i2c_block_data(client, reg, len, buf);

	if (rc < 0)
		return rc;
	return rc == len ? 0 : -EIO;
}

/* The bootloader auto-increments after each 16-byte read. */
static int stm8s_verify(struct oppo_vooc_chip *chip, bool last)
{
	const u8 *record = chip->firmware_data;
	u8 data[STM8S_BLOCK_SIZE];
	u16 addr = last ? STM8S_LAST_ADDR : STM8S_FIRST_ADDR;
	int count = last ? 1 : chip->fw_data_count / STM8S_RECORD_SIZE - 1;
	int rc, i;

	if (last)
		record += chip->fw_data_count - STM8S_RECORD_SIZE;
	rc = stm8s_set_addr(chip->client, addr);
	if (rc)
		return rc;
	msleep(last ? 2 : 10);

	for (i = 0; i < count; i++) {
		rc = stm8s_read(chip->client, 0x03, 16, data);
		if (rc)
			return rc;
		msleep(2);
		rc = stm8s_read(chip->client, 0x03, 16, data + 16);
		if (rc)
			return rc;
		if (memcmp(record + 2, data, sizeof(data)))
			return -EUCLEAN;
		record += STM8S_RECORD_SIZE;
	}
	return 0;
}

static int stm8s_command(struct i2c_client *client, u8 command)
{
	u8 value = 0;
	int rc;

	rc = i2c_smbus_write_i2c_block_data(client, command, 1, &value);
	if (rc)
		return rc;
	if (command == 0x04)
		msleep(1);
	return stm8s_read(client, command, 1, &value);
}

static int stm8s_write_records(struct oppo_vooc_chip *chip, const u8 *record,
			       size_t count)
{
	int rc, half;

	while (count--) {
		rc = stm8s_set_addr(chip->client, get_unaligned_le16(record));
		if (rc)
			return rc;
		for (half = 0; half < STM8S_BLOCK_SIZE; half += 16) {
			rc = i2c_smbus_write_i2c_block_data(
				chip->client, 0x02, 16, record + 2 + half);
			if (rc)
				return rc;
			rc = stm8s_command(chip->client, 0x05);
			if (rc)
				return rc;
		}
		record += STM8S_RECORD_SIZE;
		msleep(2);
	}
	return 0;
}

static int stm8s_fw_update(struct oppo_vooc_chip *chip)
{
	const u8 *last =
		chip->firmware_data + chip->fw_data_count - STM8S_RECORD_SIZE;
	int i, attempt, rc;

	chip->vooc_fw_check = false;
	for (attempt = 0; attempt < 4; attempt++) {
		for (i = 0; i < ERASE_COUNT; i++) {
			rc = stm8s_set_addr(chip->client,
					    STM8S_FIRST_ADDR + 0x10 * i);
			if (rc)
				goto done;
			rc = stm8s_command(chip->client, 0x04);
			if (rc)
				goto done;
		}
		msleep(10);
		rc = stm8s_write_records(
			chip, chip->firmware_data,
			chip->fw_data_count / STM8S_RECORD_SIZE - 1);
		if (rc)
			goto done;
		rc = stm8s_verify(chip, false);
		if (rc != -EUCLEAN || attempt == 3)
			break;
		chip->mcu_update_ing = false;
		opchg_set_reset_active(chip);
		chip->mcu_update_ing = true;
		msleep(1000);
	}
	if (rc)
		goto done;
	rc = stm8s_write_records(chip, last, 1);
	if (rc)
		goto done;
	rc = stm8s_verify(chip, true);
	if (rc)
		goto done;
	msleep(2);
	rc = stm8s_command(chip->client, 0x06);
	if (!rc) {
		chip->have_updated = true;
		chip->vooc_fw_check = true;
		dev_info(chip->dev, "VOOC MCU firmware updated to %#x\n",
			 chip->fw_data_version);
	}
done:
	if (rc)
		dev_err(chip->dev, "VOOC MCU firmware update failed: %d\n", rc);
	chip->mcu_update_ing = false;
	return rc;
}

static void stm8s_fw_check_then_recover(struct oppo_vooc_chip *chip)
{
	int update_result = 0;

	if (oppo_is_power_off_charging(chip) || oppo_is_charger_reboot(chip)) {
		chip->mcu_update_ing = true;
		update_result = stm8s_fw_update(chip);
		chip->mcu_update_ing = false;
		if (update_result) {
			msleep(30);
			opchg_set_clock_sleep(chip);
			opchg_set_reset_active(chip);
		}
	} else {
		opchg_set_clock_active(chip);
		chip->mcu_boot_by_gpio = true;
		msleep(10);
		opchg_set_reset_active(chip);
		chip->mcu_update_ing = true;
		msleep(2500);
		chip->mcu_boot_by_gpio = false;
		opchg_set_clock_sleep(chip);
		update_result = stm8s_verify(chip, false);
		if (!update_result)
			update_result = stm8s_verify(chip, true);
		if (update_result == -EUCLEAN)
			stm8s_fw_update(chip);
		else if (update_result)
			dev_err(chip->dev,
				"Cannot verify VOOC MCU firmware: %d\n",
				update_result);
		else
			chip->vooc_fw_check = true;
		chip->mcu_update_ing = false;
		msleep(5);
		opchg_set_reset_active(chip);
	}
}

static struct oppo_vooc_operations oppo_stm8s_ops = {
	.fw_update = stm8s_fw_update,
	.fw_check_then_recover = stm8s_fw_check_then_recover,
	.set_switch_mode = opchg_set_switch_mode,
	.eint_regist = oppo_vooc_eint_register,
	.eint_unregist = oppo_vooc_eint_unregister,
	.set_data_active = opchg_set_data_active,
	.set_data_sleep = opchg_set_data_sleep,
	.set_clock_active = opchg_set_clock_active,
	.set_clock_sleep = opchg_set_clock_sleep,
	.get_gpio_ap_data = opchg_get_gpio_ap_data,
	.read_ap_data = opchg_read_ap_data,
	.reply_mcu_data = opchg_reply_mcu_data,
	.reset_fastchg_after_usbout = reset_fastchg_after_usbout,
	.switch_fast_chg = switch_fast_chg,
	.reset_mcu = opchg_set_reset_active,
	.is_power_off_charging = oppo_is_power_off_charging,
	.get_reset_gpio_val = oppo_vooc_get_reset_gpio_val,
	.get_switch_gpio_val = oppo_vooc_get_switch_gpio_val,
	.get_ap_clk_gpio_val = oppo_vooc_get_ap_clk_gpio_val,
};

static void stm8s_shutdown(struct i2c_client *client)
{
	if (!the_chip) {
		return;
	}
	opchg_set_switch_mode(the_chip, NORMAL_CHARGER_MODE);
	msleep(10);
	if (oppo_vooc_get_fastchg_started()) {
		opchg_set_clock_sleep(the_chip);
		msleep(10);
		opchg_set_reset_active(the_chip);
	}
	msleep(80);
	return;
}

static ssize_t vooc_fw_check_read(struct file *filp, char __user *buff,
				  size_t count, loff_t *off)
{
	char checked =
		the_chip && READ_ONCE(the_chip->vooc_fw_check) ? '1' : '0';

	return simple_read_from_buffer(buff, count, off, &checked, 1);
}

static const struct file_operations vooc_fw_check_proc_fops = {
	.read = vooc_fw_check_read,
	.llseek = noop_llseek,
};

static int stm8s_driver_probe(struct i2c_client *client,
			      const struct i2c_device_id *id)
{
	struct oppo_vooc_chip *chip;
	int rc;

	chip = devm_kzalloc(&client->dev, sizeof(*chip), GFP_KERNEL);
	if (!chip) {
		dev_err(&client->dev, "Couldn't allocate memory\n");
		return -ENOMEM;
	}

	chip->client = client;
	chip->dev = &client->dev;
	i2c_set_clientdata(client, chip);

	mutex_init(&chip->pinctrl_mutex);

	if (!i2c_check_functionality(client->adapter, I2C_FUNC_SMBUS_I2C_BLOCK))
		return -EOPNOTSUPP;
	rc = stm8s_select_firmware(chip);
	if (rc) {
		dev_err(chip->dev, "Invalid STM8S image or profile: %d\n", rc);
		return rc;
	}

	chip->vops = &oppo_stm8s_ops;
	rc = oppo_vooc_gpio_dt_init(chip);
	if (rc)
		return rc;
	opchg_set_clock_sleep(chip);
	oppo_vooc_delay_reset_mcu_init(chip);
	rc = oppo_vooc_init(chip);
	if (rc)
		return rc;
	oppo_vooc_fw_update_work_init(chip);
	if (register_device_proc("vooc", "stm8s", "ST"))
		dev_warn(chip->dev,
			 "Cannot register VOOC device information\n");
	the_chip = chip;
	if (!proc_create("vooc_fw_check", 0444, NULL, &vooc_fw_check_proc_fops))
		dev_warn(chip->dev, "Cannot create vooc_fw_check\n");
	chg_debug("stm8s success\n");
	return 0;
}

/**********************************************************
  *
  *   [platform_driver API]
  *
  *********************************************************/
static const struct of_device_id stm8s_match[] = {
	{ .compatible = "oppo,stm8s-fastcg" },
	{},
};

static const struct i2c_device_id stm8s_id[] = {
	{ "stm8s-fastcg", 0 },
	{},
};
MODULE_DEVICE_TABLE(i2c, stm8s_id);

static struct i2c_driver stm8s_i2c_driver = {
        .driver        = {
                .name = "stm8s-fastcg",
                .suppress_bind_attrs = true,
                .owner        = THIS_MODULE,
                .of_match_table = stm8s_match,
        },
        .probe = stm8s_driver_probe,
        .shutdown        = stm8s_shutdown,
        .id_table = stm8s_id,
};

static int __init stm8s_subsys_init(void)
{
	return i2c_add_driver(&stm8s_i2c_driver);
}
subsys_initcall(stm8s_subsys_init);
MODULE_DESCRIPTION("Driver for oppo vooc stm8s fast mcu");
MODULE_LICENSE("GPL v2");
