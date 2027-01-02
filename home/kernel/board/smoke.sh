#!/usr/bin/env bash
# Run just the diagnostic initramfs on the separate Malta kernel.
set -euo pipefail
lab=${1:?board build directory}
malta=${2:?stage 1 Malta directory}
grep -qx CONFIG_MIPS_MALTA=y "$malta/.config"
ram=$lab/ap80/usr/initramfs_data.cpio
size=$(stat -c %s "$ram")
log=$lab/malta-init.log
rc=0
timeout 6 qemu-system-mipsel -M malta -cpu 24Kf -m 64 -smp 1 \
    -kernel "$malta/vmlinux" -device loader,file="$ram",addr=0x800000,force-raw=on \
    -append "console=ttyS0,115200 rdinit=/init rd_start=0x80800000 rd_size=$size" \
    -nographic -vga none -nic none -no-reboot >"$log" 2>&1 || rc=$?
tail -10 "$log"
[[ $rc == 124 ]]
grep -q '^AP80 RAM diagnostics' "$log"
grep -q '^MemTotal:' "$log"
if grep -Eq 'Kernel panic|Oops' "$log"; then exit 1; fi
