// SPDX-License-Identifier: GPL-2.0
/* First-generation AP80. UART2 and physical keys only, no storage. */
#include <linux/init.h>
#include <linux/input.h>
#include <linux/gpio_keys.h>
#include <linux/platform_device.h>
#include <gpio.h>
#include <mach/platform.h>

#define AP80_KEY(pin, key, label, wake) { \
	.gpio = GPIO_PB(pin), .code = key, .active_low = 1, \
	.desc = label, .type = EV_KEY, .wakeup = wake }

static struct gpio_keys_button buttons[] = {
	AP80_KEY(9, KEY_PLAYPAUSE, "play key", 0),
	AP80_KEY(28, KEY_NEXTSONG, "next song key", 0),
	AP80_KEY(10, KEY_PREVIOUSSONG, "previous song key", 0),
	AP80_KEY(31, KEY_POWER, "power key", 1),
};

static struct gpio_keys_platform_data keys = {
	.buttons = buttons,
	.nbuttons = ARRAY_SIZE(buttons),
};

static struct platform_device key_device = {
	.name = "gpio-keys",
	.id = -1,
	.dev.platform_data = &keys,
};

/* Standby is disabled during RAM bring-up. */
int gpio_ss_table[][2] __initdata = {
	{ GSS_TABLET_END, GSS_TABLET_END }
};

const char *get_board_type(void)
{
	return "ingenic-ap80";
}

static int __init ap80_init(void)
{
	int ret = platform_device_register(&jz_uart2_device);
	if (ret)
		return ret;
	return platform_device_register(&key_device);
}
arch_initcall(ap80_init);
