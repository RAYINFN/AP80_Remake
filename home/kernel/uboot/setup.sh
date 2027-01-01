here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
cp include/linux/compiler-gcc{10,14}.h
echo 'ap80_ram mips xburst ap80 ingenic x1000 ap80' >> boards.cfg
mkdir board/ingenic/ap80
cp board/ingenic/phoenix/{Makefile,config.mk} board/ingenic/ap80/
cp "$here/board.c" board/ingenic/ap80/
cp "$here/ap80.h" include/configs/
sed -i '/^COBJS-y += \(pllsetting\|ddr_set_dll\|..\/ddr_dwc\)\.o/d' arch/mips/cpu/xburst/x1000/Makefile
sed -i '/^CFLAGS :=/a CFLAGS += -fcommon -std=gnu89 -Wno-error -Wa,-mno-fix-loongson3-llsc' config.mk
echo 'HOSTCFLAGS += -fcommon -std=gnu89' >> config.mk
sed -i '/^COBJS-y += clk.o/d' arch/mips/cpu/xburst/x1000/Makefile
sed -i '/^COBJS-y += cmd_boota.o/d' common/Makefile
# Use the tree's integer shifts with the same soft-float ABI as the monitor.
sed -i '/^COBJS-y.*board.o/a COBJS-y += ashldi3.o lshrdi3.o' arch/mips/lib/Makefile
case ${DISPLAY_TEST:-off} in
    off) ;;
    te) sed -i '/^#define CONFIG_BOOTARGS /s/ ro"/ ro ap80_display=te"/' include/configs/ap80.h ;;
    dma) sed -i '/^#define CONFIG_BOOTARGS /s/ ro"/ ro ap80_display=dma"/' include/configs/ap80.h ;;
    *) echo "Expected DISPLAY_TEST=off, te or dma" >&2; exit 1 ;;
esac
