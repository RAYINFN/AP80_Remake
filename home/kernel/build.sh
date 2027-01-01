#!/usr/bin/env bash
# Produce X1000 compile checks and a separate, emulator-only Malta kernel.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "${1:?specify an empty output directory}"
cd "$1"
out=$PWD
mkdir phoenix malta
source "$here/prepare-sdk.sh"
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
