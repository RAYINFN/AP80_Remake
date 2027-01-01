/* SPDX-License-Identifier: GPL-2.0 */
/* One physical rootfs partition. UBI, not the reader, maps good PEBs. */
#include <linux/mtd/mtd.h>
#include <linux/mutex.h>
#include <linux/module.h>
#include <linux/bitmap.h>

#define ROOT_BLOCKS 512U
#define ROOT_PAGES 64U
#define ROOT_PAGE 2048U
#define ROOT_ERASE (ROOT_PAGES * ROOT_PAGE)
#define ROOT_SIZE (ROOT_BLOCKS * ROOT_ERASE)

static DEFINE_MUTEX(root_lock);
static DECLARE_BITMAP(root_bad, ROOT_BLOCKS);
static DECLARE_BITMAP(root_checked, ROOT_BLOCKS);
static u32 root_buf[(ROOT_PAGE + 128) / 4];
static int (*root_fetch)(u32 page, u32 *buf, bool marker);

static int root_check(unsigned int block)
{
	unsigned int i;
	int ret;

	if (block >= ROOT_BLOCKS)
		return -EINVAL;
	if (!test_bit(block, root_checked)) {
		for (i = 0; i < 2; i++) {
			ret = root_fetch(block * ROOT_PAGES + i, root_buf, true);
			if (ret < 0)
				return ret;
			if (((u8 *)root_buf)[ROOT_PAGE] != 0xff) {
				set_bit(block, root_bad);
				break;
			}
		}
		set_bit(block, root_checked);
	}
	return !!test_bit(block, root_bad);
}

static int ap80_root_bad(struct mtd_info *mtd, loff_t ofs)
{
	int ret;

	if (ofs < 0 || ofs >= ROOT_SIZE)
		return -EINVAL;
	mutex_lock(&root_lock);
	ret = root_check((u32)ofs / ROOT_ERASE);
	mutex_unlock(&root_lock);
	return ret;
}

static int ap80_root_read(struct mtd_info *mtd, loff_t from, size_t len,
			  size_t *retlen, u_char *dst)
{
	int ret = 0;

	*retlen = 0;
	if (from < 0 || from > ROOT_SIZE || len > ROOT_SIZE - from)
		return -EINVAL;
	mutex_lock(&root_lock);
	while (len) {
		u32 page = (u32)from / ROOT_PAGE;
		u32 off = (u32)from % ROOT_PAGE;
		size_t n = min_t(size_t, len, ROOT_PAGE - off);

		ret = root_check(page / ROOT_PAGES);
		if (ret) {
			if (ret > 0)
				ret = -EIO;
			break;
		}
		ret = root_fetch(page, root_buf, false);
		if (ret < 0) {
			if (ret == -EBADMSG)
				mtd->ecc_stats.failed++;
			break;
		}
		if (ret > 0)
			mtd->ecc_stats.corrected++;
		memcpy(dst, (u8 *)root_buf + off, n);
		len -= n;
		dst += n;
		*retlen += n;
		from += n;
		ret = 0;
		cond_resched();
	}
	mutex_unlock(&root_lock);
	return ret;
}

static struct mtd_info root_mtd = {
	.name = "ap80-root",
	.type = MTD_NANDFLASH,
	.flags = 0,
	.size = ROOT_SIZE,
	.erasesize = ROOT_ERASE,
	.writesize = ROOT_PAGE,
	.writebufsize = ROOT_PAGE,
	.owner = THIS_MODULE,
	._block_isbad = ap80_root_bad,
	._read = ap80_root_read,
};

static int __init ap80_root_register(int (*fetch)(u32, u32 *, bool), u32 oob)
{
	if (oob != 64 && oob != 128)
		return -EINVAL;
	root_fetch = fetch;
	root_mtd.oobsize = oob;
	return mtd_device_register(&root_mtd, NULL, 0);
}
