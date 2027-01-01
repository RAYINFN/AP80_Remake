// SPDX-License-Identifier: GPL-2.0
/* X1000 on-chip GPIOs only. No polling, workqueues or per-button threads. */
#include <linux/gpio.h>
#include <linux/gpio_keys.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

struct ap80_key {
	struct input_dev *input;
	const struct gpio_keys_button *button;
};

static void ap80_sample(struct ap80_key *key)
{
	const struct gpio_keys_button *b = key->button;

	input_report_key(key->input, b->code, !!gpio_get_value(b->gpio) ^ b->active_low);
	input_sync(key->input);
}

static irqreturn_t ap80_key_irq(int irq, void *data)
{
	ap80_sample(data);
	return IRQ_HANDLED;
}

static int ap80_keys_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct gpio_keys_platform_data *pdata = dev_get_platdata(dev);
	struct input_dev *input;
	struct ap80_key *keys;
	int i, ret;

	if (!pdata || pdata->nbuttons != 4)
		return -EINVAL;
	input = devm_input_allocate_device(dev);
	keys = devm_kzalloc(dev, pdata->nbuttons * sizeof(*keys), GFP_KERNEL);
	if (!input || !keys)
		return -ENOMEM;
	input->name = "AP80 keys";
	input->id.bustype = BUS_HOST;
	for (i = 0; i < pdata->nbuttons; i++) {
		const struct gpio_keys_button *b = &pdata->buttons[i];

		ret = devm_gpio_request_one(dev, b->gpio, GPIOF_IN, b->desc);
		if (ret)
			return ret;
		if (gpio_cansleep(b->gpio))
			return -EINVAL;
		keys[i].input = input;
		keys[i].button = b;
		input_set_capability(input, EV_KEY, b->code);
	}
	ret = input_register_device(input);
	if (ret)
		return ret;
	for (i = 0; i < pdata->nbuttons; i++) {
		const struct gpio_keys_button *b = keys[i].button;
		int irq = gpio_to_irq(b->gpio);

		if (irq < 0)
			return irq;
		ret = devm_request_irq(dev, irq, ap80_key_irq,
				IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING,
				b->desc, &keys[i]);
		if (ret)
			return ret;
		ap80_sample(&keys[i]);
	}
	return 0;
}

static struct platform_driver ap80_keys_driver = {
	.driver = { .name = "ap80-keys" },
	.probe = ap80_keys_probe,
};

static int __init ap80_keys_init(void)
{
	return platform_driver_register(&ap80_keys_driver);
}
device_initcall(ap80_keys_init);
