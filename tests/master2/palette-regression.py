#!/usr/bin/env python3
"""Check cpaldjvu split colors for issue 45. Pass an install prefix and source tree."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


RED, BLUE, GREEN = b"\xff\0\0", b"\0\0\xff", b"\0\x80\0"


def cases():
    # The grid uses dpi clamped to [200, 500]. Cross two grid boundaries
    # to cover both the middle and final fragments of a single run.
    for dpi, size in ((25, 200), (300, 300), (6000, 500)):
        for length in (size - 1, size, size + 1, 2 * size + 1):
            for vertical in (False, True):
                name = f"{dpi}dpi {'vertical' if vertical else 'horizontal'} {length}px"
                width, height = length + 40, 160
                bars = [(20, 16 + i * 48, length, 24, color)
                        for i, color in enumerate((RED, BLUE, GREEN))]
                if vertical:
                    width, height = height, width
                    bars = [(y, x, h, w, c) for x, y, w, h, c in bars]
                yield name, dpi, width, height, bars

    # Original three-color example and a tall bar straddling a column boundary.
    yield "450px stripes", 300, 600, 350, [
        (20, 20 + i * 100, 450, 61, color) for i, color in enumerate((RED, BLUE, GREEN))]
    yield "vertical seam", 300, 600, 600, [
        (295 + i * 100, 20, 61, 450, color) for i, color in enumerate((RED, BLUE, GREEN))]
    # Runs are scanned from the bottom. Component zero must not absorb a
    # small black mark with palette index zero in the same grid cell.
    yield "palette zero", 300, 280, 400, [(10, 5, 21, 380, RED), (50, 360, 1, 1, b"\0\0\0")]
    yield "separate bars", 300, 280, 400, [(10, 5, 21, 380, RED), (50, 10, 21, 380, RED)]

    # Bottom-up analysis gives each red leg its own ID before the bridge
    # joins them. The blue interior touches both legs but stays separate.
    yield "color bridge", 300, 64, 48, [
        (4, 10, 5, 20, RED), (20, 10, 5, 20, RED),
        (4, 6, 21, 4, RED), (9, 10, 11, 14, BLUE)]
    # Eight-connectivity joins the two red squares at one corner.
    yield "diagonal colors", 300, 64, 48, [
        (4, 4, 8, 8, RED), (12, 12, 8, 8, RED), (20, 20, 8, 8, GREEN)]


def check_case(run, folder, name, dpi, width, height, bars):
    pixels = bytearray(b"\xff" * (width * height * 3))
    for x, y, w, h, color in bars:
        for row in range(y, y + h):
            start = (row * width + x) * 3
            pixels[start:start + w * 3] = color * w
    header = f"P6\n{width} {height}\n255\n".encode("ascii")
    (folder / "input.ppm").write_bytes(header + pixels)
    run("cpaldjvu", "-dpi", str(dpi), "input.ppm", "image.djvu")

    # Isolate the palette from the lossy IW44 background. Also check the
    # normal composite rendering for the original example.
    modes = ["foreground", "color"] if name == "450px stripes" else ["foreground"]
    for mode in modes:
        run("ddjvu", "-1", "-format=ppm", f"-mode={mode}", "image.djvu", "decoded.ppm")
        data = (folder / "decoded.ppm").read_bytes()
        if not data.startswith(header) or len(data) != len(header) + len(pixels):
            raise ValueError(f"{mode}: wrong PPM format or dimensions")
        decoded = data[len(header):]
        if pixels != decoded:
            k = next(i for i, pair in enumerate(zip(pixels, decoded)) if pair[0] != pair[1])
            y, x = divmod(k // 3, width)
            k -= k % 3
            raise ValueError(f"{mode}: ({x}, {y}) expected RGB {tuple(pixels[k:k+3])}, "
                             f"got {tuple(decoded[k:k+3])}")

    # Each separate bar spans two grid cells. Both connectivity examples
    # should encode exactly one blit per color.
    expected = {"separate bars": 4, "color bridge": 2, "diagonal colors": 2}
    if name in expected:
        # FGbz stores one 24-bit count after the palette, one entry per blit.
        run("djvuextract", "image.djvu", "FGbz=colors")
        palette = (folder / "colors").read_bytes()
        offset = 3 + 3 * int.from_bytes(palette[1:3], "big")
        count = int.from_bytes(palette[offset:offset+3], "big")
        if count != expected[name]:
            raise ValueError(f"expected {expected[name]} blits, got {count}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("source", type=Path)
    args = parser.parse_args()
    if not (args.source / "tools" / "cpaldjvu.cpp").is_file():
        parser.error("expected a DjVuLibre source tree")
    prefix = args.prefix.resolve()
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))
    failures = []
    for total, case in enumerate(cases(), 1):
        with tempfile.TemporaryDirectory(prefix="djvu-palette-") as directory:
            def run(tool, *options):
                subprocess.run([prefix / "bin" / tool, *options], cwd=directory, env=env,
                               check=True, capture_output=True, timeout=30)
            try:
                check_case(run, Path(directory), *case)
            except (subprocess.SubprocessError, ValueError) as error:
                failures.append(f"{case[0]}: {error}")
    if failures:
        raise SystemExit("\n".join(failures + [f"FAIL: {len(failures)} of {total} cases"]))
    print(f"PASS: cpaldjvu issue 45, {total} palette cases")


if __name__ == "__main__":
    main()
