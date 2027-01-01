"""Package the RAM-only AP80 kernel as a legacy gzip uImage for the lab monitor."""
import gzip
from pathlib import Path
import re
import struct
import subprocess
import sys
import zlib

lab, monitor = map(Path, sys.argv[1:])
for directory in (lab, monitor):
    subprocess.run(['sha256sum', '-c', 'SHA256SUMS'], cwd=directory, check=True)
subprocess.run([sys.executable, Path(__file__).resolve().parents[1] / 'board/verify.py',
                lab], check=True)
boot = (monitor / 'ap80-ram-stage2.bin').read_bytes()
raw = (lab / 'ap80.bin').read_bytes()
elf = (lab / 'ap80/vmlinux').read_bytes()
if elf[:6] != b'\x7fELF\x01\x01' or struct.unpack_from('<H', elf, 18)[0] != 8:
    raise SystemExit('Expected little-endian MIPS ELF32')
entry, = struct.unpack_from('<I', elf, 24)
load = 0x80010000
source = 0x80600000
if not load <= entry < load + len(raw) < source:
    raise SystemExit('Invalid kernel entry or overlap with compressed input')
if not all(s in boot for s in (b'bootcmd=bootm 0x80600000\0', b'verify=yes\0')):
    raise SystemExit('Wrong monitor boot command')
if not re.search(rb'bootargs=console=ttyS2,115200n8 mem=32M@0x0 rdinit=/init ro( ap80_display=(?:te|dma))?( ap80_nand=(?:verify|root ubi\.mtd=ap80-root))?\0', boot):
    raise SystemExit('Wrong monitor environment')
symbols = (monitor / 'src/symbols').read_text()
if not re.search(r'^80100000 T _start$', symbols, re.M):
    raise SystemExit('Unexpected U-Boot entry')
payload = gzip.compress(raw, mtime=0)
if len(payload) + 64 > 4 * 1024 * 1024:
    raise SystemExit('Kernel exceeds 4 MiB staging window')
# Legacy image, Linux / MIPS / kernel / gzip. No official image header reused.
header = bytearray(struct.pack('>7I4B32s', 0x27051956, 0, 0, len(payload), load,
                               entry, zlib.crc32(payload), 5, 5, 2, 1, b'AP80 RAM lab'))
struct.pack_into('>I', header, 4, zlib.crc32(header))
path = monitor / 'ap80-lab.uImage'
path.write_bytes(header + payload)
subprocess.run([monitor / 'src/tools/mkimage', '-l', path], check=True)
if gzip.decompress(path.read_bytes()[64:]) != raw:
    raise SystemExit('Kernel round trip failed')
