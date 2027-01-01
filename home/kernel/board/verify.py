"""Extract stock 2.3 board tables or compare the linked X1000 kernel to them."""
from pathlib import Path
import argparse
import gzip
import hashlib
import json
import re
import struct

BASE = 0x80010000
REFERENCE = Path(__file__).with_name('stock.json')


def check(ok, label):
    if not ok:
        raise SystemExit('Mismatch: ' + label)


def string(raw, ptr):
    pos = ptr - BASE
    check(0 <= pos < len(raw), 'kernel pointer')
    return raw[pos:raw.index(b'\0', pos)].decode('ascii')


def buttons(raw, offset):
    rows = []
    for i in range(4):
        row = list(struct.unpack_from('<11I', raw, offset + i * 44))
        row[3] = string(raw, row[3])
        rows.append(row)
    return rows


def mux(raw, offset, count):
    rows = []
    for i in range(count):
        ptr, port, func, mask = struct.unpack_from('<4I', raw, offset + i * 16)
        rows.append([string(raw, ptr), port, func, hex(mask)])
    return rows


def stock(directory):
    # Offsets below apply only to this exact pair of binaries.
    boot = (directory / 'UBOOT.BIN').read_bytes()
    image = (directory / 'UIMAGE.BIN').read_bytes()
    check(hashlib.sha256(boot).hexdigest() ==
          '1c8951713b395b954b84e283c78b68875f6305b7a15267b18051bf59e4f4a866', 'UBOOT')
    check(hashlib.sha256(image).hexdigest() ==
          '8de542123f72d6d839427936f7a20882abf790f553ba27b245174d96da56ec93', 'UIMAGE')
    raw = gzip.decompress(image[64:])
    check(struct.unpack_from('<II', raw, 0x4b7604) == (BASE + 0x4b7530, 4), 'keys')
    count, = struct.unpack_from('<I', raw, 0x4bc3d8)
    devices = []
    for i in range(8):
        name, flags, addr, _, _, _, irq = struct.unpack_from('<20sHH4I', raw, 0x52e144 + i * 40)
        devices.append([name.split(b'\0')[0].decode(), hex(addr), irq])
    mode = struct.unpack_from('<13I', raw, 0x4bcc5c)
    partitions = []
    start = 0
    for i in range(6):
        ptr, size, offset, _, _ = struct.unpack_from('<I4xQQII', raw, 0x4b7f50 + i * 32)
        if offset != 2**64 - 1:
            start = offset
        partitions.append([string(raw, ptr), start, size])
        start += size
    args = re.search(rb'bootargs=([ -~]+)', boot)[1].decode().split()
    return dict(boot_defaults=[arg for arg in args if arg.startswith(('mem=', 'console=', 'init=', 'ubi.', 'root=', 'rootfstype='))],
                bootcmd=re.search(rb'bootcmd=([ -~]+)', boot)[1].decode(),
                buttons=buttons(raw, 0x4b7530), mux=mux(raw, 0x4bc3dc, count),
                i2c=devices, partitions=partitions,
                display=[string(raw, mode[0]), *mode[1:5]])


def verify_nand(raw, table, base):
    # Recreate the generated initializer from linked MIPS o32 structures.
    def text_at(ptr):
        pos = ptr - base
        check(0 <= pos < len(raw), 'NAND string address')
        return raw[pos:raw.index(b'\0', pos)].decode('ascii')

    rows = []
    for index in range(13):
        key, name, pages, oob, states = struct.unpack_from('<5I', raw, table + 20 * index)
        rows.append(f'\t{{ 0x{key:04x}, "{text_at(name)}", {pages}, {oob}, "{text_at(states)}" }},\n')
    check(hashlib.sha256(''.join(rows).encode()).hexdigest() ==
          '25766e2206474733f5d1f4bd6ea0b963ab8e0be938b223948d3fcad6cf24a5f4',
          '13 NAND profiles')
    print('Linked AP80 NAND profiles verified (13)')


def verify_monitor(out):
    symbols = (out / 'src/symbols').read_text()
    match = re.search(r'^([0-9a-f]+) [a-zA-Z] ap80_parts$', symbols, re.M)
    check(match and ' T misc_init_r' in symbols, 'NAND monitor hook')
    verify_nand((out / 'ap80-ram-stage2.bin').read_bytes(),
                int(match[1], 16) - 0x80100000, 0x80100000)


def verify(out):
    ref = json.loads(REFERENCE.read_text())
    raw = (out / 'ap80.bin').read_bytes()
    symbols = {}
    for line in (out / 'ap80/System.map').read_text().splitlines():
        addr, _, name = line.split()[:3]
        symbols[name] = int(addr, 16) - BASE
    check(symbols['_text'] == 0, 'load address')
    verify_nand(raw, symbols['ap80_parts'], BASE)
    check('ap80_nand_init' in symbols, 'NAND init')
    check(symbols['__initcall_init_mtd6'] < symbols['__initcall_ap80_nand_init6s']
          < symbols['__initcall_ubi_init7'], 'MTD, root and UBI initialization order')
    check(['rootfs', 16 << 20, 64 << 20] in ref['partitions'], 'root bounds')
    table = symbols["ap80_program"]
    check(hashlib.sha256(raw[table:table+341*8]).hexdigest() ==
          "042e959290f97e3208026a85f866938a99892fa5d948e4e32571e8f6c0ab7ee0", "SSD2805")
    check("ap80_te_irq" in symbols, "PB19 IRQ")
    check("ap80_dma_te" in symbols and "ap80_dma_test" in symbols, "SLCD DMA")
    for symbol in ("ap80_root_bad", "ap80_root_read", "root_read_page", "ubi_attach_mtd_dev", "ubifs_mount"):
        check(symbol in symbols, symbol)
    for name in ['ap80_init', 'get_board_type', 'jz_uart2_device', 'ap80_keys_probe', 'ap80_key_irq', 'ap80_slcd_show',
                 'evdev_init', 'sysctl_ap80_wakeup']:
        check(name in symbols, name)
    check(struct.unpack_from('<II', raw, symbols['keys']) ==
          (BASE + symbols['buttons'], 4), 'key registration')
    check(buttons(raw, symbols['buttons']) == ref['buttons'], 'buttons')
    count, = struct.unpack_from('<I', raw, symbols['platform_devio_array_size'])
    actual = mux(raw, symbols['platform_devio_array'], count)
    check(count == 1 and actual == [row for row in ref['mux'] if row[0] == 'uart2-pc'], 'mux')
    check(struct.unpack_from('<I', raw, symbols['sysctl_ap80_wakeup'])[0] == 0, 'CFS default')
    check((out / 'ram-init').read_bytes() in raw, 'embedded PID 1')
    print('AP80 linked tables OK: UART2, four keys, CFS off, embedded PID 1')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--stock', action='store_true')
    parser.add_argument('--monitor', action='store_true')
    args = parser.parse_args()
    if args.monitor:
        verify_monitor(args.directory)
    elif args.stock:
        print(json.dumps(stock(args.directory), indent=2))
    else:
        verify(args.directory)
