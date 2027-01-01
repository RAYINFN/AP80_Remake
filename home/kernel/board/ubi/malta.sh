#!/usr/bin/env bash
# Exercise the production MTD adapter and SDK UBI stack without AP80 hardware.
set -euo pipefail
here=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "${1:?empty output directory}"
cd "$1"
out=$PWD
mkdir malta fixture
printf 'AP80-ROOT-OK\n' >fixture/probe
mkfs.ubifs -m 2048 -e 126976 -c 480 -r fixture -o test.ubifs -x lzo
cat > volume.ini <<END
[rootfs]
mode=ubi
image=test.ubifs
vol_id=0
vol_type=dynamic
vol_name=rootfs
vol_size=32MiB
END
ubinize -o test.ubi -m 2048 -p 128KiB volume.ini
source "$here/prepare-sdk.sh"
sed -i 's/^subdir-ccflags-y := -Werror$/subdir-ccflags-y := -Wno-error/' arch/mips/Kbuild
sed -i '/seq_printf.*Hardware/s/get_board_type()/get_system_type()/' arch/mips/kernel/proc.c
patch -p1 --fuzz=0 < "$here/malta-console.patch"
export KCFLAGS="$KCFLAGS -I$PWD/arch/mips/xburst/core/include -Dcpu_has_mxu=0"
cp "$here"/board/ubi/{ap80-ro.h,fixture.c} drivers/mtd/
cat > drivers/mtd/ap80-data.S <<END
.section .rodata
.balign 4
.global fixture_start, fixture_end
fixture_start:
.incbin "$out/test.ubi"
fixture_end:
END
echo 'obj-y += fixture.o ap80-data.o' >> drivers/mtd/Makefile
cat "$here/malta.config" "$here/board/ubi/config" > "$out/config"
make O="$out/malta" KCONFIG_ALLCONFIG="$out/config" allnoconfig
grep -qx CONFIG_UBIFS_FS=y "$out/malta/.config"
make -j"$jobs" O="$out/malta" vmlinux
bash "$here/board/ubi/boot.sh" "$out/malta"
bash "$here/board/ubi/corrupt.sh" "$out/malta"
