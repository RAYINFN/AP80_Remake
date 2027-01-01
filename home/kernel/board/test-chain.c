/* SPDX-License-Identifier: GPL-2.0+ */
int main(int argc, char **argv)
{
	unsigned int i;
	FILE *f = fopen(argv[1], "rb");
	assert(f && fread(image, 1, sizeof(image), f) == 2502902);
	fclose(f);
	f = fopen(argv[2], "rb");
	assert(f);
	lab_size = fread(lab, 1, sizeof(lab), f);
	assert(lab_size > BLOCK_ROWS * NAND_PAGE && lab_size < WINDOW);
	fclose(f);
	normal_lab = true;
	for (i = 0; i < ARRAY_SIZE(ap80_parts); i++) {
		u32 key = ap80_parts[i].key;
		u32 raw = 0xff | (key >> 8) << 8 | (key & 255) << 16;
		if (key == 0xefaa) raw |= 0x21000000;
		if (key == 0xb148 || key == 0xb248) raw = (raw & ~255U) | 0xc8;
		reset(raw);
		if (key == 0xc951 || key == 0xbf21) {
			assert(select_slot(stage) == -EACCES && !row);
			continue;
		}
		skip_blocks = 2;
		bad_page = i & 1;
		memset(stage, 0x55, sizeof(stage));
		assert(!select_slot(stage) && !recovery_reads);
		assert(!memcmp(stage, lab, lab_size) && stage[lab_size] == 0x55);
		assert(!allowed_row(row) && regs[0] == 0x88 && regs[0x70/4] == 31);
	}
	skip_blocks = 0;
	reset(0x21aaefff);
	normal_lab = false;
	assert(select_slot(stage) == -EACCES && recovery_reads);
	assert(!memcmp(stage, image, 2502902));
	assert(!misc_init_r() && !selected);
	recovery_lab = true;
	assert(!misc_init_r() && selected == 1);
	assert(!select_slot(stage) && !memcmp(stage, lab, lab_size));
	normal_lab = true;
	skip_blocks = (RECOVERY_ROW - KERNEL_ROW) / BLOCK_ROWS;
	recovery_reads = 0;
	assert(!select_slot(stage) && recovery_reads && !memcmp(stage, lab, lab_size));
	skip_blocks = 0;
	corrupt = 2;
	assert(select_slot(stage) == -EBADMSG);
	corrupt = 0;
	c0 = 0x30;
	assert(select_slot(stage) == -EBADMSG);
	c0 = 0x20;
	assert(select_slot(stage) == -EBADMSG);
	c0 = 0x10;
	assert(!select_slot(stage));
	recovery_reads = 0;
	c0 = 1;
	assert(select_slot(stage) == -ETIMEDOUT && !recovery_reads);
	assert(!misc_init_r() && selected == 1);
	/* Valid CRC with oversized payload must not overrun staging. */
	reset(0x21aaefff);
	lab[12] = 0xff;
	memset(lab + 4, 0, 4);
	u32 crc = image_crc(0, lab, 64);
	for (i = 0; i < 4; i++)
		lab[4 + i] = crc >> (24 - 8 * i);
	assert(select_slot(stage) == -ERANGE);
	reset(0x21aaefff);
	b0 = 0;
	assert(select_slot(stage) == -EACCES && !row);
	puts("Chain: 11 profiles, 2 refusals, bad blocks, normal/recovery, stock rejection, CRC, ECC and timeout passed");
	return 0;
}
