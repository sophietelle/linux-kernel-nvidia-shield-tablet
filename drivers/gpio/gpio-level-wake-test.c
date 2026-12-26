// SPDX-License-Identifier: GPL-2.0
/*
 * Test for tegra_gpio_resume(): wake up with a level interrupt that is still
 * active on resume, by holding a button.
 *
 *   echo gpio-keys > /sys/bus/platform/drivers/gpio-keys/unbind
 *   echo 1 > /sys/module/gpio_level_wake_test/parameters/arm
 *   echo freeze > /sys/power/state     and hold volume down for 3 seconds
 *   cat /sys/module/gpio_level_wake_test/parameters/count
 *
 * It should print 1. If the driver unmasks the interrupt behind the back of the
 * IRQ core, it fires endlessly and the device hangs while resuming.
 */
#include <linux/err.h>
#include <linux/gpio/consumer.h>
#include <linux/gpio/driver.h>
#include <linux/interrupt.h>
#include <linux/moduleparam.h>
#include <linux/sysfs.h>

static unsigned int pin = 135; /* Q7, volume down */
module_param(pin, uint, 0644);
static unsigned int count;
module_param(count, uint, 0444);

static int armed_irq;

/* Like the Wi-Fi driver: turn it off until the cause has been handled */
static irqreturn_t level_wake_irq(int irq, void *data)
{
	disable_irq_nosync(irq);
	count++;
	return IRQ_HANDLED;
}

static int level_wake_arm(const char *val, const struct kernel_param *kp)
{
	struct gpio_device *gdev __free(gpio_device_put) = NULL;
	struct gpio_desc *desc;
	int irq, ret;

	if (armed_irq)
		return -EBUSY;

	gdev = gpio_device_find_by_label("tegra-gpio");
	if (!gdev)
		return -ENODEV;

	desc = gpio_device_get_desc(gdev, pin);
	if (IS_ERR(desc))
		return PTR_ERR(desc);

	irq = gpiod_to_irq(desc);
	if (irq < 0)
		return irq;

	ret = request_irq(irq, level_wake_irq, IRQF_TRIGGER_LOW,
			  "level-wake-test", &count);
	if (ret)
		return ret;

	ret = enable_irq_wake(irq);
	if (ret) {
		free_irq(irq, &count);
		return ret;
	}

	armed_irq = irq;
	return 0;
}

static int level_wake_get(char *buf, const struct kernel_param *kp)
{
	return sysfs_emit(buf, "%d\n", !!armed_irq);
}

static const struct kernel_param_ops level_wake_ops = {
	.set = level_wake_arm,
	.get = level_wake_get,
};
module_param_cb(arm, &level_wake_ops, NULL, 0644);
