#!/usr/bin/env bash
# Build U-Boot proper only. No SPL, NAND writes, persistent environment or flash images.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "${1:?output directory}"
cd "$1"
rev=1060b5162e231fc795d18e481a82536922ed9d82
tarball=${UBOOT_ARCHIVE:-$PWD/uboot.tar.gz}
if [[ ! -f $tarball ]]; then
    curl -fLsS --retry 2 "https://codeload.github.com/Ingenic-community/uboot-xburst/tar.gz/$rev" -o "$tarball"
fi
echo "b76d963bae8a26bdd54ee30e1022f619d0780b09277d3fde393b0fc2a15fdedd  $tarball" | sha256sum -c -
mkdir src
tar xzf "$tarball" -C src --strip-components=1
cd src
source "$here/setup.sh"
export CROSS_COMPILE=mipsel-linux-gnu-
make ap80_ram_config
make -j"${JOBS:-5}" u-boot.bin
"${CROSS_COMPILE}nm" u-boot > symbols
for symbol in do_bootm_linux gunzip jz_serial_init do_iminfo initdram; do
    grep -q " $symbol$" symbols || exit 1
done
if grep -E ' (do_(nand|sfcnand|fastboot|boota|saveenv|mmc|bootm_netbsd|bootm_plan9|bootm_rtems)|sdram_init|pll_init|saveenv)$' symbols; then
    exit 1
fi
if grep -E '^CONFIG_(SPL|CMD_SAVEENV|CMD_NET|MMC|LCD|JZ_SFC|CMD_NAND|USB_GADGET)=' include/autoconf.mk; then
    exit 1
fi
test "$(stat -c %s u-boot.bin)" -le 262144
cp u-boot.bin ../ap80-ram-stage2.bin
cd ..
sha256sum ap80-ram-stage2.bin > SHA256SUMS
if [[ ${NAND_TEST:-off} == monitor || ${NAND_TEST:-off} == chain ]]; then
    python3 "$here/../board/verify.py" --monitor "$PWD"
elif grep -q ' ap80_parts$' src/symbols; then
    echo 'Unexpected NAND monitor' >&2
    exit 1
fi

if [[ ${NAND_TEST:-off} == chain ]]; then
    grep -q ' T sha256_csum_wd$' src/symbols
    python3 "$here/pair.py" "$AP80_LAB" "$PWD"
    sha256sum ap80-lab.uImage >> SHA256SUMS
fi
