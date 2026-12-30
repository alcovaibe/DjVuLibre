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


def convert_pages(image, *options, unchanged=True):
    def run(exe):
        result = subprocess.run([exe, image, "out.pdf", "-e", "20261230000000", *options],
                                capture_output=True)
        if result.returncode or (exe == "./current" and result.stderr):
            raise AssertionError(f"{exe} {image} {options}: {result.stderr!r}")
        return Path("out.pdf").read_bytes()

    data = run("./current")
    if args.baseline and unchanged and data != run("./reference"):
        raise AssertionError(f"PDF bytes differ for {image} with {options}")
    return PdfReader(io.BytesIO(data), strict=True).pages


def convert(image, *options, unchanged=True):
    page, = convert_pages(image, *options, unchanged=unchanged)
    return [obj.get_object() for obj in page["/Resources"]["/XObject"].values()]


def multipage():
    images = [Image.new("RGB", size, color) for size, color in
              [((57, 97), "red"), ((35, 29), "blue"), ((91, 48), "green")]]
    images[0].save("pages.tif", save_all=True, append_images=images[1:])
    for option, expected in (("-d", None), ("-z", "/FlateDecode")):
        pages = convert_pages("pages.tif", "-n", option)
        assert len(pages) == len(images)
        for page, image in zip(pages, images):
            obj, = page["/Resources"]["/XObject"].values()
            obj = obj.get_object()
            assert obj.get("/Filter") == expected
            assert (obj["/Width"], obj["/Height"]) == image.size
            assert obj.get_data() == image.tobytes()
    print("PASS three pages in order with exact RGB pixels, raw and Deflate")


def page_directories():
    # Page numbers take precedence over the subfile flag. Equal numbers
    # retain directory order. The reduced image without a number is skipped.
    directories = [({297: (2, 4)}, 30), ({254: 1}, 90), ({297: (0, 4)}, 10),
                   ({297: (1, 4)}, 20), ({297: (1, 4), 254: 1}, 21)]
    with TiffImagePlugin.AppendingTiffWriter("directories.tif") as writer:
        for tags, level in directories:
            Image.new("L", (10, 10), level).save(writer, format="TIFF", tiffinfo=tags)
            writer.newFrame()
    pages = convert_pages("directories.tif", "-d")
    assert len(pages) == 4
    for page, level in zip(pages, (10, 20, 21, 30)):
        obj, = page["/Resources"]["/XObject"].values()
        assert obj.get_object().get_data() == bytes([level]) * 100
    print("PASS numbered TIFF directories, duplicate numbers and reduced images")


def transfer_function():
    # A missing byte count in /ExtGState used to shift startxref and all
    # following object offsets by five bytes for each such page.
    image = Image.new("L", (23, 17), 109)
    tags = TiffImagePlugin.ImageFileDirectory_v2()
    tags.tagtype[301] = 3  # TIFF SHORT
    tags[301] = tuple(i * 257 for i in range(256))
    image.save("transfer.tif", tiffinfo=tags)
    page, = convert_pages("transfer.tif", "-d", unchanged=False)
    resources = page["/Resources"]
    curve = resources["/ExtGState"]["/GS1"]["/TR"]
    assert curve["/FunctionType"] == 0 and curve["/Size"] == [256]
    obj, = resources["/XObject"].values()
    assert obj.get_object().get_data() == image.tobytes()
    print("PASS TransferFunction xref, graphics state and grayscale pixels")


def page_metadata():
    # Rotate 90 degrees with unequal X/Y density and different resolution units.
    for unit, bounds in ((2, (144, 182.88)), (3, (56.6929, 72))):
        Image.new("L", (254, 100), 107).save(
            "rotated.tif", tiffinfo={274: 6, 282: 100, 283: 50, 296: unit})
        page, = convert_pages("rotated.tif", "-d")
        for actual, expected in zip((page.mediabox.width, page.mediabox.height), bounds):
            assert abs(float(actual) - expected) < 0.0001

    Image.new("L", (12, 9), 107).save("gray.tif", tiffinfo={318: (0.3457, 0.3585)})
    gray, = convert("gray.tif", "-d")
    assert gray["/ColorSpace"][0] == "/CalGray"
    Image.new("LAB", (12, 9), (126, 140, 110)).save("lab.tif")
    lab, = convert("lab.tif", "-d")
    space, params = lab["/ColorSpace"]
    assert space == "/Lab" and params["/Range"] == [-127, 127, -127, 127]
    assert lab.get_data() == bytes([126, 140, 110]) * (12 * 9)

    Image.new("I;16", (12, 9), 107).save("depth.tif")
    result = subprocess.run(["./current", "depth.tif", "depth.pdf"], capture_output=True)
    assert result.returncode and b"with 16 bits per sample" in result.stderr
    print("PASS rotated inch and metric pages, CalGray, CIELab and 16-bit rejection")


def page_options():
    Image.new("L", (108, 72), 103).save("options.tif", dpi=(144, 144))
    page, = convert_pages("options.tif", "-p", "letter", "-F", "-b", "-f",
                          "-e", "20250102030405", "-c", "App", "-a", "Author",
                          "-t", "Title", "-s", "Subject", "-k", "Keys")
    assert (page.mediabox.width, page.mediabox.height) == (612, 792)
    assert page.pdf.trailer["/Root"]["/ViewerPreferences"]["/FitWindow"]
    obj, = page["/Resources"]["/XObject"].values()
    assert obj.get_object()["/Interpolate"]
    assert b"612.0000 0.0000 0.0000 408.0000 0.0000 192.0000 cm" in page.get_contents().get_data()
    for key, value in (("CreationDate", "D:20250102030405"), ("Creator", "App"),
                       ("Author", "Author"), ("Title", "Title"), ("Subject", "Subject"),
                       ("Keywords", "Keys")):
        assert page.pdf.metadata["/" + key] == value

    # Override both densities and use centimetres for the page dimensions.
    page, = convert_pages("options.tif", "-u", "m", "-w", "5.08", "-l", "7.62",
                          "-r", "o", "-x", "182.88", "-y", "182.88")
    assert (page.mediabox.width, page.mediabox.height) == (144, 216)
    assert b"108.0000 0.0000 0.0000 72.0000 18.0000 72.0000 cm" in page.get_contents().get_data()
    print("PASS paper size, centring, metric overrides, viewer preferences and document metadata")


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


def tile_orientation():
    # Maps from unrotated PDF coordinates to each TIFF orientation.
    transforms = [(1, 0, 0, 1, 0, 0), (-1, 0, 0, 1, 39, 0),
                  (-1, 0, 0, -1, 39, 25), (1, 0, 0, -1, 0, 25),
                  (0, -1, -1, 0, 25, 39), (0, -1, 1, 0, 0, 39),
                  (0, 1, 1, 0, 0, 0), (0, 1, -1, 0, 25, 0)]
    for orientation, (a, b, c, d, e, f) in enumerate(transforms, 1):
        subprocess.run(["./current", "--zip-tiles", "zip.tif", str(orientation)], check=True)
        page, = convert_pages("zip.tif")
        size = (39, 25) if orientation <= 4 else (25, 39)
        assert (page.mediabox.width, page.mediabox.height) == size
        matrices = [args for args, op in page.get_contents().operations if op == b"cm"]
        objects = page["/Resources"]["/XObject"]
        assert len(matrices) == len(objects) == 6
        for i, transform in enumerate(matrices):
            x, y = 16 * (i % 3), 9 if i < 3 else 0
            width, height = min(16, 39 - x), 16 if i < 3 else 9
            assert transform == [a * width, b * width, c * height, d * height,
                                 a * x + c * y + e, b * x + d * y + f]
            obj = objects[f"/Im1_{i + 1}"]
            assert obj["/Filter"] == "/FlateDecode"
            assert obj.get_data() == bytes((13 * (row * 48 + col) + 31 * i) % 256
                                           for row in range(height) for col in range(width * 3))
    print("PASS all eight orientations, six tile transforms and exact cropped Deflate pixels")


def tile_samples():
    subprocess.run(["./current", "--planar-tiles", "planar.tif"], check=True)
    left, right = convert("planar.tif", "-d")
    assert left.get_data() == bytes([10, 50, 90]) * 256
    assert right.get_data() == bytes([30, 70, 110]) * 256

    subprocess.run(["./current", "--jpeg-tiles", "jpeg.tif"], check=True)
    objects = convert("jpeg.tif")
    with Image.open("jpeg.tif") as image:
        offsets, lengths, tables = (image.tag_v2[tag] for tag in (324, 325, 347))
    data = Path("jpeg.tif").read_bytes()
    assert len(objects) == len(offsets) == len(lengths) == 6
    for obj, offset, length in zip(objects, offsets, lengths):
        assert obj["/Filter"] == "/DCTDecode"
        assert obj.get_data() == tables[:-2] + data[offset + 2:offset + length]
    print("PASS planar colour interleaving and byte-exact JPEG tile passthrough")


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
        multipage()
        page_directories()
        page_metadata()
        page_options()
        transfer_function()
        colors()
        jpeg_strips()
        jpeg_tiles()
        tile_orientation()
        tile_samples()
        jpeg_frame()
        jpeg_local_tables()
        split_tables()
        ccitt_dimensions()
