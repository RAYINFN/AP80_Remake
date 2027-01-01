#!/usr/bin/env bash
# Produce X1000 compile checks and a separate, emulator-only Malta kernel.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "${1:?specify an empty output directory}"
cd "$1"
out=$PWD
rev=4f1a99e1a644dbc2b8d5cfa47e844decc5b690f0
repo=hx1056211238/ingenic-linux-kernel3.10.14-x1000-v6.0-20170428
archive=${ARCHIVE:-$out/x1000.tar.gz}
if [[ ! -f $archive ]]; then
    curl -fLsS --retry 2 "https://codeload.github.com/$repo/tar.gz/$rev" -o "$archive"
fi
echo "3b2a1bf08b0ae64a385443dbb0bb297d12b4a2924c10719174c01ebbb560b12a  $archive" | sha256sum -c -
mkdir src phoenix malta
tar xzf "$archive" -C src --strip-components=1
cd src
patch -p1 --fuzz=0 < "$here/ap80-cfs.patch"
python3 "$here/check-policy.py" "$PWD"
export ARCH=mips CROSS_COMPILE=mipsel-linux-gnu-
export HOSTCFLAGS="-O2 -fcommon -std=gnu89"
export KCFLAGS="-fno-pie -fno-stack-protector -std=gnu89 -fcommon -Wno-error -Wa,-mno-fix-loongson3-llsc"
gccver=$("${CROSS_COMPILE}gcc" -dumpversion | cut -d. -f1)
[[ $gccver == 14 ]] || { echo 'Expected GCC 14' >&2; exit 1; }
cp include/linux/compiler-gcc{5,14}.h
jobs=${JOBS:-5}
make O="$out/phoenix" phoenix_linux_sfcnand_ubi_defconfig
scripts/config --file "$out/phoenix/.config" -e AP80_CFS_WAKEUP
make O="$out/phoenix" olddefconfig
make -j"$jobs" O="$out/phoenix" kernel/sched/ kernel/sysctl.o
grep -qx CONFIG_SOC_X1000=y "$out/phoenix/.config"
grep -qx CONFIG_AP80_CFS_WAKEUP=y "$out/phoenix/.config"
"${CROSS_COMPILE}nm" "$out/phoenix/kernel/sched/built-in.o" "$out/phoenix/kernel/sysctl.o" > "$out/symbols"
grep ' D sysctl_ap80_wakeup$' "$out/symbols"
grep ' U sysctl_ap80_wakeup$' "$out/symbols"

# Keep all Malta-specific changes out of the Phoenix source tree.
cp -a "$out/src" "$out/malta-src"
cd "$out/malta-src"
sed -i 's/^subdir-ccflags-y := -Werror$/subdir-ccflags-y := -Wno-error/' arch/mips/Kbuild
sed -i '/seq_printf.*Hardware/s/get_board_type()/get_system_type()/' arch/mips/kernel/proc.c
# On Malta the console I/O base must be initialized before early printk.
patch -p1 --fuzz=0 < "$here/malta-console.patch"
export KCFLAGS="$KCFLAGS -I$PWD/arch/mips/xburst/core/include -Dcpu_has_mxu=0"
make O="$out/malta" KCONFIG_ALLCONFIG="$here/malta.config" allnoconfig
grep -qx CONFIG_AP80_CFS_WAKEUP=y "$out/malta/.config"
make -j"$jobs" O="$out/malta" vmlinux
bash "$here/boot.sh" "$out/malta"
