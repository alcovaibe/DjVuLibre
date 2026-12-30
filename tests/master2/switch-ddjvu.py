#!/usr/bin/env python3
"""Check ddjvu options, page selection, compression, R4 runs and TIFF scanlines."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def fixture(run, folder):
    (folder / "bars.pbm").write_bytes(b"P4\n160 96\n" + b"\x00\xf0"*960)
    (folder / "color.ppm").write_bytes(
        b"P6\n160 96\n255\n" + b"".join(bytes((x, y, x+y)) for y in range(96) for x in range(160)))
    run("cjb2", "bars.pbm", "bars.djvu")
    run("c44", "color.ppm", "color.djvu")


def tiff_tags(data):
    """Read scalar SHORT/LONG/RATIONAL tags in the first classic TIFF directory."""
    order = {b"II": "little", b"MM": "big"}[data[:2]]

    def integer(offset, size):
        return int.from_bytes(data[offset:offset+size], order)

    if integer(2, 2) != 42:
        raise ValueError("invalid TIFF header")
    start = integer(4, 4)
    tags = {}
    for i in range(integer(start, 2)):
        entry = start + 2 + i*12
        kind = integer(entry+2, 2)
        if kind in (3, 4) and integer(entry+4, 4) == 1:
            tags[integer(entry, 2)] = integer(entry+8, 2 if kind == 3 else 4)
        elif kind == 5 and integer(entry+4, 4) == 1:
            offset = integer(entry+8, 4)
            tags[integer(entry, 2)] = integer(offset, 4) / integer(offset+4, 4)
    return tags


def check_compression(run, folder, profile):
    if profile == "small":
        for fmt in ("tiff", "pdf"):
            error = run("ddjvu", f"-format={fmt}", "color.djvu", "out", fail=True)
            if f"{fmt.upper()} output is not compiled".encode() not in error:
                raise ValueError(f"{fmt} diagnostic changed: {error!r}")
        return "2 disabled formats"

    # Compression tag 259 distinguishes JPEG, PackBits, Deflate, LZW,
    # CCITT Group 4 and uncompressed output independently of verbose text.
    tiffs = [
        ("color", (), 32773),
        ("color", ("-quality=25",), 7),
        ("color", ("-quality=100",), 7),
        ("color", ("-quality=101",), 32773),
        ("color", ("-quality=zip",), 32946),
        ("color", ("-quality=lzw",), 5),
        ("color", ("-quality=raw",), 1),
        ("bars", ("-quality=zip",), 4),
        ("bars", ("-quality=75",), 4),
        ("bars", ("-quality=raw",), 1),
        ("bars", ("-subsample=2", "-quality=75"), 7),
    ]
    for page, options, expected in tiffs:
        run("ddjvu", "-format=tiff", *options, f"{page}.djvu", "out.tif")
        tags = tiff_tags((folder / "out.tif").read_bytes())
        if tags[259] != expected:
            raise ValueError(f"{page} {options} compression {tags[259]}, expected {expected}")

    # PDF converts a temporary TIFF. Its Deflate preference wins over
    # LZW but does not displace JPEG, Group 4 or an explicit raw request.
    pdfs = [
        ("color", (), b"TIFF/DEFLATE", b"/FlateDecode"),
        ("color", ("-quality=lzw",), b"TIFF/DEFLATE", b"/FlateDecode"),
        ("color", ("-quality=85",), b"TIFF/JPEG", b"/DCTDecode"),
        ("color", ("-quality=raw",), b"uncompressed TIFF", None),
        ("bars", ("-quality=zip",), b"TIFF/G4", b"/CCITTFaxDecode"),
    ]
    for page, options, codec, marker in pdfs:
        log = run("ddjvu", "-verbose", "-format=pdf", *options, f"{page}.djvu", "out.pdf")
        if b"TIFFWriteDirectorySec" in log:
            raise ValueError(f"{page} {options} unexpected TIFF directory diagnostic: {log!r}")
        data = (folder / "out.pdf").read_bytes()
        if b"Producing " + codec + b" file." not in log or not data.startswith(b"%PDF-"):
            raise ValueError(f"{page} {options} incorrect temporary TIFF codec or PDF header")
        if (marker and marker not in data) or (not marker and b"/Filter" in data):
            raise ValueError(f"{page} {options} unexpected PDF filter")
    return f"{len(tiffs)} TIFF and {len(pdfs)} PDF cases"


def check_rle(run, folder):
    # Cover the one- and two-byte boundaries, a run crossing the maximum
    # 14-bit length, rows starting with black, and alternating pixels.
    width = 16392
    rows = [[width], [0, width], [191, 192, 16009], [16383, 9], [0, 16384, 8],
            [192, 191, 16009], [1, 1, 1, 1, width-4]]
    packed = bytearray()
    for row in rows:
        bits = "".join(str(i % 2)*length for i, length in enumerate(row))
        packed.extend(int(bits, 2).to_bytes(width//8, "big"))
    (folder / "runs.pbm").write_bytes(b"P4\n16392 7\n" + packed)
    run("cjb2", "runs.pbm", "runs.djvu")
    log = run("ddjvu", "-verbose", "-format=rle", "runs.djvu", "runs.rle")
    expected = b"R4\n16392 7\n" + bytes.fromhex(
        "ffff0009 00ffff0009 bfc0c0fe89 ffff09 00ffff000108 c0c0bffe89 01010101ffff0005")
    if b"Producing RLE file." not in log or (folder / "runs.rle").read_bytes() != expected:
        raise ValueError("R4 runs or verbose diagnostic changed")


def check_scanlines(run, folder):
    # A single uncompressed strip lets us compare the actual TIFF bytes
    # to the matching PNM writer without needing another image library.
    cases = [
        ("bars", "pbm", "-1", 300, 0, 1, b"P4\n57 33\n"),
        ("bars", "pgm", "-2", 150, 1, 1, b"P5\n57 33\n255\n"),
        ("color", "ppm", "-2", 50, 2, 3, b"P6\n57 33\n255\n"),
    ]
    for page, fmt, scale, dpi, photo, samples, header in cases:
        args = (scale, "-segment=57x33+4+5", f"{page}.djvu")
        run("ddjvu", f"-format={fmt}", *args, "out.pnm")
        run("ddjvu", "-format=tiff", "-quality=raw", *args, "out.tif")
        tiff = (folder / "out.tif").read_bytes()
        tags = tiff_tags(tiff)
        expected = {256: 57, 257: 33, 259: 1, 262: photo, 274: 1, 277: samples,
                    278: 64, 282: dpi, 283: dpi, 284: 1}
        if any(tags.get(k) != v for k, v in expected.items()):
            raise ValueError(f"{fmt} unexpected TIFF tags: {tags}")
        start = tags[273]
        if (folder / "out.pnm").read_bytes() != header + tiff[start:start+tags[279]]:
            raise ValueError(f"{fmt} TIFF and PNM scanlines differ")


def check_options(folder, prefix, baseline, run):
    """Check selected CLI contracts even without a reference installation."""
    run("djvm", "-c", "both.djvu", "bars.djvu", "color.djvu")
    checks = 0

    def execute(root, options):
        exe = "ddjvu.exe" if os.name == "nt" else "ddjvu"
        env = dict(os.environ, LC_ALL="C")
        env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (
            str(root / "lib"), str(root / "lib64"), env.get("LD_LIBRARY_PATH"))))
        result = subprocess.run([root / "bin" / exe, *options], env=env, cwd=folder,
                                capture_output=True, timeout=30)
        files = {}
        for file in folder.glob("page-*.pnm"):
            files[file.name] = file.read_bytes()
            file.unlink()
        return result.returncode, result.stdout, result.stderr, files

    def check(*options, error=None):
        nonlocal checks
        actual = execute(prefix, options)
        if baseline and actual != execute(baseline, options):
            raise ValueError(f"{options}: status, output, diagnostics or page files changed")
        checks += 1
        status, data, log, files = actual
        if error is not None:
            if os.name == "nt":
                log = log.replace(b"\r\n", b"\n")
            if status != 10 or log != b"ddjvu: " + error + b"\n":
                raise ValueError(f"{options}: expected {error!r}, got {status} {log!r}")
        elif status != 0 or log:
            raise ValueError(f"{options}: unexpected {status} {log!r}")
        return data, files

    def raster(*options):
        data, _ = check(*options, "both.djvu", "-")
        if not data:
            raise ValueError(f"{options}: missing raster")
        return data

    for legacy, modern in (
        (("-black",), ("-mode=black",)),
        (("-foreground",), ("-mode=fg",)),
        (("-background",), ("-mode=bg",)),
        (("-mode=stencil",), ("-mode=mask",)),
        (("-rle",), ("-format=rle",)),
        (("-scale", "50"), ("--scale=50%",)),
        (("-2",), ("-subsample=2",)),
        (("-size", "51x73", "-aspect"), ("-size=51x73", "-aspect=no")),
        (("-segment", "33x19-1-2"), ("-segment=33x19-1-2",)),
        (("-page", "2"), ("-pages=$",)),
        (("-jpeg",), ("-quality=100",)),
        (("-quality=deflate",), ("-quality=zip",)),
        (("-quality=uncompressed",), ("-quality=raw",)),
    ):
        if raster(*legacy) != raster(*modern):
            raise ValueError(f"{legacy} differs from {modern}")

    args = ("-format=pnm", "-1")
    first = raster(*args, "-page=1")
    last = raster(*args, "-page=2")
    if not first.startswith(b"P4\n160 96\n") or not last.startswith(b"P6\n160 96\n255\n"):
        raise ValueError("PNM pixel style changed")
    if raster(*args, "-page= $-1, 0-99") != last + first + first + last:
        raise ValueError("Reverse, repeated or clamped page order changed")
    data, files = check(*args, "-eachpage", "-page=$-1", "both.djvu", "page-%02d.pnm")
    if data or files != {"page-01.pnm": first, "page-02.pnm": last}:
        raise ValueError("Per-page filenames or output changed")
    if not raster("-format=ppm", "-page=2", "-size=51x73", "-aspect=yes").startswith(
            b"P6\n51 30\n255\n"):
        raise ValueError("Aspect-preserving size changed")

    for options, message in (
        (("-scale",), b"option '-scale' needs an argument."),
        (("-subsample", "2"), b"option '-subsample' needs an argument."),
        (("-skip=yes",), b"option '-skip' needs no argument."),
        (("-v=no",), b"option '-v' needs no argument."),
        (("-pdftext=1",), b"option '-pdftext' needs no argument."),
        (("-eachpage=1",), b"option '-eachpage' needs no argument."),
        (("-scale=100", "--size=5x6"), b"option '--size=5x6' conflicts with another option."),
        (("-mode=fg", "-black"), b"option 'mode' specified multiple times."),
        (("-page=1", "-pages=2"), b"option 'pages' specified multiple times."),
        (("-aspect=maybe",), b"valid arguments for option '-aspect' are 'yes' or 'no'."),
        (("-scale=1000",), b"valid arguments for option '-scale' range from 1% to 999%."),
        (("-quality=24",), b"valid arguments for option '-quality' an integer between 25 and 150."),
        (("-format=gif",), b"valid arguments for option '-format' are: pbm,pgm,ppm,pnm,rle,tiff,pdf."),
        (("-size=20x20+1+2",), b"valid arguments for option '-size' have the form <width>x<height>."),
        (("-page=1,,2", "both.djvu", "-"), b"invalid page specification: 1,,2"),
        (("--invalid",), b"Invalid option '--invalid'. Try 'ddjvu --help'."),
    ):
        check(*options, error=message)
    return f"{checks} option and page selection cases"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("profile", choices=["full", "small"])
    parser.add_argument("--baseline", type=Path, help="installed reference with the same profile")
    args = parser.parse_args()
    prefix = args.prefix.resolve()
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))
    with tempfile.TemporaryDirectory(prefix="ddjvu-switch-") as tmp:
        folder = Path(tmp)

        def run(tool, *options, fail=False):
            exe = tool + (".exe" if os.name == "nt" else "")
            result = subprocess.run([prefix / "bin" / exe, *options], env=env, cwd=folder,
                                    capture_output=True, timeout=30)
            if (result.returncode != 0) != fail:
                raise ValueError(f"{tool} {options} returned {result.returncode}: {result.stderr!r}")
            return result.stderr

        fixture(run, folder)
        summary = check_options(folder, prefix, args.baseline.resolve() if args.baseline else None, run)
        summary += ", " + check_compression(run, folder, args.profile)
        check_rle(run, folder)
        if args.profile == "full":
            check_scanlines(run, folder)
            summary += ", three scanline comparisons"
        print(f"PASS: ddjvu {args.profile}, {summary}, seven RLE rows")


if __name__ == "__main__":
    main()
