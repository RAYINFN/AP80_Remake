// SPDX-License-Identifier: GPL-2.0+
#include <common.h>

/* Limit relocation to the low 32 MiB until the real memory map is known. */
phys_size_t initdram(int board_type)
{
	return CONFIG_SYS_SDRAM_MAX_TOP - CONFIG_SYS_SDRAM_BASE;
}

int checkboard(void)
{
	puts("Board: AP80 X1000E RAM lab\n");
	return 0;
}
