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
