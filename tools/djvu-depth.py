#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Encode or recover high-depth P5/P6 samples alongside an ordinary IW44 preview."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import zlib


U32 = struct.Struct(">I")
HEADER = struct.Struct(">BB5H")  # version, channels, width, height, maxval, low, high
DIGEST_SIZE = hashlib.sha256().digest_size
MAGIC = b"AT&TFORM"


def read_exact(stream, size):
    data = stream.read(size)
    if len(data) != size:
        raise ValueError("truncated input")
    return data


def dimensions(channels, width, height, maximum):
    if (channels not in (1, 3) or not 1 <= width <= 65535 or
            not 1 <= height <= 65535 or width * height * channels > 32 * 1024**2):
        raise ValueError("unsupported image dimensions or channel count")
    if not 256 <= maximum <= 65535:
        raise ValueError("expected a P5/P6 maximum of 256 through 65535")


def window(bounds, maximum):
    low, high = bounds or (0, maximum)
    if not 0 <= low < high <= maximum:
        raise ValueError("window must satisfy 0 <= LOW < HIGH <= MAXVAL")
    return low, high


def read_pnm(src):
    # Consume exactly one separator after MAXVAL. A leading space or '#' in
    # the binary raster is sample data. Keep header parsing bounded.
    data = src.read(65536)
    channels = {b"P5": 1, b"P6": 3}.get(data[:2])
    if not channels:
        raise ValueError("expected binary PGM (P5) or PPM (P6)")
    pos = 2
    fields = []
    separators = re.compile(br"(?:\s|#[^\n]*\n)+")
    number = re.compile(br"[0-9]{1,5}")
    for _ in range(3):
        space = separators.match(data, pos)
        token = space and number.match(data, space.end())
        if not token:
            raise ValueError("invalid or oversized PNM header")
        fields.append(int(token.group()))
        pos = token.end()
    if not data[pos:pos+1].isspace():
        raise ValueError("missing PNM raster separator")
    src.seek(pos + 1)
    dimensions(channels, *fields)
    return (channels, *fields)


def pnm_header(channels, width, height, maximum, preview=False):
    magic = b"P5\n" if channels == 1 else b"P6\n"
    # c44 sniffs the first 16 bytes even for a one-pixel image.
    comment = b"# DjVu depth preview\n" if preview else b""
    return magic + comment + f"{width} {height}\n{maximum}\n".encode("ascii")


def render(values, low, high):
    span = high - low
    return bytes(0 if x <= low else 255 if x >= high else
                 ((x - low) * 255 + span // 2) // span for x in values)


def lift(values, start, end, step, inverse):
    # Reversible integer Haar. Pair adjacent pixels per channel, or rows
    # per column. Leave a final unpaired pixel or row unchanged.
    for block in range(start, end - 2 * step + 1, 2 * step):
        for i in range(block, block + step):
            a, b = values[i], values[i + step]
            if inverse:
                a -= b // 2
                values[i], values[i + step] = a, a + b
            else:
                d = b - a
                values[i], values[i + step] = a + d // 2, d


def transform(values, channels, row, inverse=False):
    if inverse:
        lift(values, 0, len(values), row, True)
    for start in range(0, len(values), row):
        lift(values, start, start + row, channels, inverse)
    if not inverse:
        lift(values, 0, len(values), row, False)


def bands(channels, width, height):
    for y in range(0, height, 2):
        yield channels * width * min(2, height - y)


def hash_preview(stream, end, digest):
    stream.seek(12)
    while stream.tell() < end:
        digest.update(read_exact(stream, min(65536, end - stream.tell())))


def encode(src, dest, work, bounds):
    channels, width, height, maximum = read_pnm(src)
    low, high = window(bounds, maximum)
    header = HEADER.pack(1, channels, width, height, maximum, low, high)
    digest = hashlib.sha256(header)
    image = work / "preview.pnm"
    coefficients = work / "coefficients"
    with image.open("wb") as view, coefficients.open("wb") as coeff:
        view.write(pnm_header(channels, width, height, 255, preview=True))
        for count in bands(channels, width, height):
            raw = read_exact(src, 2 * count)
            digest.update(raw)
            values = list(struct.unpack(f">{count}H", raw))
            if max(values) > maximum:
                raise ValueError("sample exceeds MAXVAL")
            view.write(render(values, low, high))
            transform(values, channels, channels * width)
            record = zlib.compress(struct.pack(f">{count}i", *values))
            coeff.write(U32.pack(len(record)))
            coeff.write(record)
        if src.read(1):
            raise ValueError("trailing data after raster")

    c44 = Path(__file__).resolve().with_name("c44.exe" if os.name == "nt" else "c44")
    subprocess.run([c44 if c44.is_file() else "c44", image, dest], check=True)
    with dest.open("r+b") as out, coefficients.open("rb") as coeff:
        size = os.fstat(out.fileno()).st_size
        if read_exact(out, 16) != MAGIC + U32.pack(size - 12) + b"DJVU":
            raise ValueError("expected a single-page c44 preview")
        out.seek(size)
        if size % 2:
            out.write(b"\0")
        end = out.tell()
        hash_preview(out, end, digest)
        out.seek(end)
        length = len(header) + DIGEST_SIZE + coefficients.stat().st_size
        out.write(b"HD16" + U32.pack(length) + header + digest.digest())
        shutil.copyfileobj(coeff, out)
        length = out.tell() - 12
        out.seek(8)
        out.write(U32.pack(length))


def find_layer(src):
    size = os.fstat(src.fileno()).st_size
    if (not 16 <= size <= 0xffffffff + 12 or
            read_exact(src, 16) != MAGIC + U32.pack(size - 12) + b"DJVU"):
        raise ValueError("expected a single-page DjVu file")
    info = None
    background = False
    while src.tell() < size:
        start = src.tell()
        tag, length = struct.unpack(">4sI", read_exact(src, 8))
        end = src.tell() + length
        if tag == b"INFO" and start == 16 and length == 10:
            info = struct.unpack(">HH", read_exact(src, 4))
        elif tag == b"BG44" and info and length:
            background = True
        elif tag == b"HD16" and background and end == size:
            return start, info
        else:
            raise ValueError("unexpected chunk layout for HD16 v1")
        src.seek(end + length % 2)
    raise ValueError("no HD16 layer")


def read_band(src, count):
    length, = U32.unpack(read_exact(src, 4))
    expected = count * 4
    if length > expected + expected // 100 + 1024:
        raise ValueError("oversized HD16 record")
    decoder = zlib.decompressobj()
    raw = decoder.decompress(read_exact(src, length), expected + 1)
    if len(raw) != expected or not decoder.eof or decoder.unused_data or decoder.unconsumed_tail:
        raise ValueError("invalid HD16 record")
    return list(struct.unpack(f">{count}i", raw))


def extract(src, dest, bounds):
    start, info = find_layer(src)
    header = read_exact(src, HEADER.size)
    version, channels, width, height, maximum, low, high = HEADER.unpack(header)
    if version != 1 or info != (width, height):
        raise ValueError("unknown HD16 version or inconsistent dimensions")
    dimensions(channels, width, height, maximum)
    window((low, high), maximum)
    if bounds:
        low, high = window(bounds, maximum)
    expected = read_exact(src, DIGEST_SIZE)
    digest = hashlib.sha256(header)
    with dest.open("xb") as out:
        out.write(pnm_header(channels, width, height, 255 if bounds else maximum))
        for count in bands(channels, width, height):
            values = read_band(src, count)
            transform(values, channels, channels * width, inverse=True)
            if min(values) < 0 or max(values) > maximum:
                raise ValueError("decoded sample outside declared range")
            raw = struct.pack(f">{count}H", *values)
            digest.update(raw)
            out.write(render(values, low, high) if bounds else raw)
        if src.read(1):
            raise ValueError("trailing HD16 data")
        hash_preview(src, start, digest)
        if digest.digest() != expected:
            raise ValueError("HD16 checksum mismatch")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=("encode", "extract"))
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--window", nargs=2, type=int, metavar=("LOW", "HIGH"),
                        help="map to 8 bits for the preview or extracted image")
    args = parser.parse_args()
    try:
        if os.path.lexists(args.output):
            raise ValueError("output already exists")
        with args.input.open("rb") as src, tempfile.TemporaryDirectory(
                dir=args.output.absolute().parent) as tmp:
            work = Path(tmp).absolute()
            dest = work / ("image.djvu" if args.operation == "encode" else "image.pnm")
            if args.operation == "encode":
                encode(src, dest, work, args.window)
            else:
                extract(src, dest, args.window)
            os.link(dest, args.output)
    except (OSError, ValueError, zlib.error, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()
