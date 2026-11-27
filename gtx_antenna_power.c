// SPDX-License-Identifier: GPL-2.0-or-later
/* GTMedia GTX Combo terrestrial RF input supply, on existing GTX DTBs. */
#include <linux/gpio/consumer.h>
#include <linux/gpio/machine.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>

#define DRIVER_NAME "gtx-antenna-power"

/* The C21 GTX board description uses periphs offset 64, GPIOA_14 on SM1. */
static struct gpiod_lookup_table antenna_gpio = {
	.dev_id = DRIVER_NAME,
	.table = {
		GPIO_LOOKUP("periphs-banks", 64, "enable", GPIO_ACTIVE_HIGH),
		{ }
	},
};

struct gtx_antenna {
	struct gpio_desc *enable;
	struct proc_dir_entry *frontend;
};

static struct platform_device *antenna_device;

static ssize_t antenna_read(struct file *file, char __user *buf, size_t count, loff_t *pos)
{
	struct gtx_antenna *antenna = PDE_DATA(file_inode(file));
	int on = gpiod_get_value_cansleep(antenna->enable);

	if (on < 0)
		return on;
	return simple_read_from_buffer(buf, count, pos, on ? "on\n" : "off\n", on ? 3 : 4);
}

static ssize_t antenna_write(struct file *file, const char __user *buf, size_t count, loff_t *pos)
{
	struct gtx_antenna *antenna = PDE_DATA(file_inode(file));
	char text[8];
	bool on;

	if (!count || count >= sizeof(text))
		return -EINVAL;
	if (copy_from_user(text, buf, count))
		return -EFAULT;
	text[count] = 0;
	if (!sysfs_streq(text, "on") && !sysfs_streq(text, "off"))
		return -EINVAL;
	on = sysfs_streq(text, "on");
	gpiod_set_value_cansleep(antenna->enable, on);
	return count;
}

static const struct proc_ops antenna_ops = {
	.proc_read = antenna_read,
	.proc_write = antenna_write,
	.proc_lseek = default_llseek,
};

static int antenna_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct proc_dir_entry *slot;
	struct gtx_antenna *antenna = devm_kzalloc(dev, sizeof(*antenna), GFP_KERNEL);

	if (!antenna)
		return -ENOMEM;
	antenna->enable = devm_gpiod_get(dev, "enable", GPIOD_OUT_LOW);
	if (IS_ERR(antenna->enable))
		return dev_err_probe(dev, PTR_ERR(antenna->enable), "antenna supply GPIO\n");
	platform_set_drvdata(pdev, antenna);
	antenna->frontend = proc_mkdir("stb/frontend", NULL);
	if (!antenna->frontend)
		return -ENOMEM;
	slot = proc_mkdir("0", antenna->frontend);
	if (!slot || !proc_create_data("active_antenna_power", 0644, slot, &antenna_ops, antenna)) {
		proc_remove(antenna->frontend);
		return -ENOMEM;
	}
	return 0;
}

static void antenna_shutdown(struct platform_device *pdev)
{
	struct gtx_antenna *antenna = platform_get_drvdata(pdev);

	gpiod_set_value_cansleep(antenna->enable, 0);
}

static int antenna_remove(struct platform_device *pdev)
{
	struct gtx_antenna *antenna = platform_get_drvdata(pdev);

	proc_remove(antenna->frontend);
	antenna_shutdown(pdev);
	return 0;
}

static struct platform_driver antenna_driver = {
	.probe = antenna_probe,
	.remove = antenna_remove,
	.shutdown = antenna_shutdown,
	.driver = { .name = DRIVER_NAME },
};

static int __init antenna_init(void)
{
	int ret;

	if (!of_machine_is_compatible("gtmedia,gtx-combo"))
		return -ENODEV;
	gpiod_add_lookup_table(&antenna_gpio);
	ret = platform_driver_register(&antenna_driver);
	if (ret)
		goto drop_gpio;
	antenna_device = platform_device_register_simple(DRIVER_NAME, PLATFORM_DEVID_NONE, NULL, 0);
	if (!IS_ERR(antenna_device))
		return 0;
	ret = PTR_ERR(antenna_device);
	platform_driver_unregister(&antenna_driver);
drop_gpio:
	gpiod_remove_lookup_table(&antenna_gpio);
	return ret;
}

static void __exit antenna_exit(void)
{
	platform_device_unregister(antenna_device);
	platform_driver_unregister(&antenna_driver);
	gpiod_remove_lookup_table(&antenna_gpio);
}
module_init(antenna_init);
module_exit(antenna_exit);
MODULE_DESCRIPTION("GTX terrestrial antenna supply for Enigma2 frontend 0");
MODULE_LICENSE("GPL");
