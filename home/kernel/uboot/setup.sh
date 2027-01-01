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
case ${NAND_TEST:-off} in
    off) ;;
    root) sed -i '/^#define CONFIG_BOOTARGS /s/"$/ ap80_nand=root ubi.mtd=ap80-root"/' include/configs/ap80.h ;;
    kernel) sed -i '/^#define CONFIG_BOOTARGS /s/"$/ ap80_nand=verify"/' include/configs/ap80.h ;;
    monitor|chain)
        if [[ $NAND_TEST == chain ]]; then
            python3 "$here/pair.py" "${AP80_LAB:?absolute kernel build directory}" --emit-pin board/ingenic/ap80/pin.inc
            echo '#define CONFIG_SHA256 1' >> include/configs/ap80.h
            echo '#define CONFIG_SYS_BOOTM_LEN 0x5f0000' >> include/configs/ap80.h
            echo '#define AP80_CHAIN 1' >> board/ingenic/ap80/board.c
            cp "$here/chain.inc" board/ingenic/ap80/
        fi
        echo '#define CONFIG_MISC_INIT_R 1' >> include/configs/ap80.h
        echo '#define AP80_MONITOR 1' >> board/ingenic/ap80/board.c
        cat "$here/../board/ap80-nand.c" >> board/ingenic/ap80/board.c
        python3 "$here/../board/storage.py" --stock "${AP80_STOCK:-$here/../../../firmware/official/2.3/update.upt}" --emit board/ingenic/ap80/nand.inc
        ;;
    *) echo "Expected NAND_TEST=off, root, kernel, monitor or chain" >&2; exit 1 ;;
esac
