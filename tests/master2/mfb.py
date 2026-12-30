#!/usr/bin/env python3
"""Compare automatic djvumake MFB, explicit JB2 and separated input (issue 44)."""

import argparse
from itertools import groupby
import os
from pathlib import Path
import subprocess
import tempfile


PAPER = bytes((228, 239, 226))
RED = bytes((168, 27, 22))
BLUE = bytes((22, 32, 151))
WIDTH, HEIGHT = 319, 291


def ink(x, y):
    if 4 <= x < 298 and 3 <= y < 59:
        return RED
    if 120 <= x < 288 and 80 <= y < 286 or x == 40 and y >= 70:
        return BLUE
    return PAPER


def check(prefix, folder):
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))

    def run(tool, *args, data=b"", fail=False):
        result = subprocess.run([prefix / "bin" / tool, *args], input=data, cwd=folder,
                                env=env, capture_output=True, timeout=30)
        if bool(result.returncode) != fail:
            raise ValueError(f"{tool} {args} returned {result.returncode}: {result.stderr!r}")
        return result.stdout

    def render(page, mode, width=WIDTH, height=HEIGHT):
        fmt, magic = ("pgm", "P5") if mode == "mask" else ("ppm", "P6")
        header = f"{magic}\n{width} {height}\n255\n".encode()
        raw = run("ddjvu", "-1", f"-format={fmt}", f"-mode={mode}", page, "-")
        if not raw.startswith(header) or len(raw) != len(header) + width*height*(1 if fmt == "pgm" else 3):
            raise ValueError(f"{page} unexpected {mode} raster")
        return raw[len(header):]

    header = f"P6\n{WIDTH} {HEIGHT}\n255\n".encode()
    pixels = [ink(x, y) for y in range(HEIGHT) for x in range(WIDTH)]
    ppm = header + b"".join(pixels)
    expected = bytes(255 if p == PAPER else 0 for p in pixels)
    (folder / "page.ppm").write_bytes(ppm)
    run("djvumake", "auto.djvu", "PPM=page.ppm")
    dump = run("djvudump", "auto.djvu")
    if any(dump.count(chunk) != n for chunk, n in
           ((b"INFO", 1), (b"Sjbz", 1), (b"FG44", 1), (b"BG44", 4), (b"300 dpi", 1))):
        raise ValueError(f"unexpected automatic chunk layout {dump!r}")
    run("djvumake", "stdin.djvu", "INFO=,,450", "PPM=-", data=ppm)
    if b"450 dpi" not in run("djvudump", "stdin.djvu"):
        raise ValueError("INFO resolution lost")

    # Supply the same page already separated in the csepdjvu R6 format.
    rle = bytearray(f"R6\n{WIDTH} {HEIGHT} 2\n".encode() + RED + BLUE)
    index = {RED: 0, BLUE: 1, PAPER: 0xfff}
    for y in range(HEIGHT):
        for color, group in groupby(pixels[y*WIDTH:(y+1)*WIDTH]):
            rle.extend(((index[color] << 20) | len(list(group))).to_bytes(4, "big"))
    (folder / "page.sep").write_bytes(rle + header + PAPER*(WIDTH*HEIGHT))
    run("csepdjvu", "page.sep", "separated.djvu")
    for page in ("auto.djvu", "stdin.djvu", "separated.djvu"):
        if render(page, "mask") != expected:
            raise ValueError(f"{page} wrong mask, orientation or edge tile")
        rgb = render(page, "color")
        # Sample both inks, the one-pixel stroke and the paper. IW44 is lossy.
        for x, y in ((18, 30), (200, 145), (40, 162), (87, 190)):
            k = 3*(y*WIDTH+x)
            if any(abs(a-b) > 18 for a, b in zip(rgb[k:k+3], ink(x, y))):
                raise ValueError(f"{page} wrong color at {(x, y)}: {rgb[k:k+3]!r}")

    # A deliberately different stencil must take precedence.
    explicit = bytes(0 if 86 <= x < 93 else 255 for y in range(HEIGHT) for x in range(WIDTH))
    bitmap = bytes(49 if p == 0 else 48 for p in explicit)
    (folder / "bar.pbm").write_bytes(f"P1\n{WIDTH} {HEIGHT}\n".encode() + bitmap)
    run("cjb2", "bar.pbm", "bar.djvu")
    for args in (("Sjbz=bar.djvu", "PPM=page.ppm"), ("PPM=page.ppm", "Sjbz=bar.djvu")):
        run("djvumake", "explicit.djvu", *args)
        if render("explicit.djvu", "mask") != explicit:
            raise ValueError("explicit JB2 mask replaced")

    # A Group 4 strip with one 8x8 square, generated with libtiff.
    (folder / "block.mmr").write_bytes(b"MMR\0\0\x18\0\x10" + bytes.fromhex("f362fffffe3e002002"))
    run("djvumake", "mmr.djvu", "Smmr=block.mmr", "PPM=-", data=b"P6\n24 16\n255\n"+PAPER*(24*16))
    square = bytes(0 if 4 <= x < 12 and 4 <= y < 12 else 255 for y in range(16) for x in range(24))
    if render("mmr.djvu", "mask", 24, 16) != square:
        raise ValueError("explicit MMR mask replaced")

    for w, h in ((1, 1), (91, 83)):
        run("djvumake", "flat.djvu", "PPM=-", data=f"P6\n{w} {h}\n255\n".encode() + PAPER*(w*h))
        if render("flat.djvu", "mask", w, h) != b"\xff"*(w*h):
            raise ValueError("uniform paper contains ink")
        if any(abs(a-b) > 12 for a, b in zip(render("flat.djvu", "color", w, h), PAPER*(w*h))):
            raise ValueError("uniform paper changed color")

    for args in (("INFO=319,290", "PPM=page.ppm"), ("PPM=page.ppm", "PPM=page.ppm"),
                 ("FGbz=#red", "PPM=page.ppm")):
        run("djvumake", "conflict.djvu", *args, fail=True)
        if (folder / "conflict.djvu").exists():
            raise ValueError(f"incomplete output left for {args}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("source", type=Path)
    args = parser.parse_args()
    if not (args.source / "tools" / "djvumake.cpp").is_file():
        parser.error("expected a DjVuLibre source tree")
    with tempfile.TemporaryDirectory(prefix="djvu-mfb-") as directory:
        check(args.prefix.resolve(), Path(directory))
    print("PASS: djvumake MFB, stdin, csepdjvu comparison, explicit JB2/MMR, flat pages and conflicts")


if __name__ == "__main__":
    main()
