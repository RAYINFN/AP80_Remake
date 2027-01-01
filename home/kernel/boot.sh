#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "${1:?specify the Malta build directory}"
grep -qx CONFIG_MIPS_MALTA=y .config
mmcc -static -Os "$here/init.c" -o test-init
cat > init.list <<'LIST'
dir /dev 755 0 0
nod /dev/console 600 0 0 c 5 1
dir /proc 755 0 0
file /init test-init 755 0 0
LIST
usr/gen_init_cpio init.list > test.cpio
# 3.10 reserves all RAM below the initrd. QEMU's default placement
# at the top of RAM leaves no space for the page map.
size=$(stat -c %s test.cpio)
rc=0
timeout 10 qemu-system-mipsel -M malta -cpu 24Kf -m 64 -smp 1 \
    -kernel vmlinux -device loader,file=test.cpio,addr=0x800000,force-raw=on \
    -append "console=ttyS0,115200 rdinit=/init rd_start=0x80800000 rd_size=$size" \
    -nographic -vga none -nic none -no-reboot >test.log 2>&1 || rc=$?
tail -12 test.log
# PID 1 remains idle after reporting the result.
[[ $rc == 124 ]] && grep -q AP80-CFS-PASS test.log && ! grep -Eq 'FAIL line|Kernel panic|Oops' test.log || exit 1
