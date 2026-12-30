#!/usr/bin/env python3
"""Check ddjvu compression choices on the full and small master2 profiles."""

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
    """Read scalar SHORT/LONG tags in the first classic TIFF directory."""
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
        data = (folder / "out.pdf").read_bytes()
        if b"Producing " + codec + b" file." not in log or not data.startswith(b"%PDF-"):
            raise ValueError(f"{page} {options} incorrect temporary TIFF codec or PDF header")
        if (marker and marker not in data) or (not marker and b"/Filter" in data):
            raise ValueError(f"{page} {options} unexpected PDF filter")
    return f"{len(tiffs)} TIFF and {len(pdfs)} PDF cases"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("profile", choices=["full", "small"])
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
        summary = check_compression(run, folder, args.profile)
        print(f"PASS: ddjvu {args.profile}, {summary}")


if __name__ == "__main__":
    main()
