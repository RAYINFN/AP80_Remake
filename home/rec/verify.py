"""Validate AP80 recovery uImage checksums, size and embedded initramfs."""
import gzip
import lzma
from pathlib import Path
import struct
import sys
import zlib

def require(ok, message):
    if not ok:
        raise SystemExit(message)

def unpack(path, stock=False):
    d = Path(path).read_bytes()
    require(len(d) >= 64 and len(d) % 2048 == 0, 'Invalid NAND image size')
    magic, crc, _, size, load, entry, body_crc = struct.unpack_from('>7I', d)
    require((magic, load, entry) == (0x27051956, 0x80010000, 0x803d0d40)
            and d[28:32] == bytes((5, 5, 2, 1)), 'Unexpected recovery header')
    require(zlib.crc32(d[:4]+bytes(4)+d[8:64]) == crc, 'Header CRC mismatch')
    body = d[64:64+size]
    require(len(body) == size and zlib.crc32(body) == body_crc, 'Data CRC mismatch')
    if not stock:
        require(d[32:64].rstrip(b'\0') == b'AP80-Recovery-3' and len(d) < 0x500000
                and not d[64+size:].strip(b'\xff'), 'Unexpected recovery image or padding')
    k = gzip.decompress(body)
    offset = 0x515198
    xz = lzma.LZMADecompressor()
    archive = xz.decompress(k[offset:])
    end = len(k) - len(xz.unused_data)
    require(xz.eof and archive.startswith(b'070701') and b'TRAILER!!!\0' in archive,
            'Invalid recovery archive')
    return k, archive, end

if __name__ == '__main__':
    require(len(sys.argv) in (2, 5), 'Expected IMAGE [STOCK RECOVERY LOGO_WRITER]')
    kernel, archive, end = unpack(sys.argv[1])
    require(b'bin/logo-writer\0' in archive, 'Missing logo writer')
    if len(sys.argv) == 5:
        original, _, old_end = unpack(sys.argv[2], stock=True)
        size_at = (old_end+3) & ~3
        require(original[:0x515198] == kernel[:0x515198] and
                original[size_at+4:] == kernel[size_at+4:] and
                end <= old_end and not kernel[end:size_at].strip(b'\0') and
                struct.unpack_from('<I',kernel,size_at)[0] == end-0x515198,
                'Unexpected change outside recovery ramdisk')
        require(Path(sys.argv[3]).read_bytes() in archive, 'Missing recovery program')
        require(Path(sys.argv[4]).read_bytes() in archive, 'Wrong logo writer')
    print('Recovery image verified')
