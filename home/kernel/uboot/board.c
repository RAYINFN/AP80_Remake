// SPDX-License-Identifier: GPL-2.0+
#include <common.h>
#include <asm/io.h>
#include <asm/arch/base.h>

/* Limit relocation to the low 32 MiB until the real memory map is known. */
phys_size_t initdram(int board_type)
{
	return CONFIG_SYS_SDRAM_MAX_TOP - CONFIG_SYS_SDRAM_BASE;
}

int checkboard(void)
{
	puts("Board: AP80 X1000E RAM lab\n");
	printf("AP80 DDR CFG=%08x DMMAP0=%08x DMMAP1=%08x\n",
	       readl(DDRC_BASE + 4), readl(DDRC_BASE + 0x24),
	       readl(DDRC_BASE + 0x28));
	return 0;
}
