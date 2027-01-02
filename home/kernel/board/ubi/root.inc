/* Included only by the AP80 Linux driver. The monitor retains its 4 MiB window. */
#include "ap80-ro.h"

static const struct nand_part *root_chip;

static int root_read_page(u32 page, u32 *buf, bool marker)
{
	u32 saved[ARRAY_SIZE(saved_regs)], status, config;
	int ret;
	char ecc;

	if (!root_chip || page >= ROOT_SIZE / NAND_PAGE)
		return -ERANGE;
	ret = sfc_acquire(saved);
	if (ret)
		return ret;
	ret = ready(&status);
	if (ret)
		goto out;
	ret = transfer(0x0f, 0xb0, 1, &config, 1);
	if (ret)
		goto out;
	if ((config & 0x50) != 0x10) {
		ret = -EACCES;
		goto out;
	}
	ret = transfer(0x13, ROOT_ROW + page, 3, NULL, 0);
	if (ret)
		goto out;
	ret = ready(&status);
	if (ret)
		goto out;
	ecc = root_chip->ecc[(status >> 4) & (strlen(root_chip->ecc) - 1)];
	/* An unreadable data area must not hide a factory marker. */
	if (!marker && (ecc == 'X' || ecc == '?')) {
		ret = ecc == 'X' ? -EBADMSG : -EIO;
		goto out;
	}
	ret = transfer(0x03, 0, 3, buf, NAND_PAGE + (marker ? root_chip->oob : 0));
	if (!ret && !marker && ecc == 'C')
		ret = 1;
out:
	return sfc_release(saved, ret);
}

static int __init register_root(void)
{
	const struct nand_part *part = NULL;
	u32 saved[ARRAY_SIZE(saved_regs)];
	int ret;

	ret = sfc_acquire(saved);
	if (ret)
		return ret;
	ret = read_id(&part);
	ret = sfc_release(saved, ret);
	if (ret)
		return ret;
	if (part->pages < ROOT_ROW + ROOT_SIZE / NAND_PAGE || part->ecc[0] != '0')
		return -EOPNOTSUPP;
	root_chip = part;
	report("AP80 rootfs physical offset=16MiB size=64MiB key=%04x read-only\n", part->key);
	return ap80_root_register(root_read_page, part->oob);
}
