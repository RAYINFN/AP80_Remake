#!/usr/bin/env bash
# Change one data byte in a private copy of the Malta test fixture.
set -euo pipefail
cd "${1:?Malta object directory after boot.sh}"
grep -qx CONFIG_MIPS_MALTA=y .config
grep -q AP80-UBI-PASS root.log
python3 - <<'PY'
from pathlib import Path
elf = bytearray(Path('vmlinux').read_bytes())
marker = b'AP80-ROOT-OK\n'
if elf.count(marker) != 1:
    raise SystemExit('Ambiguous or compressed fixture marker')
elf[elf.index(marker)] ^= 1
Path('corrupt.elf').write_bytes(elf)
PY
size=$(stat -c %s test.cpio)
rc=0
timeout 10 qemu-system-mipsel -M malta -cpu 24Kf -m 64 -smp 1 \
    -kernel corrupt.elf -device loader,file=test.cpio,addr=0x1000000,force-raw=on \
    -append "console=ttyS0,115200 rdinit=/init rd_start=0x81000000 rd_size=$size ap80_nand=root ubi.mtd=ap80-root" \
    -nographic -vga none -nic none -no-reboot >corrupt.log 2>&1 || rc=$?
[[ $rc == 124 ]]
grep -q 'AP80 UBIFS mounted read-only' corrupt.log
grep -iE 'UBIFS error.*(crc|corrupt|bad data)' corrupt.log
if grep -Eq 'AP80-UBI-PASS|Kernel panic|Oops|BUG:' corrupt.log; then exit 1; fi
