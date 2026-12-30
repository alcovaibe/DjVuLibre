#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the three reading-order encoders, complete files and lossless rasters."""
import argparse
from itertools import groupby
import os
from pathlib import Path
from random import Random
import subprocess
from tempfile import TemporaryDirectory

COLORS = (b'\xff\xff\xff', b'\x00\x00\x00', b'\xff\x00\x00', b'\x00\x00\xff', b'\x00\x80\x00')
TOOLS = (('cjb2', 'pbm', '-dpi'), ('cpaldjvu', 'ppm', '-dpi'), ('csepdjvu', 'r4', '-d'))


def cases():
    # Rectangles: top-left x, y, width, height. Different colors per mark.
    yield 'blank', 193, 21, 300, []
    yield 'one', 31, 37, 300, [(4, 3, 10, 17)]
    yield 'two', 32, 24, 300, [(5, 6, 8, 11), (20, 1, 7, 13)]
    yield 'edges', 80, 48, 300, [(0, 0, 13, 9), (67, 0, 13, 9), (0, 35, 7, 13), (67, 35, 13, 13)]
    yield 'staggered', 64, 48, 300, [(8, 5, 8, 12), (24, 2, 8, 12), (40, 5, 8, 9),
                                     (16, 32, 8, 11), (32, 32, 8, 11), (48, 28, 8, 15)]
    yield 'ties', 192, 96, 300, [(x, y, 7, 9) for x in range(0, 181, 12) for y in range(2, 87, 14)]
    yield 'rectangle-in-box', 96, 48, 300, [(4, 4, 48, 4), (4, 8, 4, 33), (4, 41, 48, 4),
                                           (48, 8, 4, 33), (17, 15, 17, 16), (70, 5, 9, 15)]
    # Thresholds for small marks and for large component subdivision.
    for dpi, cutoff in ((25, 2), (300, 2), (600, 4), (900, 6)):
        yield f'small-{dpi}', 240, 96, dpi, [(5 + 20*i, 5 + 21*j, side, side)
                                           for i, side in enumerate([1, cutoff-1, cutoff, cutoff+1, 11, 12])
                                           for j in range(4)]
    for dpi, scale in ((25, 64), (200, 200), (300, 300), (900, 500)):
        lengths = [scale-1, scale, scale+1, 2*scale+1, 17, 23]
        bars = [(18, 8 + 16*i, length, 9) for i, length in enumerate(lengths)]
        yield f'wide-{scale}', 2 * scale + 47, 108, dpi, bars
        yield f'tall-{scale}', 108, 2 * scale + 47, dpi, [(y, x, h, w) for x, y, w, h in bars]
    # The line boundary is max(32, width / 40). Cross it with overlapping tops.
    for width in (1279, 1280, 1320, 1920):
        delta = max(32, width // 40)
        yield f'line-break-{width}', width, 185, 300, [
            (100, 8, 12, 72), (64, 8+delta-1, 8, 26), (32, 8+delta, 9, 23),
            (8, 8+delta+1, 9, 24), (20, 120, 21, 16), (130, 110, 31, 21)]
    for seed, width in enumerate((175, 191, 192, 257, 521, 1536)):
        rng = Random(231 + seed)
        boxes = []
        for y in range(10, 185, 26):
            for x in range(3, width - 18, 19):
                h = rng.randint(8, 20)
                boxes.append((x + rng.randrange(3), y + 18 - h + rng.randrange(3), rng.randint(3, 13), h))
        yield f'lines-{seed}', width, 206, 300, boxes


def inputs(directory, w, h, boxes):
    rows = [bytearray(w) for _ in range(h)]
    for i, (x, y, width, height) in enumerate(boxes):
        assert min(x, y) >= 0 and x+width <= w and y+height <= h
        for row in rows[y:y+height]:
            row[x:x+width] = bytes([1 + i % 4])*width
    header = f'\n{w} {h}\n'.encode()
    pbm = bytearray(b'P4' + header)
    sep = bytearray(b'R4' + header)
    for row in rows:
        mask = list(map(bool, row))
        packed = bytearray((w+7)//8)
        for x, ink in enumerate(mask):
            if ink:
                packed[x//8] |= 128 >> (x % 8)
        pbm.extend(packed)
        if mask[0]:
            sep.append(0)
        for _, run in groupby(mask):
            n = sum(1 for _ in run)
            sep.extend(bytes([n]) if n < 192 else (0xc000 | n).to_bytes(2, 'big'))
    ppm = b'P6' + header + b'255\n' + b''.join(COLORS[c] for row in rows for c in row)
    pgm = b'P5' + header + b'255\n' + bytes(0 if c else 255 for row in rows for c in row)
    for suffix, data in (('pbm', pbm), ('ppm', ppm), ('r4', sep)):
        (directory / f'input.{suffix}').write_bytes(data)
    return pgm, ppm


def compare(name, a, b):
    if a != b:
        offset = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
        raise ValueError(f'{name}, first difference at offset {offset}, sizes {len(a)}, {len(b)}')


def convert(prefix, path, output, tool, fmt, flag, dpi, *options):
    env = dict(os.environ, LC_ALL='C.UTF-8')
    env['LD_LIBRARY_PATH'] = os.pathsep.join(filter(None, (
        str(prefix / 'lib'), str(prefix / 'lib64'), env.get('LD_LIBRARY_PATH'))))

    def run(program, *options):
        result = subprocess.run([prefix / 'bin' / program, *options], cwd=path, env=env, capture_output=True, timeout=30)
        if result.returncode:
            raise RuntimeError(f'{result.args} failed ({result.returncode}): {result.stderr!r}')
        return result.stdout
    target = f'{output}-{tool}.djvu'
    run(tool, flag, str(dpi), *options, f'input.{fmt}', target)
    render = ('-mode=foreground', '-format=ppm') if fmt == 'ppm' else ('-mode=mask', '-format=pgm')
    return (path / target).read_bytes(), run('ddjvu', '-1', *render, target, '-')


def check_cleanup(before, after):
    # At 300 dpi cjb2 -clean removes components of at most three pixels.
    # Exercise a removed final ID and a page with no surviving components.
    for kept in ([(8, 24, 8, 9), (24, 14, 2, 2)], []):
        with TemporaryDirectory(prefix='order-clean-') as tmp:
            directory = Path(tmp)
            expected, _ = inputs(directory, 64, 40, kept)
            inputs(directory, 64, 40, kept + [(40, 4, 3, 1), (12, 2, 1, 1)])
            opts = ('cjb2', 'pbm', '-dpi', 300, '-clean')
            old, a = convert(before.resolve(), directory, 'old', *opts)
            new, b = convert(after.resolve(), directory, 'new', *opts)
            compare('cjb2 cleanup file', old, new)
            compare('cjb2 cleanup raster', a, b)
            compare('cjb2 cleanup expected pixels', b, expected)
    print('PASS cjb2 cleanup with surviving components and an empty result')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('before', type=Path)
    parser.add_argument('after', type=Path)
    args = parser.parse_args()
    check_cleanup(args.before, args.after)
    count = 0
    for name, w, h, dpi, boxes in cases():
        with TemporaryDirectory(prefix='order-') as tmp:
            directory = Path(tmp)
            gray, rgb = inputs(directory, w, h, boxes)
            for tool, fmt, flag in TOOLS:
                opts = tool, fmt, flag, dpi
                old, a = convert(args.before.resolve(), directory, 'old', *opts)
                new, b = convert(args.after.resolve(), directory, 'new', *opts)
                compare(f'{name}/{tool} file', old, new)
                compare(f'{name}/{tool} raster', a, b)
                compare(f'{name}/{tool} input', a, rgb if fmt == 'ppm' else gray)
        count += 1
        print(f'PASS {name}', flush=True)
    print(f'PASS {count} cases x {len(TOOLS)} encoders: {count*len(TOOLS)} byte-identical DjVu pairs and lossless raster pairs')


if __name__ == '__main__':
    main()
