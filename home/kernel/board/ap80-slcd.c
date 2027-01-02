// SPDX-License-Identifier: GPL-2.0
/* Observe bootloader state without changing the clock, pins, DMA or IRQs. */
#include <linux/init.h>
#include <linux/io.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <soc/base.h>
#include <soc/cpm.h>

#define LCD_CTRL  0x30
#define LCD_STATE 0x34
#define LCD_FID0  0x48
#define LCD_CMD0  0x4c
#define SLCD_CTRL 0xa4
#define SLCD_STATE 0xa8

static int ap80_slcd_show(struct seq_file *s, void *unused)
{
	void __iomem *base = (void __iomem *)CKSEG1ADDR(LCDC_IOBASE);
	u32 gate = cpm_inl(CPM_CLKGR);
	u32 pix = cpm_inl(CPM_LPCDR);
	u32 ctrl, state, smart;

	seq_printf(s, "CLKGR=%08x LPCDR=%08x\n", gate, pix);
	if ((gate & BIT(23)) || (pix & BIT(26))) {
		seq_puts(s, "SLCD clock gated or stopped, skipping registers\n");
		return 0;
	}
	ctrl = readl(base + LCD_CTRL);
	state = readl(base + LCD_STATE);
	smart = readl(base + SLCD_CTRL);
	seq_printf(s, "CTRL=%08x STATE=%08x MCTRL=%08x FID0=%08x CMD0=%08x\n",
		   ctrl, state, smart, readl(base + LCD_FID0), readl(base + LCD_CMD0));
	seq_printf(s, "enable=%u dma=%u single=%u te_wait=%u busy=%u eof=%u underrun=%u\n",
		   !!(ctrl & BIT(3)), !!(smart & BIT(0)), !!(smart & BIT(2)),
		   !(smart & BIT(8)), readl(base + SLCD_STATE) & 1,
		   !!(state & BIT(5)), !!(state & BIT(2)));
	return 0;
}

static int ap80_slcd_open(struct inode *inode, struct file *file)
{
	return single_open(file, ap80_slcd_show, NULL);
}

static const struct file_operations ap80_slcd_ops = {
	.open = ap80_slcd_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static int __init ap80_slcd_init(void)
{
	return proc_create("ap80_slcd", 0400, NULL, &ap80_slcd_ops) ? 0 : -ENOMEM;
}
device_initcall(ap80_slcd_init);
