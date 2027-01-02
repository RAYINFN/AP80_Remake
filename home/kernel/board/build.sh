#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "${1:?specify an empty output directory without whitespace}"
cd "$1"
out=$PWD
[[ $out != *[[:space:]]* ]] || exit 1
obj=$out/ap80
mkdir "$obj"
source "$here/prepare-sdk.sh"
python3 "$here/board/prepare.py" "$PWD"
python3 "$here/board/panel.py" "${AP80_STOCK:-$here/../../firmware/official/2.3/update.upt}" "$PWD/arch/mips/xburst/soc-x1000/chip-x1000/ap80/ssd2805.inc"
python3 "$here/board/storage.py" --stock "${AP80_STOCK:-$here/../../firmware/official/2.3/update.upt}" --emit "$PWD/arch/mips/xburst/soc-x1000/chip-x1000/ap80/nand.inc"
mmcc -static -Os -Wall -Werror "$here/board/init.c" -o "$out/ram-init"
cat > "$out/init.list" <<LIST
dir /dev 755 0 0
nod /dev/console 600 0 0 c 5 1
dir /proc 755 0 0
dir /stock 755 0 0
file /init $out/ram-init 755 0 0
LIST
cat "$here/board/ap80.config" "$here/board/ubi/config" > "$out/config"
make O="$obj" KCONFIG_ALLCONFIG="$out/config" allnoconfig
scripts/config --file "$obj/.config" --set-str INITRAMFS_SOURCE "$out/init.list"
make O="$obj" olddefconfig
for flag in MTD MTD_UBI UBIFS_FS UBIFS_FS_LZO UBIFS_FS_ZLIB PRODUCT_X1000_AP80 PREEMPT SERIAL_JZ47XX_CONSOLE SERIAL_JZ47XX_UART2_PC INPUT_EVDEV PROC_SYSCTL DEVTMPFS AP80_CFS_WAKEUP; do
    grep -qx "CONFIG_$flag=y" "$obj/.config" || { echo "Missing $flag"; exit 1; }
done
if grep -E '^CONFIG_(KEYBOARD_GPIO|MTD_NAND|MTD_UBI_FASTMAP|JZ_SFC|MMC|SUSPEND|USB_SUPPORT|CMDLINE_BOOL|PRODUCT_X1000_PHOENIX)=y' "$obj/.config"; then
    exit 1
fi
make -j"$jobs" O="$obj" vmlinux
"${CROSS_COMPILE}objcopy" -O binary -R .note -R .comment -S "$obj/vmlinux" "$out/ap80.bin"
python3 "$here/board/verify.py" "$out"
cd "$out"
sha256sum ap80/vmlinux ap80.bin ap80/.config ram-init > SHA256SUMS
