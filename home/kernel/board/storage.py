"""Read stock NAND metadata and decode X1000E DDR logs without probing flash."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct


def memory(cfg, map0, map1):
    row, col = (cfg >> 11) & 7, (cfg >> 8) & 7
    if ((cfg >> 17) & 7) != 3 or (cfg & 0xc1) != 0x40 or max(row, col) > 4:
        raise ValueError('Expected single CS0 16-bit LPDDR')
    banks = 8 if cfg & 2 else 4
    size = (1 << (12 + row + 8 + col)) * banks * 2
    mask = map0 & 255
    if map0 >> 8 or not mask or (256 - mask) & (255 - mask) or map1 != 0xff00:
        raise ValueError('Unexpected DDR mapping, inspect raw values')
    return dict(rows=12 + row, columns=8 + col, banks=banks,
                geometry_bytes=size, mapped_bytes=(256 - mask) << 24,
                consistent=size == (256 - mask) << 24)


def inventory(stock):
    if stock.is_dir():
        data = (stock / 'UBOOT.BIN').read_bytes()
    else:
        with stock.open('rb') as f:
            f.seek(53125120)
            data = f.read(352960)
    if hashlib.sha256(data).hexdigest() != '1c8951713b395b954b84e283c78b68875f6305b7a15267b18051bf59e4f4a866':
        raise ValueError('Expected original AP80 2.3 UBOOT.BIN')
    devices = []
    for i in range(13):
        vendor, chip, name, page, oob, _, block, _, size = struct.unpack_from(
            '<IB32s3x6I', data, 0x532cc + i * 100)
        devices.append(dict(id=f'{vendor:02x}:{chip:02x}', name=name.rstrip(b'\0').decode(),
                            page=page, oob=oob or None, erase=block, capacity=size))
    embedded = []
    for i in range(3):
        name, length, start = struct.unpack_from('<32sII', data, 0x537e0 + 48 * i)
        embedded.append([name.rstrip(b'\0').decode(), start, length])
    linux = json.loads(Path(__file__).with_name('stock.json').read_text())['partitions']
    for d in devices:
        if any(start % d['erase'] or length % d['erase'] or start + length > d['capacity']
               for name, start, length in linux):
            raise ValueError('Linux partition geometry incompatible with ' + d['name'])
    return dict(bootloader_candidates=devices, embedded_layout=embedded,
                linux_layout=linux, identical=embedded == linux)


def identify(devices, jedec, status):
    # Offline interpretation of already captured READ ID and C0 status bytes.
    # See drivers/mtd/devices/nand_device/{gd,winbond}_nand.c in pinned U-Boot.
    raw = bytes.fromhex(jedec.replace(':', ' '))
    if len(raw) not in (2, 3):
        raise ValueError('Expected two or three hexadecimal ID bytes')
    prefix = raw[:2].hex(':')
    candidate = next((d for d in devices if d['id'] == prefix), None)
    result = dict(id=raw.hex(':'), candidate=candidate, ecc='unknown')
    if status is None or candidate is None:
        return result
    if not 0 <= status <= 255:
        raise ValueError('C0 must be a byte')
    if status & 1:
        result['ecc'] = 'busy'
    elif result['id'] == 'ef:aa:21':
        result['ecc'] = ['clean', 'corrected', 'uncorrectable', 'reserved'][status >> 4 & 3]
    elif result['id'] == 'c8:d1':
        result['ecc'] = ['clean', 'corrected (check F0)', 'uncorrectable', 'corrected'][status >> 4 & 3]
    elif result['id'] == 'c8:b1':
        code = status >> 4 & 7
        result['ecc'] = {0: 'clean', 5: 'corrected', 6: 'corrected', 7: 'uncorrectable'}.get(code, 'unknown')
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stock', type=Path, default=Path(__file__).resolve().parents[3] /
                        'firmware/official/2.3/update.upt')
    parser.add_argument('--log', type=Path)
    parser.add_argument('--id', help='captured NAND ID bytes in hex, without dummy bytes')
    parser.add_argument('--c0', type=lambda x: int(x, 0), help='captured status after page read with ECC enabled')
    args = parser.parse_args()
    if args.c0 is not None and not args.id:
        parser.error('--c0 requires --id')
    result = inventory(args.stock)
    if args.id:
        try:
            result['capture'] = identify(result['bootloader_candidates'], args.id, args.c0)
        except ValueError as error:
            parser.error(str(error))
    if args.log:
        rows = re.findall(r'AP80 DDR CFG=([a-fA-F0-9]{8}) DMMAP0=([a-fA-F0-9]{8}) DMMAP1=([a-fA-F0-9]{8})',
                          args.log.read_text(errors='replace'))
        if not rows:
            parser.error('no AP80 DDR records')
        result['ddr'] = [memory(*(int(x, 16) for x in row)) for row in rows]
    print(json.dumps(result, indent=2))
