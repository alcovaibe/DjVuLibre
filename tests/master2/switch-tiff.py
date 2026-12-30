#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the embedded converter with a configured TIFF build and optionally a reference."""
import argparse
import io
from itertools import product
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

from PIL import Image, ImageChops, TiffImagePlugin
from pypdf import PdfReader


def compile_converter(source, build, exe, *, reference=False):
    def flags(name, fallback=""):
        return shlex.split(os.environ.get(name, fallback))

    # Older reference trees still use the deprecated libtiff type aliases.
    policy = "-Wno-deprecated-declarations" if reference else "-Werror=deprecated-declarations"
    subprocess.run([*flags("CC", "cc"), "-O2", policy,
                    "-DHAVE_CONFIG_H", "-I", build, "-I", source / "tools",
                    *flags("CPPFLAGS"), *flags("TIFF_CFLAGS"),
                    Path(__file__).with_suffix(".c").resolve(), source / "tools/tiff2pdf.c",
                    *flags("LDFLAGS"), *flags("TIFF_LIBS", "-ltiff"), "-lm", "-o", exe],
                   check=True)


def convert(image, *options, unchanged=True):
    def run(exe):
        subprocess.run([exe, image, "out.pdf", "-e", "20261230000000", *options],
                       check=True, stdout=subprocess.PIPE)
        return Path("out.pdf").read_bytes()

    data = run("./current")
    if args.baseline and unchanged and data != run("./reference"):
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
    for height in (16, 32, 41, 145):
        subprocess.run(["./current", "--jpeg-strips", "multi.tif", str(height)], check=True)
        strips = (height + 15) // 16
        with Image.open("multi.tif") as source:
            assert len(source.tag_v2[273]) == strips
            expected = source.convert("RGB")
        obj, = convert("multi.tif", unchanged=strips == 1)
        assert obj["/Filter"] == "/DCTDecode"
        jpeg = obj.get_data()
        # Each 48 x 16 strip covers three 16 x 16 minimum coded units.
        assert jpeg.count(b"\xff\xdd\x00\x04\x00\x03") == 1
        if strips > 1:
            assert jpeg.count(b"\xff\xd9") == 1 and jpeg.endswith(b"\xff\xd9")
            markers = [m for m in range(1, len(jpeg)) if jpeg[m-1] == 255 and 208 <= jpeg[m] <= 215]
            assert [jpeg[m] - 208 for m in markers] == [n % 8 for n in range(strips - 1)]
        with Image.open(io.BytesIO(jpeg)) as decoded:
            assert decoded.size == expected.size
            assert ImageChops.difference(decoded, expected).getbbox() is None, height

        if strips > 1:
            obj, = convert("multi.tif", "-n", "-j", "-q", "88", unchanged=False)
            with Image.open(io.BytesIO(obj.get_data())) as decoded:
                assert decoded.size == expected.size
                delta = ImageChops.difference(decoded, expected)
                assert max(hi for lo, hi in delta.getextrema()) <= 3, (height, delta.getextrema())
    print("PASS JPEG strips (1, 2, 3, 10), all pixels, restart wrap and recompression")


def split_tables():
    # Keep luminance in JPEGTables, move chroma quantization to each strip.
    subprocess.run(["./current", "--jpeg-strips", "multi.tif", "32"], check=True)
    with Image.open("multi.tif") as src:
        tags = TiffImagePlugin.ImageFileDirectory_v2()
        for key in src.tag_v2:
            tags.tagtype[key] = src.tag_v2.tagtype[key]
            tags[key] = src.tag_v2[key]
        expected = src.convert("RGB")
    tables = tags[347]
    start = tables.index(b"\xff\xdb\x00\x43\x01")
    chroma = tables[start:start + 69]
    tags[347] = tables[:start] + tables[start + len(chroma):]
    raw = Path("multi.tif").read_bytes()
    pixels = bytearray()
    offsets, lengths = [], []
    for pos, size in zip(tags[273], tags[279]):
        offsets.append(len(pixels))
        lengths.append(size + len(chroma))
        pixels.extend(raw[pos:pos + 2] + chroma + raw[pos + 2:pos + size])
    tags[273], tags[279] = tuple(offsets), tuple(lengths)
    Path("mixed.tif").write_bytes(b"II*\0\x08\0\0\0" + tags.tobytes(8) + pixels)
    with Image.open("mixed.tif") as check:
        assert check.convert("RGB").tobytes() == expected.tobytes()
    obj, = convert("mixed.tif", unchanged=False)
    assert obj.get_data() == expected.tobytes()
    print("PASS JPEG strips with both shared and private quantization tables")


def jpeg_local_tables():
    # No shared tables, quantization only, or Huffman only.
    for height, tables in product((32, 41), (0, 1, 2)):
        subprocess.run(["./current", "--jpeg-strips", "local.tif", str(height), str(tables)],
                       check=True)
        with Image.open("local.tif") as source:
            expected = source.convert("RGB")
        obj, = convert("local.tif", unchanged=False)
        assert obj["/ColorSpace"] == "/DeviceRGB"
        assert (obj["/Width"], obj["/Height"]) == expected.size
        assert obj.get_data() == expected.tobytes(), tables
    print("PASS JPEG strips with local quantization and/or Huffman tables")


def ccitt_dimensions():
    def check(obj, size, black):
        assert obj["/Filter"] == "/CCITTFaxDecode"
        parms = obj["/DecodeParms"]
        assert parms["/K"] == -1
        assert (parms["/Columns"], parms["/Rows"]) == size
        assert bool(parms.get("/BlackIs1", False)) == black

    Image.new("1", (39, 25), 1).save("mono.tif")
    for options in ([], ["-i"]):
        obj, = convert("mono.tif", *options)
        check(obj, (39, 25), not options)
    subprocess.run(["./current", "--mono-tiles", "bits.tif"], check=True)
    objects = convert("bits.tif")
    assert len(objects) == 6
    for i, obj in enumerate(objects):
        check(obj, (7 if i % 3 == 2 else 16, 9 if i >= 3 else 16), True)
    print("PASS CCITT Group 4 whole page, inverted polarity and all six tile rectangles")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="directory containing config.h")
    parser.add_argument("--baseline", type=Path, help="reference source tree with matching configuration")
    args = parser.parse_args()
    build = args.build.resolve()
    with tempfile.TemporaryDirectory() as work:
        compile_converter(Path(__file__).resolve().parents[2], build, Path(work) / "current")
        if args.baseline:
            compile_converter(args.baseline.resolve(), build, Path(work) / "reference", reference=True)
        os.chdir(work)
        colors()
        jpeg_strips()
        jpeg_tiles()
        jpeg_frame()
        jpeg_local_tables()
        split_tables()
        ccitt_dimensions()
