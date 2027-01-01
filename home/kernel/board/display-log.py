"""Decode AP80 lab UART output. TE measures the panel, not DMA throughput."""
import argparse
from pathlib import Path
import re


def decode(text):
    for periods, ns in re.findall(r'AP80 PB19 (\d+) periods, mean (\d+) ns', text):
        if int(ns):
            yield f'PB19: {1e9/int(ns):.3f} Hz over {periods} periods'
    for edges in re.findall(r'AP80 PB19 timeout: (\d+) edges', text):
        yield f'PB19: timeout after {edges} edges, rate unknown'
    for fid, cmd in re.findall(r'FID0=([a-fA-F0-9]{8}) CMD0=([a-fA-F0-9]{8})', text):
        value = int(cmd, 16)
        kind = 'command' if value & (1 << 29) else 'pixels'
        count = value & 0xffffff
        info = f'DMA0 FID={fid}: {kind}, enabled={int(bool(value & (1 << 26)))}, {count} words'
        if kind == 'pixels' and count in (360*480, 360*480//2):
            info += f', matches a packed 360x480 frame at {count*32//(360*480)} bits/pixel'
        yield info
    for row in re.findall(r'AP80 DMA edges=(\d+) sent=(\d+) finished=(\d+) skipped=(\d+) elapsed_us=(\d+) result=(-?\d+)', text):
        edges, sent, done, skipped, us, result = map(int, row)
        yield f'DMA: {done}/{sent} confirmed, {skipped} skipped over {edges} TE edges, result={result}'
        if result == 0 and us and done == sent == 60 and edges == done + skipped + 1:
            yield f'TE-paced completions: {done * 1e6 / us:.3f} frames/s (sampled at TE)'
    for result in re.findall(r'AP80 DMA test result (-?\d+)', text):
        if int(result):
            yield f'DMA test failed or controller not ready: {result}'
    if 'AP80 DMA ownership uncertain' in text:
        yield 'DMA ownership uncertain: buffers retained until reset'
    if 'SLCD clock gated or stopped' in text:
        yield 'SLCD clock unavailable, register read skipped'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    args = parser.parse_args()
    rows = list(decode(args.log.read_text(errors='replace')))
    if not rows:
        parser.error('no AP80 display samples')
    print(*rows, sep='\n')
