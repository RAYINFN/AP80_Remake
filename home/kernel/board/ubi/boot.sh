#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
cd "${1:?Malta object directory}"
grep -qx CONFIG_MIPS_MALTA=y .config
mmcc -DAP80_FIXTURE -Wall -Werror -static -Os "$here/init.c" -o test-init
cat > init.list <<'LIST'
dir /dev 755 0 0
nod /dev/console 600 0 0 c 5 1
dir /proc 755 0 0
dir /stock 755 0 0
file /init test-init 755 0 0
LIST
usr/gen_init_cpio init.list > test.cpio
size=$(stat -c %s test.cpio)
rc=0
timeout 10 qemu-system-mipsel -M malta -cpu 24Kf -m 64 -smp 1 \
    -kernel vmlinux -device loader,file=test.cpio,addr=0x1000000,force-raw=on \
    -append "console=ttyS0,115200 rdinit=/init rd_start=0x81000000 rd_size=$size ap80_nand=root ubi.mtd=ap80-root" \
    -nographic -vga none -nic none -no-reboot >root.log 2>&1 || rc=$?
tail -22 root.log
[[ $rc == 124 ]]
grep -q 'AP80-UBI-PASS' root.log
grep -Eq 'bad PEBs: +2([^0-9]|$)' root.log
if grep -Eq 'Kernel panic|Oops|BUG:' root.log; then exit 1; fi
