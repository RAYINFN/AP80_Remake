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


# ECC high-nibble classification. '?' is deliberately not a clean result.
ECC = {
    'gd2': '0CXC', 'gd3': '0CCCCCCX', 'gd_partial': '0????CCX',
    'ordinary': '0CX?', 'unknown': '????????',
}
# The historical two-byte keys are preserved even when one byte is a suffix.
POLICY = {
    'c8:f1': 'gd2', 'c8:f2': 'gd2', 'c8:f4': 'gd2', 'c8:d1': 'gd2',
    'ef:aa': 'ordinary', 'b1:48': 'gd3', 'a1:e1': 'gd2',
    'c9:51': 'unknown', 'b2:48': 'gd_partial', '9b:12': 'ordinary',
    'e5:71': 'ordinary', 'bf:21': 'unknown', 'c8:b1': 'gd_partial',
}


def profiles(stock):
    import gzip
    if stock.is_dir():
        image = (stock / 'UIMAGE.BIN').read_bytes()
    else:
        with stock.open('rb') as f:
            f.seek(53479424)
            image = f.read(2502902)
    if hashlib.sha256(image).hexdigest() != '8de542123f72d6d839427936f7a20882abf790f553ba27b245174d96da56ec93':
        raise ValueError('Expected AP80 2.3 kernel')
    raw = gzip.decompress(image[64:])
    table = {}
    for i in range(9):
        vendor, chip, name, page, oob, _, block, size, _, tr, _, _, bits = struct.unpack_from(
            '<IB32s3x10I', raw, 0x4b8010 + i * 80)
        key = f'{vendor:02x}:{chip:02x}'
        record = (page, oob, block, size, tr, bits)
        if table.setdefault(key, record) != record:
            raise ValueError('Conflicting duplicate ' + key)
    devices = inventory(stock)['bootloader_candidates']
    if {d['id'] for d in devices} != set(POLICY) or len(table) != 8:
        raise ValueError('Unexpected NAND set')
    for d in devices:
        key = d['id']
        if key in table:
            if table[key][:4] != (d['page'], d['oob'], d['erase'], d['capacity']):
                raise ValueError('Geometry conflict ' + key)
            d['read_us'], d['column_cmd_bits'] = table[key][4:]
        if key in ('c8:f1', 'c8:f2', 'c8:f4'):
            d['oob'] = 64  # upstream Linux gd5fxgq4xa
        d['ecc_policy'] = POLICY[key]
    return devices


def emit(devices, path):
    rows = []
    for d in devices:
        key = d['id'].replace(':', '')
        states = ECC[d['ecc_policy']]
        rows.append(f'\t{{ 0x{key}, "{d["name"]}", {d["capacity"] // 2048}, '
                    f'{d["oob"]}, "{states}" }},\n')
    path.write_text(''.join(rows))


def identify(devices, jedec, status):
    raw = bytes.fromhex(jedec.replace(':', ' '))
    if len(raw) not in (2, 3):
        raise ValueError('Expected two or three hexadecimal ID bytes')
    if status is not None and not 0 <= status <= 255:
        raise ValueError('C0 must be a byte')
    code = raw.hex(':')
    key = raw[:2].hex(':')
    if code in ('c8:b1:48', 'c8:b2:48'):
        key = raw[1:].hex(':')
    elif len(raw) == 3 and code != 'ef:aa:21':
        key = None
    candidate = next((d for d in devices if d['id'] == key), None)
    result = dict(id=code, candidate=candidate, ecc='unknown')
    if status is None or not candidate:
        return result
    if status & 1:
        result['ecc'] = 'busy'
    elif key != 'ef:aa' or code == 'ef:aa:21':
        states = ECC[POLICY[key]]
        state = states[(status >> 4) & (len(states) - 1)]
        result['ecc'] = {'0': 'clean', 'C': 'corrected', 'X': 'uncorrectable',
                         '?': 'unknown'}[state]
    return result


def parse_log(text, devices):
    result = {}
    rows = re.findall(r'AP80 DDR CFG=([a-fA-F0-9]{8}) DMMAP0=([a-fA-F0-9]{8}) DMMAP1=([a-fA-F0-9]{8})',
                      text)
    if rows:
        result['ddr'] = []
        for row in rows:
            try:
                result['ddr'].append(memory(*(int(x, 16) for x in row)))
            except ValueError as exc:
                result['ddr'].append(dict(raw=row, error=str(exc)))
    captures = []
    current = {}
    for line in text.splitlines():
        if 'AP80 NAND ' not in line and 'AP80 rootfs physical' not in line:
            continue
        fields = dict(re.findall(r'(\w+)=([\w?-]+)', line))
        if 'RDID_le' in fields:
            if current:
                captures.append(current)
            current = {k: bytes.fromhex(fields[k])[::-1].hex(':')
                       for k in ('RDID_le', 'padded_le')}
        if 'key' in fields:
            key = bytes.fromhex(fields['key']).hex(':')
            current['profile'] = next((d for d in devices if d['id'] == key), None)
            if 'B0' in fields:
                current['configuration'] = fields['B0']
        if 'row' in fields:
            current.setdefault('samples', []).append(fields)
        if 'payload' in fields:
            current['crc_match'] = fields['payload'] == fields.get('expected')
            for key in ('rows', 'corrected', 'unknown'):
                current[key] = int(fields[key])
        match = re.search(r'AP80 NAND (kernel|monitor|root) result=(-?\d+)', line)
        if match:
            current.update(stage=match[1], result=int(match[2]))
            captures.append(current)
            current = {}
    if current:
        captures.append(current)
    if captures:
        result['nand'] = captures
    if 'ap80-root' in text or 'AP80 UBIFS' in text:
        root = dict(mounted_read_only='AP80 UBIFS mounted read-only' in text,
                    linuxrc_present='AP80 stock linuxrc entry present' in text,
                    crc_errors=len(re.findall(r'UBIFS error[^\n]*bad CRC', text)))
        pebs = re.search(r'good PEBs: (\d+), bad PEBs: (\d+), corrupted PEBs: (\d+)', text)
        if pebs:
            root.update(zip(('good_pebs', 'bad_pebs', 'corrupt_pebs'), map(int, pebs.groups())))
        result['rootfs'] = root
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stock', type=Path, default=Path(__file__).resolve().parents[3] /
                        'firmware/official/2.3/update.upt')
    parser.add_argument('--log', type=Path)
    parser.add_argument('--id', help='captured NAND ID bytes in hex, without dummy bytes')
    parser.add_argument('--c0', type=lambda x: int(x, 0), help='captured status after page read with ECC enabled')
    parser.add_argument('--emit', type=Path)
    args = parser.parse_args()
    if args.c0 is not None and not args.id:
        parser.error('--c0 requires --id')
    result = inventory(args.stock)
    result['bootloader_candidates'] = profiles(args.stock)
    if args.emit:
        emit(result['bootloader_candidates'], args.emit)
        raise SystemExit
    if args.id:
        try:
            result['capture'] = identify(result['bootloader_candidates'], args.id, args.c0)
        except ValueError as error:
            parser.error(str(error))
    if args.log:
        try:
            decoded = parse_log(args.log.read_text(errors='replace'), result['bootloader_candidates'])
        except (ValueError, KeyError) as error:
            parser.error(f'incomplete AP80 capture: {error}')
        if not decoded:
            parser.error('no AP80 DDR, NAND or UBIFS records')
        result.update(decoded)
    print(json.dumps(result, indent=2))
