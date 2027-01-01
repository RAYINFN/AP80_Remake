"""Recover the AP80 2.3 SLCD program from the supplied firmware, without mounting it."""
from pathlib import Path
import hashlib
import gzip
import struct
import sys

def extract(path):
    if path.is_dir():
        data = (path / 'UIMAGE.BIN').read_bytes()
    else:
        with path.open('rb') as f:
            f.seek(53479424)
            data = f.read(2502902)
    if hashlib.sha256(data).hexdigest() != '8de542123f72d6d839427936f7a20882abf790f553ba27b245174d96da56ec93':
        raise ValueError('expected original AP80 2.3 kernel')
    raw = gzip.decompress(data[64:])
    def words(pos, n):
        return struct.unpack_from(f'<{n}I', raw, pos)
    if (words(0x4bcbcc, 4) != (0x804ccc5c, 0, 0x8000000d, 24)
            or words(0x4bcc64, 2) != (360, 480)
            or words(0x4bcbf0, 6) != (1, 0x804ccc58, 16, 1, 341, 0x804cccc4)
            or words(0x4bcc58, 1) != (0x2c2c2c2c,)):
        raise ValueError('unexpected SLCD platform layout')
    # GPIO request, gpio_to_irq and request_threaded_irq flags (MIPS delay slot).
    if (words(0x9828, 3) != (0x24040033, 0x0c07e9b0, 0x24a5f984)
            or raw[0x45f984:0x45f98e] != b'lcd vsync\0'
            or words(0x9844, 2) != (0x0c07eba4, 0x24040033)
            or words(0x9880, 2) != (0x0c02168d, 0x24070001)):
        raise ValueError('unexpected VSYNC configuration')
    program = raw[0x4bccc4:0x4bccc4 + 341 * 8]
    for kind, value in struct.iter_unpack('<II', program):
        if kind not in (0, 1, 2) or value > (75000 if kind == 2 else 65535):
            raise ValueError('unexpected SSD2805 operation')
    return program

if __name__ == '__main__':
    program = extract(Path(sys.argv[1]))
    Path(sys.argv[2]).write_text(''.join(
        f'\t{{ {kind}, 0x{value:x} }},\n' for kind, value in struct.iter_unpack('<II', program)))
    print('SSD2805 program', hashlib.sha256(program).hexdigest())
