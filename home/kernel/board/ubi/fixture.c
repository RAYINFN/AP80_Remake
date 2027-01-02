// SPDX-License-Identifier: GPL-2.0
#include <linux/init.h>
#include <linux/sched.h>
#include "ap80-ro.h"
extern const u8 fixture_start[], fixture_end[];

/* PEB 1 is bad on page two, PEB 3 on page one. Inject both before data. */
static int fake_fetch(u32 page, u32 *buf, bool marker)
{
	u32 block = page / ROOT_PAGES;
	u32 index = page % ROOT_PAGES;
	u32 offset;

	if (block >= ROOT_BLOCKS)
		return -ERANGE;
	memset(buf, 0xff, ROOT_PAGE + 64);
	if (block == 1 || block == 3) {
		if (!marker)
			return -EIO;
		if (index == (block == 1))
			((u8 *)buf)[ROOT_PAGE] = 0;
		return 0;
	}
	offset = (block - (block > 1) - (block > 3)) * ROOT_ERASE + index * ROOT_PAGE;
	if (offset + ROOT_PAGE <= fixture_end - fixture_start)
		memcpy(buf, fixture_start + offset, ROOT_PAGE);
	return 0;
}

static int __init fake_init(void)
{
	return ap80_root_register(fake_fetch, 64);
}
device_initcall(fake_init);
