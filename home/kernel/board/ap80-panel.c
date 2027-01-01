// SPDX-License-Identifier: GPL-2.0
/* SSD2805 warm initialization only. The preceding stage owns power, pinmux
 * and LCD clocks. No writes by default and no takeover of a live DMA chain.
 */
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/ktime.h>
#include <linux/io.h>
#include <linux/math64.h>
#include <gpio.h>
#include <soc/base.h>
#include <soc/cpm.h>

#define TE_PIN GPIO_PB(19)
#define MCTRL 0xa4
#define MSTATE 0xa8
#define MDATA 0xac
#define MCFG_NEW 0xb8
#define TE_PERIODS 30

struct panel_op { u32 kind, value; };
static const struct panel_op ap80_program[] __initconst = {
#include "ssd2805.inc"
};

extern int __init ap80_dma_test(void);
static bool __initdata measure, replay, dma_test;
static int __init select_display_test(char *mode)
{
	measure = !strcmp(mode, "te");
	replay = !strcmp(mode, "warm");
	dma_test = !strcmp(mode, "dma");
	return 1;
}
__setup("ap80_display=", select_display_test);

static int __init panel_idle(void __iomem *base)
{
	int i;

	for (i = 0; i < 1000; i++) {
		if (!(readl(base + MSTATE) & BIT(0)))
			return 0;
		udelay(2);
	}
	return -ETIMEDOUT;
}

static int __init panel_write(void __iomem *base)
{
	unsigned int i;
	u32 cfg;

	if ((cpm_inl(CPM_CLKGR) & BIT(23)) || (cpm_inl(CPM_LPCDR) & BIT(26)))
		return -EAGAIN;
	/* SLCD enabled, single mode, register access, parallel 16-bit 8080,
	 * one transfer, conversion disabled. Only accept a prepared panel. */
	cfg = readl(base + MCFG_NEW);
	if ((readl(base) & 0x8000000f) != 0x8000000d ||
	    !(readl(base + 0x30) & BIT(3)) ||
	    (readl(base + MCTRL) & 7) != BIT(2) ||
	    (cfg & 0xff3f) != (2 << 13) ||
	    !gpio_get_value(GPIO_PC(24)) || !gpio_get_value(GPIO_PA(16)) ||
	    !gpio_get_value(GPIO_PB(16)))
		return -EBUSY;
	for (i = 0; i < ARRAY_SIZE(ap80_program); i++) {
		const struct panel_op *op = &ap80_program[i];

		if (panel_idle(base))
			return -ETIMEDOUT;
		if (op->kind == 2) {
			usleep_range(op->value, op->value + 100);
			continue;
		}
		if ((readl(base + MCTRL) & 7) != BIT(2))
			return -EBUSY;
		writel(op->value | (op->kind == 0 ? BIT(30) : 0), base + MDATA);
	}
	return panel_idle(base);
}

struct te_window {
	struct completion done;
	unsigned int edges;
	s64 first, last;
};

static irqreturn_t ap80_te_irq(int irq, void *data)
{
	struct te_window *w = data;

	if (w->edges > TE_PERIODS)
		return IRQ_HANDLED;
	if (!w->edges)
		w->first = ktime_to_ns(ktime_get());
	if (++w->edges == TE_PERIODS + 1) {
		w->last = ktime_to_ns(ktime_get());
		complete(&w->done);
	}
	return IRQ_HANDLED;
}

static int __init ap80_measure_te(void)
{
	struct te_window w = { };
	int irq, ret;

	init_completion(&w.done);
	ret = gpio_request_one(TE_PIN, GPIOF_IN, "ap80-vsync");
	if (ret)
		return ret;
	irq = gpio_to_irq(TE_PIN);
	if (irq < 0) {
		ret = irq;
		goto out;
	}
	ret = request_irq(irq, ap80_te_irq, IRQF_TRIGGER_RISING, "ap80-vsync", &w);
	if (ret)
		goto out;
	wait_for_completion_timeout(&w.done, msecs_to_jiffies(1500));
	free_irq(irq, &w);
	if (w.edges != TE_PERIODS + 1 || w.last <= w.first) {
		pr_warn("AP80 PB19 timeout: %u edges\n", w.edges);
		ret = -ETIMEDOUT;
	} else {
		pr_info("AP80 PB19 %u periods, mean %llu ns\n", TE_PERIODS,
			(unsigned long long)div_u64(w.last - w.first, TE_PERIODS));
	}
out:
	gpio_free(TE_PIN);
	return ret;
}

static int __init ap80_panel_init(void)
{
	void __iomem *ddr = (void __iomem *)DDRC_BASE;
	int ret;

	pr_info("AP80 DDR CFG=%08x DMMAP0=%08x DMMAP1=%08x\n",
		readl(ddr + 4), readl(ddr + 0x24), readl(ddr + 0x28));
	if (dma_test) {
		ret = ap80_dma_test();
		pr_info("AP80 DMA test result %d\n", ret);
		return ret;
	}
	if (replay) {
		ret = panel_write((void __iomem *)CKSEG1ADDR(LCDC_IOBASE));
		pr_info("AP80 SSD2805 warm init result %d\n", ret);
		if (ret)
			return ret;
	}
	return measure || replay ? ap80_measure_te() : 0;
}
late_initcall(ap80_panel_init);
