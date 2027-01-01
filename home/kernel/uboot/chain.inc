/* SPDX-License-Identifier: GPL-2.0+ */
/* Only the exact paired RAM kernel may replace the preloaded boot source. */
#include <sha256.h>
#define RECOVERY_ROW (0x900000U / NAND_PAGE)
#define BLOCK_ROWS 64U
#ifndef STAGE_ADDR
#define STAGE_ADDR 0x80c00000
#endif
static const u8 lab_digest[SHA256_SUM_LEN] = {
#include "pin.inc"
};

static int chain_page(const struct nand_part *part, u32 row, u32 *page,
		      int marker, char *ecc)
{
	u32 status;
	int ret;

	if (row >= part->pages || !allowed_row(row))
		return -ERANGE;
	ret = transfer(0x13, row, 3, NULL, 0);
	if (!ret)
		ret = ready(&status);
	if (ret)
		return ret;
	*ecc = part->ecc[(status >> 4) & (strlen(part->ecc) - 1)];
	return transfer(0x03, 0, 3, page, NAND_PAGE + (marker ? part->oob : 0));
}

static int load_slot(const struct nand_part *part, u8 *dst, int recovery)
{
	static u32 pages[2][(NAND_PAGE + 128) / 4];
	u32 row, i, total = 0, copied = 0, bad = 0, n, hcrc;
	u32 limit = recovery ? 0x500000U : WINDOW;
	u8 digest[SHA256_SUM_LEN];
	char ecc[2];
	int ret;

	slot_start = recovery ? RECOVERY_ROW : KERNEL_ROW;
	slot_end = recovery ? ROOT_ROW : RECOVERY_ROW;
	for (row = slot_start; row < slot_end; row += BLOCK_ROWS) {
		/* Check both markers before consuming any bytes from a block.
		 * ECC on an actual bad block may be uncorrectable. */
		for (i = 0; i < 2; i++) {
			ret = chain_page(part, row + i, pages[i], 1, &ecc[i]);
			if (ret)
				return ret;
			if (((u8 *)pages[i])[NAND_PAGE] != 0xff)
				break;
		}
		if (i < 2) {
			bad++;
			continue;
		}
		for (i = 0; i < BLOCK_ROWS; i++) {
			u8 *data = (u8 *)pages[i & 1];
			if (i >= 2) {
				ret = chain_page(part, row + i, pages[i & 1], 0, &ecc[i & 1]);
				if (ret)
					return ret;
			}
			if (ecc[i & 1] != '0' && ecc[i & 1] != 'C')
				return -EBADMSG;
			if (!copied) {
				memcpy(dst, data, 64);
				hcrc = read_be(dst + 4);
				memset(dst + 4, 0, 4);
				if (read_be(dst) != 0x27051956 || image_crc(0, dst, 64) != hcrc)
					return -EBADMSG;
				n = read_be(dst + 12);
				if (!n || n > limit - 64)
					return -ERANGE;
				total = n + 64;
			}
			n = total - copied;
			if (n > NAND_PAGE)
				n = NAND_PAGE;
			memcpy(dst + copied, data, n);
			copied += n;
			if (copied == total) {
				if (image_crc(0, dst + 64, total - 64) != read_be(dst + 24))
					return -EBADMSG;
				sha256_csum_wd(dst, total, digest, CHUNKSZ_SHA256);
				report("AP80 slot row=%u bytes=%u bad=%u CRC OK\n",
				       slot_start, total, bad);
				return memcmp(digest, lab_digest, sizeof(digest)) ? -EACCES : 0;
			}
		}
	}
	return -ENOSPC;
}

static int select_slot(u8 *dst)
{
	u32 saved[ARRAY_SIZE(saved_regs)], status, config;
	const struct nand_part *part;
	int ret = sfc_acquire(saved);

	if (ret)
		return ret;
	ret = read_id(&part);
	if (!ret)
		ret = ready(&status);
	if (!ret)
		ret = transfer(0x0f, 0xb0, 1, &config, 1);
	if (!ret && ((config & 0x50) != 0x10 || part->ecc[0] != '0'))
		ret = -EACCES;
	if (!ret) {
		ret = load_slot(part, dst, 0);
		report("AP80 normal result=%d\n", ret);
		if (ret == -EBADMSG || ret == -EACCES || ret == -ERANGE || ret == -ENOSPC) {
			ret = load_slot(part, dst, 1);
			report("AP80 recovery result=%d\n", ret);
		}
	}
	slot_start = slot_end = 0;
	return sfc_release(saved, ret);
}

int misc_init_r(void)
{
	int ret = select_slot((u8 *)STAGE_ADDR);
	if (!ret)
		ret = setenv("bootcmd", "bootm 0x80c00000");
	report("AP80 chain result=%d source=%s\n", ret, ret ? "RAM" : "NAND");
	return 0;
}
