// SPDX-License-Identifier: GPL-2.0
/* Bounded, opt-in X1000 SLCD test. No periodic task and no LCD IRQ owner. */
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/completion.h>
#include <linux/gpio.h>
#include <linux/ktime.h>
#include <linux/math64.h>
#include <linux/io.h>
#include <gpio.h>
#include <soc/base.h>
#include <soc/cpm.h>

#define WIDTH 360
#define HEIGHT 480
#define WORDS (WIDTH * HEIGHT)
#define TARGET 60
#define PIN_TE GPIO_PB(19)
#define CFG 0x00
#define CTRL 0x30
#define STATE 0x34
#define DA0 0x40
#define FID0 0x48
#define MCTRL 0xa4
#define MSTATE 0xa8
#define MCFG_NEW 0xb8
#define END_FRAME BIT(5)
#define UNDERRUN BIT(2)
#define FRAME_ID 0xa8000000U

struct desc {
	u32 next, buffer, id, cmd, offset, pitch, pos, size;
};

struct surface {
	struct desc command, pixels;
	u32 gram[16];
	u32 data[WORDS];
};

struct run {
	struct completion done;
	void __iomem *base;
	u32 addr[2], original, mode;
	unsigned int edges, sent, finished, skipped;
	s64 first, last;
	int error;
	bool active, stopped;
};

/* JZ FB v13 command -> frame -> command. Descriptor lengths are words. */
static void prepare_surface(struct surface *s, u32 addr, unsigned int index)
{
	unsigned int x, y;

	s->gram[0] = 0x2c2c2c2c;
	s->command = (struct desc) {
		.next = addr + offsetof(struct surface, pixels),
		.buffer = addr + offsetof(struct surface, gram),
		.id = FRAME_ID + 2 + index,
		.cmd = BIT(29) | BIT(26) | 1, .pos = 2,
	};
	s->pixels = (struct desc) {
		.next = addr, .buffer = addr + offsetof(struct surface, data),
		.id = FRAME_ID + index,
		.cmd = BIT(30) | BIT(26) | WORDS,
		.pos = (5U << 27) | BIT(26) | BIT(24),
		.size = 0xff000000U | ((HEIGHT - 1) << 12) | (WIDTH - 1),
	};
	/* Static gradients differ only by the position of a narrow marker. */
	for (y = 0; y < HEIGHT; y++)
		for (x = 0; x < WIDTH; x++)
			s->data[y * WIDTH + x] = (x >> 2) << 16 | (y >> 2) << 8 |
				(x / 4 == 44 + index ? 0xc0 : 0x40);
}

static int check_controller(void __iomem *base)
{
	if ((cpm_inl(CPM_CLKGR) & BIT(23)) || (cpm_inl(CPM_LPCDR) & BIT(26)))
		return -EAGAIN;
	/* New descriptors, enabled, no pending disable, EOF IRQ masked.
	 * Require single DMA mode, GPIO TE, parallel 16-bit bus, one write. */
	if ((readl(base + CFG) & 0x9000000f) != 0x9000000d ||
	    (readl(base + CTRL) & (BIT(13) | BIT(4) | BIT(3))) != BIT(3) ||
	    (readl(base + MCTRL) & 0x1c7) != 0x105 ||
	    (readl(base + MCFG_NEW) & 0xff3e) != 0x4000 ||
	    (readl(base + MSTATE) & 1) || (readl(base + STATE) & UNDERRUN))
		return -EBUSY;
	return 0;
}

static int next_frame(struct run *r)
{
	void __iomem *base = r->base;
	u32 state, mode;

	if ((cpm_inl(CPM_CLKGR) & BIT(23)) || (cpm_inl(CPM_LPCDR) & BIT(26)))
		return -EAGAIN;
	mode = readl(base + MCTRL);
	state = readl(base + STATE);
	if ((mode & ~BIT(1)) != r->mode || (state & UNDERRUN))
		return -EIO;
	if ((mode & BIT(1)) || (readl(base + MSTATE) & 1) ||
	    (r->active && !(state & END_FRAME))) {
		r->skipped++;
		return 0;
	}
	if (r->active) {
		if (readl(base + FID0) != FRAME_ID + ((r->sent - 1) & 1))
			return -EIO;
		r->active = false;
		r->finished++;
		r->last = ktime_to_ns(ktime_get());
	}
	if (r->finished == TARGET)
		return 1;
	if (check_controller(base))
		return -EBUSY;
	/* EOF is write-zero-to-clear. Reject a stale completion. */
	writel(state & ~END_FRAME, base + STATE);
	if (readl(base + STATE) & END_FRAME)
		return -EIO;
	if (!r->sent)
		r->first = ktime_to_ns(ktime_get());
	wmb();
	writel(r->addr[r->sent & 1], base + DA0);
	r->active = true;
	r->sent++;
	writel(mode | BIT(1), base + MCTRL);
	return 0;
}

static irqreturn_t ap80_dma_te(int irq, void *opaque)
{
	struct run *r = opaque;
	int ret;

	if (r->stopped)
		return IRQ_HANDLED;
	r->edges++;
	ret = next_frame(r);
	if (ret || r->edges >= 180) {
		r->stopped = true;
		r->error = ret > 0 ? 0 : (ret ? ret : -ETIMEDOUT);
		complete(&r->done);
	}
	return IRQ_HANDLED;
}

int __init ap80_dma_test(void)
{
	struct platform_device_info info = {
		.name = "ap80-slcd-lab", .id = -1, .dma_mask = DMA_BIT_MASK(32),
	};
	struct platform_device *pdev;
	struct surface *s[2] = { NULL, NULL };
	dma_addr_t addr[2];
	struct run r = { .base = (void __iomem *)CKSEG1ADDR(LCDC_IOBASE) };
	int i, irq, ret;

	BUILD_BUG_ON(sizeof(struct desc) != 32);
	ret = check_controller(r.base);
	if (ret)
		return ret;
	pdev = platform_device_register_full(&info);
	if (IS_ERR(pdev))
		return PTR_ERR(pdev);
	for (i = 0; i < 2; i++) {
		s[i] = dma_alloc_coherent(&pdev->dev, sizeof(*s[i]), &addr[i], GFP_KERNEL);
		if (!s[i]) {
			ret = -ENOMEM;
			goto release;
		}
		if ((addr[i] & 63) || addr[i] > (32U << 20) - sizeof(*s[i])) {
			ret = -ERANGE;
			goto release;
		}
		r.addr[i] = addr[i];
		prepare_surface(s[i], addr[i], i);
	}
	init_completion(&r.done);
	ret = gpio_request_one(PIN_TE, GPIOF_IN, "ap80-dma-te");
	if (ret)
		goto release;
	irq = gpio_to_irq(PIN_TE);
	ret = check_controller(r.base);
	if (!ret && irq < 0)
		ret = irq;
	if (!ret) {
		r.original = readl(r.base + DA0);
		r.mode = readl(r.base + MCTRL);
		ret = request_irq(irq, ap80_dma_te, IRQF_TRIGGER_RISING, "ap80-dma-te", &r);
	}
	if (!ret) {
		wait_for_completion_timeout(&r.done, msecs_to_jiffies(3000));
		free_irq(irq, &r);
		ret = r.stopped ? r.error : -ETIMEDOUT;
	}
	gpio_free(PIN_TE);
	pr_info("AP80 DMA edges=%u sent=%u finished=%u skipped=%u elapsed_us=%llu result=%d\n",
		r.edges, r.sent, r.finished, r.skipped,
		r.finished ? (unsigned long long)div_u64(r.last - r.first, 1000) : 0ULL, ret);
	if (r.sent) {
		/* Never recycle memory still reachable by the bus master. */
		if (!r.active && !check_controller(r.base)) {
			writel(r.original, r.base + DA0);
			if (readl(r.base + DA0) == r.original)
				goto release;
		}
		pr_err("AP80 DMA ownership uncertain, retaining both surfaces until reset\n");
		return ret ? ret : -EIO;
	}
release:
	for (i = 0; i < 2; i++)
		if (s[i])
			dma_free_coherent(&pdev->dev, sizeof(*s[i]), s[i], addr[i]);
	platform_device_unregister(pdev);
	return ret;
}
