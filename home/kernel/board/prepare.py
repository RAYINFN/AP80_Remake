"""Apply to a private copy of the pinned SDK with the stage 1 CFS patch."""
from pathlib import Path
import shutil
import sys

src = Path(sys.argv[1])
soc = src / 'arch/mips/xburst/soc-x1000'
chip = soc / 'chip-x1000'
here = Path(__file__).resolve().parent

def replace(path, old, new):
    original = path.read_text()
    if original.count(old) != 1:
        raise SystemExit(f"unexpected SDK or already modified: {path}")
    path.write_text(original.replace(old, new))

replace(chip/'Kconfig', 'endchoice', '''config PRODUCT_X1000_AP80
	bool "Hidizs AP80 (RAM bring-up)"
endchoice

if PRODUCT_X1000_AP80
config PRODUCT_NAME
	string
	default "ap80"
config BOARD_NAME
	string
	default "ap80"
endif''')
with (chip/'Makefile').open('a') as f:
    f.write('\nobj-$(CONFIG_PRODUCT_X1000_AP80) += ap80/\n')
board = chip/'ap80'
board.mkdir()
(board/'Makefile').write_text('obj-y += ap80.o ap80-keys.o ap80-slcd.o ap80-panel.o ap80-dma.o ap80-nand.o\n')
for name in ("ap80.c", "ap80-keys.c", "ap80-slcd.c", "ap80-panel.c", "ap80-dma.c", "ap80-nand.c"):
    shutil.copyfile(here/name, board/name)
for name in ('ap80-ro.h', 'root.inc'):
    shutil.copyfile(here/'ubi'/name, board/name)
# Stock mux table specifies PC31 function 1, without the SDK pull flag.
replace(soc/'common/platform.c', '\tUART2_PORTC,', '''#ifdef CONFIG_PRODUCT_X1000_AP80
	{ .name = "uart2-pc", .port = GPIO_PORT_C,
	  .func = GPIO_FUNC_1, .pins = 1U << 31 },
#else
	UART2_PORTC,
#endif''')
replace(src/'arch/mips/Kbuild', 'subdir-ccflags-y := -Werror', 'subdir-ccflags-y := -Wno-error')
# Binutils 2.44 rejects the explicit FPU save/restore instructions in soft-float mode.
with (src/'arch/mips/kernel/Makefile').open('a') as f:
    f.write('\nAFLAGS_r4k_switch.o += -Wa,-mhard-float\n')
# Do not send early printk to another peripheral if UART0 is already active.
replace(soc/'common/serial.c', '''CKSEG1ADDR(UART0_IOBASE);
	int i;
	for(i=0; i < 3; i++) {
		if(base[OFF_LCR])
			break;
		base += UART_OFF;
	}

	if(i < 3) {''', '''CKSEG1ADDR(UART2_IOBASE);
	if (base[OFF_LCR]) {''')
