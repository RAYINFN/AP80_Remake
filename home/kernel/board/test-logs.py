"""Synthetic controller states, never measurements from a physical player."""
import runpy
from pathlib import Path

here = Path(__file__).resolve().parent
memory = runpy.run_path(str(here / 'storage.py'))['memory']
decode = runpy.run_path(str(here / 'display-log.py'))['decode']
for cfg, mask, mb in [(0x60940, 0xfe, 32), (0x60a40, 0xfc, 64)]:
    info = memory(cfg, mask, 0xff00)
    assert info['consistent'] and info['geometry_bytes'] == mb << 20
assert not memory(0x60a40, 0xfe, 0xff00)['consistent']
for cfg, mask in [(0, 0xfe), (0x60a40, 0xfa), (0x60a40, 0xff00)]:
    try:
        memory(cfg, mask, 0xff00)
    except ValueError:
        continue
    raise AssertionError('invalid mapping accepted')
samples = list(decode('''AP80 PB19 30 periods, mean 16666667 ns
AP80 PB19 timeout: 0 edges
FID0=00da0da0 CMD0=4402a300
FID0=00da0da2 CMD0=24000001'''))
assert '60.000 Hz' in samples[0] and 'unknown' in samples[1]
assert '32 bits/pixel' in samples[2] and 'command' in samples[3]
print('DDR maps, TE rate/timeout and SLCD DMA command decoding passed')
dma = 'AP80 DMA edges=121 sent=60 finished=60 skipped=60 elapsed_us=2000000 result=0'
assert '30.000 frames/s' in list(decode(dma))[1]
assert len(list(decode(dma.replace('result=0', 'result=-5')))) == 1
assert len(list(decode(dma.replace('finished=60', 'finished=59')))) == 1
identify = runpy.run_path(str(here / 'storage.py'))['identify']
devices = [{'id': n} for n in ['ef:aa', 'c8:d1', 'c8:b1']]
for chip, status, expected in [
        ('ef:aa', 0, 'unknown'), ('ef:aa:22', 0, 'unknown'),
        ('ef:aa:21', 0x20, 'uncorrectable'), ('ef:aa:21', 0x10, 'corrected'),
        ('c8:d1', 0x21, 'busy'), ('c8:d1', 0x20, 'uncorrectable'),
        ('c8:b1', 0x70, 'uncorrectable'), ('c8:b1', 0, 'clean'),
        ('c8:b1', 0x30, 'unknown'), ('ff:ff', 0, 'unknown')]:
    assert identify(devices, chip, status)['ecc'] == expected
print('DMA summary and captured NAND ID/ECC decoding passed')
storage = runpy.run_path(str(here / 'storage.py'))
devices = [{'id': key} for key in storage['POLICY']]
for key in storage['POLICY']:
    raw = {'ef:aa': 'ef:aa:21', 'b1:48': 'c8:b1:48', 'b2:48': 'c8:b2:48'}.get(key, key)
    assert identify(devices, raw, 0)['candidate']['id'] == key
    assert identify(devices, raw, 1)['ecc'] == 'busy'
    if key in ('c9:51', 'bf:21'):
        assert identify(devices, raw, 0)['ecc'] == 'unknown'
assert identify(devices, 'c8:b1:48', 0x30)['ecc'] == 'corrected'
assert identify(devices, 'ef:aa:22', 0)['candidate'] is None
log = '''AP80 NAND RDID_le=21aaefff padded_le=0021aaef
AP80 NAND key=efaa model=W25N01GVxxIG pages=65536 oob=64 B0=10
AP80 NAND row=1536 C0=00 ecc=0
AP80 NAND rows=1223 corrected=0 unknown=0 payload=12345678 expected=12345678
AP80 NAND monitor result=0
AP80 NAND kernel result=-11'''
a, b = storage['parse_log'](log, devices)['nand']
assert a['crc_match'] and a['profile']['id'] == 'ef:aa' and a['RDID_le'] == 'ff:ef:aa:21'
assert b == {'stage': 'kernel', 'result': -11}
print('All NAND ID aliases and multi-stage serial capture checks passed')
root = storage['parse_log']('''AP80 rootfs physical offset=16MiB size=64MiB key=efaa read-only
AP80 NAND root result=0
UBI: good PEBs: 510, bad PEBs: 2, corrupted PEBs: 0
AP80 UBIFS mounted read-only
UBIFS error (pid 1): ubifs_check_node: bad CRC''', devices)
assert root['nand'][0]['stage'] == 'root'
assert root['rootfs']['bad_pebs'] == 2 and root['rootfs']['mounted_read_only']
assert root['rootfs']['crc_errors'] == 1
