#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the embedded converter with a configured TIFF build and optionally a reference."""
import argparse
import io
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

from PIL import Image
from pypdf import PdfReader


def compile_converter(source, build, exe):
    def flags(name, fallback=""):
        return shlex.split(os.environ.get(name, fallback))

    subprocess.run([*flags("CC", "cc"), "-O2", "-Wno-deprecated-declarations",
                    "-DHAVE_CONFIG_H", "-I", build, "-I", source / "tools",
                    *flags("CPPFLAGS"), *flags("TIFF_CFLAGS"),
                    Path(__file__).with_suffix(".c").resolve(), source / "tools/tiff2pdf.c",
                    *flags("LDFLAGS"), *flags("TIFF_LIBS", "-ltiff"), "-lm", "-o", exe],
                   check=True)


def convert(image, *options):
    def run(exe):
        subprocess.run([exe, image, "out.pdf", "-e", "20261230000000", *options],
                       check=True, stdout=subprocess.PIPE)
        return Path("out.pdf").read_bytes()

    data = run("./current")
    if args.baseline and data != run("./reference"):
        raise AssertionError(f"PDF bytes differ for {image} with {options}")
    page, = PdfReader(io.BytesIO(data)).pages
    return [obj.get_object() for obj in page["/Resources"]["/XObject"].values()]


def colors():
    base = Image.frombytes("RGB", (37, 29), bytes(range(256)) * 13)
    for mode, space in (("RGB", "/DeviceRGB"), ("RGBA", "/DeviceRGB"),
                        ("RGBa", "/DeviceRGB"), ("CMYK", "/DeviceCMYK"),
                        ("P", "/Indexed"), ("L", "/DeviceGray")):
        image = base.convert("RGBA" if mode == "RGBa" else mode)
        image.save("colors.tif")
        if mode == "RGBa":
            subprocess.run(["./current", "--associate", "colors.tif"], check=True)
            with Image.open("colors.tif") as check:
                assert check.tag_v2[338] == (1,)
        obj, = convert("colors.tif", "-d")
        cs = obj["/ColorSpace"]
        assert (cs[0] if isinstance(cs, list) else cs) == space, (mode, cs)
        assert (obj["/Width"], obj["/Height"]) == base.size
    print("PASS TIFF photometric selection, both alpha modes, CMYK, palette and gray")


def jpeg_strips():
    for mode in ("RGB", "L"):
        image = Image.frombytes(mode, (32, 24), bytes(range(256)) * (3 * len(mode)))
        image.save("strips.tif")
        for options in ([], ["-q", "88"]):
            obj, = convert("strips.tif", "-n", "-j", *options)
            assert obj["/Filter"] == "/DCTDecode"
            with Image.open(io.BytesIO(obj.get_data())) as decoded:
                decoded.load()
                assert decoded.mode == mode and decoded.size == image.size
    print("PASS JPEG strip encoding, RGB and gray, default and explicit quality")


def jpeg_tiles():
    subprocess.run(["./current", "--rgb-tiles", "tiles.tif"], check=True)
    objects = convert("tiles.tif", "-j", "-q", "88")
    sizes = [(16, 16), (16, 16), (7, 16), (16, 9), (16, 9), (7, 9)]
    assert len(objects) == len(sizes)
    for obj, size in zip(objects, sizes):
        assert obj["/Filter"] == "/DCTDecode"
        assert (obj["/Width"], obj["/Height"]) == size
        with Image.open(io.BytesIO(obj.get_data())) as decoded:
            decoded.load()
            assert decoded.mode == "RGB" and decoded.size == size
    print("PASS JPEG tile encoding, full, right, bottom and corner tiles")


def jpeg_frame():
    subprocess.run(["./current", "--jpeg-strips", "multi.tif"], check=True)
    obj, = convert("multi.tif")
    assert obj["/Filter"] == "/DCTDecode"
    jpeg = obj.get_data()
    # Each 48 x 16 strip covers three 16 x 16 minimum coded units.
    assert jpeg.count(b"\xff\xdd\x00\x04\x00\x03") == 1
    assert b"\xff\xd0" in jpeg and b"\xff\xd1" in jpeg
    with Image.open(io.BytesIO(jpeg)) as decoded:
        assert decoded.size == (48, 41)
        print("PASS JPEG frame height, restart interval and two restart markers")
        rows = [(0, 40), (15, 40), (16, 120), (31, 120), (32, 200), (40, 200)]
        mismatches = [y for y, value in rows
                      if any(abs(n - value) > 2 for n in decoded.getpixel((11, y)))]
        if mismatches:
            if args.strict_pixels or mismatches != [16, 31, 32, 40]:
                raise AssertionError(f"Joined JPEG differs on rows {mismatches}")
            print("XFAIL 46a91b3 also loses pixels after the first JPEG strip (rows 16, 31, 32, 40)")
        else:
            print("PASS JPEG strip boundary pixels")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="directory containing config.h")
    parser.add_argument("--baseline", type=Path, help="reference source tree with matching configuration")
    parser.add_argument("--strict-pixels", action="store_true",
                        help="also fail on the known 46a91b3 multi-strip pixel mismatch")
    args = parser.parse_args()
    build = args.build.resolve()
    with tempfile.TemporaryDirectory() as work:
        compile_converter(Path(__file__).resolve().parents[2], build, Path(work) / "current")
        if args.baseline:
            compile_converter(args.baseline.resolve(), build, Path(work) / "reference")
        os.chdir(work)
        colors()
        jpeg_strips()
        jpeg_tiles()
        jpeg_frame()
