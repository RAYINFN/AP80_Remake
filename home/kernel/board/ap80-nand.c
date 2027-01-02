// SPDX-License-Identifier: GPL-2.0+
/* AP80 X1000E SFC: read-only transport for kernel and RAM monitor.
 * One standard SPI phase, CPU receive only, inherited clocks and pins.
 */
#ifdef AP80_MONITOR
#include <common.h>
#include <asm/io.h>
#include <asm/arch/base.h>
#include <errno.h>
#include <u-boot/crc.h>
#define report printf
#define yield_page() do { } while (0)
#else
#include <linux/init.h>
#include <linux/io.h>
#include <linux/delay.h>
#include <linux/crc32.h>
#include <linux/sched.h>
#include <soc/base.h>
#define SFC_BASE CKSEG1ADDR(SFC_IOBASE)
#define CPM_BASE CKSEG1ADDR(CPM_IOBASE)
#define GPIO_BASE CKSEG1ADDR(GPIO_IOBASE)
#define report pr_info
#define yield_page() cond_resched()
#endif

#define NAND_PAGE 2048U
#define KERNEL_ROW (0x300000U / NAND_PAGE)
#define WINDOW 0x400000U
#define PA_SFC 0xfc000000U
#define REG(base, offset) ((void *)((unsigned long)(base) + (offset)))
#define rd(off) readl(REG(SFC_BASE, off))
#define wr(off, val) writel((val), REG(SFC_BASE, off))

struct nand_part {
	u32 key;
	const char *name;
	u32 pages, oob;
	const char *ecc;
};

static const struct nand_part ap80_parts[] = {
#include "nand.inc"
};

static const struct nand_part *match_id(u32 key)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(ap80_parts); i++)
		if (ap80_parts[i].key == key)
			return &ap80_parts[i];
	return NULL;
}

/* ID bytes in wire order. Some GigaDevice keys in the stock list omit C8. */
static const struct nand_part *decode_id(const u8 *id)
{
	u32 key = id[0] * 256 + id[1];

	if (id[0] == 0xc8 && (id[1] == 0xb1 || id[1] == 0xb2) && id[2] == 0x48)
		key = id[1] * 256 + id[2];
	if (key == 0xefaa && id[2] != 0x21)
		return NULL;
	return match_id(key);
}

#define ROOT_ROW (0x1000000U / NAND_PAGE)
#ifndef AP80_MONITOR
static bool root_mode;
#endif
#ifdef AP80_CHAIN
static u32 slot_start, slot_end;
#endif
static int allowed_row(u32 row)
{
#ifndef AP80_MONITOR
	if (root_mode)
		return row >= ROOT_ROW && row < ROOT_ROW + 0x4000000U / NAND_PAGE;
#endif
#ifdef AP80_CHAIN
	return row >= slot_start && row < slot_end;
#else
	return row >= KERNEL_ROW && row < KERNEL_ROW + WINDOW / NAND_PAGE;
#endif
}

static int allowed_length(u32 bytes)
{
#ifndef AP80_MONITOR
	if (root_mode && (bytes == NAND_PAGE + 64 || bytes == NAND_PAGE + 128))
		return 1;
#endif
#ifdef AP80_CHAIN
	if (bytes == NAND_PAGE + 64 || bytes == NAND_PAGE + 128)
		return 1;
#endif
	return bytes == NAND_PAGE;
}

static int transfer(u8 opcode, u32 addr, unsigned int width, u32 *dest, u32 bytes)
{
	u32 status, conf, i, count, remaining = (bytes + 3) / 4;
	u32 threshold = remaining >= 16 ? 16 : 1;
	unsigned int limit = 4000;

	/* No arbitrary command, write phase, feature change, erase or reset. */
	if (!((opcode == 0x9f && width <= 1 && !addr && bytes == 4) ||
	      (opcode == 0x0f && width == 1 && (addr == 0xc0 || addr == 0xb0) && bytes == 1) ||
	      (opcode == 0x13 && width == 3 && !bytes && allowed_row(addr)) ||
	      (opcode == 0x03 && width == 3 && !addr && allowed_length(bytes))))
		return -EINVAL;
	if ((bytes && !dest) || (rd(0x68) & 0x60))
		return -EBUSY;
	conf = opcode | (1U << 24) | (width << 26) | (bytes ? 1U << 16 : 0);
	wr(0x64, 4); /* flush FIFO */
	wr(0x6c, 31);
	wr(0x00, (rd(0x00) & 7) | 8 | (threshold << 7));
	wr(0x14, conf);
	wr(0x30, addr);
	wr(0x48, 0);
	wr(0x2c, bytes);
	wr(0x64, 1);
	while (limit--) {
		status = rd(0x68);
		if (status & 3)
			return -EIO;
		if ((status & 4) && remaining) {
			wr(0x6c, 4);
			count = (status >> 16) & 127;
			if (count < threshold || remaining < threshold)
				return -EIO;
			for (i = 0; i < threshold; i++)
				*dest++ = rd(0x1000);
			remaining -= threshold;
			continue;
		}
		if ((status & 0x70) == 0x10) {
			if (remaining || (status & 0x7f0000))
				return -EIO;
			wr(0x6c, 31);
			return 0;
		}
		udelay(1);
	}
	return -ETIMEDOUT;
}

static int read_id(const struct nand_part **part)
{
	u32 raw[2], padded[2];
	const struct nand_part *a, *b;
	int i, ret;

	for (i = 0; i < 2; i++) {
		ret = transfer(0x9f, 0, 0, &raw[i], 4);
		if (ret)
			return ret;
		ret = transfer(0x9f, 0, 1, &padded[i], 4);
		if (ret)
			return ret;
	}
	report("AP80 NAND RDID_le=%08x padded_le=%08x\n", raw[0], padded[0]);
	if (raw[0] != raw[1] || padded[0] != padded[1])
		return -EIO;
	a = decode_id((u8 *)raw);
	b = decode_id((u8 *)padded);
	if (a && b && a != b)
		return -EINVAL;
	*part = a ? a : b;
	return *part ? 0 : -ENODEV;
}

static int ready(u32 *status)
{
	unsigned int i;
	int ret;

	for (i = 0; i < 500; i++) {
		ret = transfer(0x0f, 0xc0, 1, status, 1);
		if (ret || !(*status & 1))
			return ret;
		udelay(4);
	}
	return -ETIMEDOUT;
}

#ifndef AP80_CHAIN
/* Read whole pages from column zero only. 16 address + 8 dummy clocks
 * and 24 zero address bits have identical wire representation here. */
static int read_row(const struct nand_part *part, u32 row, u32 *buf, char *ecc)
{
	u32 status;
	int ret;

	if (row >= part->pages || row < KERNEL_ROW || row >= KERNEL_ROW + WINDOW / NAND_PAGE)
		return -ERANGE;
	ret = transfer(0x13, row, 3, NULL, 0);
	if (ret)
		return ret;
	ret = ready(&status);
	if (ret)
		return ret;
	*ecc = part->ecc[(status >> 4) & (strlen(part->ecc) - 1)];
	if (row == KERNEL_ROW || *ecc == 'X')
		report("AP80 NAND row=%u C0=%02x ecc=%c\n", row, status & 255, *ecc);
	if (*ecc == 'X')
		return -EBADMSG;
	return transfer(0x03, 0, 3, buf, NAND_PAGE);
}

#endif
static u32 image_crc(u32 prev, u8 *buf, u32 len)
{
#ifdef AP80_MONITOR
	return crc32(prev, buf, len);
#else
	return ~crc32_le(~prev, buf, len);
#endif
}

static u32 read_be(const u8 *p)
{
	return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

#ifndef AP80_CHAIN
static int check_image(const struct nand_part *part)
{
	static u32 page[NAND_PAGE / 4];
	u8 *data = (u8 *)page;
	u32 row = KERNEL_ROW, left = 0, skip = 64, crc = 0, expected = 0;
	u32 header_crc, n, config, status, corrected = 0, unknown = 0;
	char ecc;
	int ret;

	ret = ready(&status);
	if (ret)
		return ret;
	ret = transfer(0x0f, 0xb0, 1, &config, 1);
	if (ret)
		return ret;
	report("AP80 NAND key=%04x model=%s pages=%u oob=%u B0=%02x\n",
	       part->key, part->name, part->pages, part->oob, config & 255);
	/* Never enable ECC or switch out of OTP mode ourselves. */
	if ((config & 0x50) != 0x10)
		return -EACCES;
	do {
		ret = read_row(part, row++, page, &ecc);
		if (ret) {
			report("AP80 NAND failed row=%u result=%d\n", row - 1, ret);
			return ret;
		}
		corrected += ecc == 'C';
		unknown += ecc == '?';
		if (skip) {
			header_crc = read_be(data + 4);
			page[1] = 0;
			if (read_be(data) != 0x27051956 || image_crc(0, data, 64) != header_crc)
				return -EBADMSG;
			left = read_be(data + 12);
			expected = read_be(data + 24);
			if (!left || left > WINDOW - 64)
				return -ERANGE;
		}
		n = left < NAND_PAGE - skip ? left : NAND_PAGE - skip;
		crc = image_crc(crc, data + skip, n);
		left -= n;
		skip = 0;
		yield_page();
	} while (left);
	report("AP80 NAND rows=%u corrected=%u unknown=%u payload=%08x expected=%08x\n",
	       row - KERNEL_ROW, corrected, unknown, crc, expected);
	return crc == expected ? 0 : -EBADMSG;
}

#endif
static const u32 saved_regs[] = {0x70, 0, 0x14, 0x30, 0x2c, 0x48};

static int sfc_acquire(u32 *saved)
{
	int i;

	if ((readl(REG(CPM_BASE, 0x20)) & 4) || (readl(REG(CPM_BASE, 0x74)) & (3U << 27)))
		return -EAGAIN;
	if ((readl(REG(GPIO_BASE, 0x10)) | readl(REG(GPIO_BASE, 0x20)) |
	     readl(REG(GPIO_BASE, 0x30)) | ~readl(REG(GPIO_BASE, 0x40))) & PA_SFC)
		return -ENODEV;
	if ((rd(0x68) & 0x7f0060) || (rd(4) & (1U << 15)) || (rd(0x70) & 31) != 31)
		return -EBUSY;
	for (i = 0; i < ARRAY_SIZE(saved_regs); i++)
		saved[i] = rd(saved_regs[i]);
	wr(0x70, 31);
	return 0;
}

static int sfc_release(u32 *saved, int ret)
{
	int i;

	if (rd(0x68) & 0x60) {
		wr(0x64, 2);
		for (i = 0; i < 500 && (rd(0x68) & 0x60); i++)
			udelay(1);
		if (rd(0x68) & 0x60)
			return -ETIMEDOUT;
	}
	wr(0x64, 4);
	wr(0x6c, 31);
	for (i = ARRAY_SIZE(saved_regs) - 1; i >= 0; i--)
		wr(saved_regs[i], saved[i]);
	return ret;
}

#ifdef AP80_CHAIN
#include "chain.inc"
#else
static int ap80_nand_verify(void)
{
	u32 saved[ARRAY_SIZE(saved_regs)];
	const struct nand_part *part;
	int ret;

	ret = sfc_acquire(saved);
	if (ret)
		return ret;
	ret = read_id(&part);
	if (!ret)
		ret = check_image(part);
	return sfc_release(saved, ret);
}

#ifdef AP80_MONITOR
int misc_init_r(void)
{
	int ret = ap80_nand_verify();
	report("AP80 NAND monitor result=%d\n", ret);
	return 0; /* The independent RAM kernel remains the only boot source. */
}
#else
#include "root.inc"
static bool __initdata verify_nand;
static int __init select_nand_test(char *value)
{
	verify_nand = !strcmp(value, "verify");
	root_mode = !strcmp(value, "root");
	return 1;
}
__setup("ap80_nand=", select_nand_test);

static int __init ap80_nand_init(void)
{
	int ret;

	if (root_mode) {
		ret = register_root();
		report("AP80 NAND root result=%d\n", ret);
		return ret;
	}
	if (!verify_nand)
		return 0;
	ret = ap80_nand_verify();
	report("AP80 NAND kernel result=%d\n", ret);
	return ret;
}
device_initcall_sync(ap80_nand_init);
#endif
#endif /* AP80_CHAIN */
