#!/usr/bin/env python3
"""Check reduced page coverage, tile alignment and optional paired measurements."""
import argparse
import io
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

from PIL import Image, ImageChops, ImageStat


def tool(prefix, name, *args):
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))
    return subprocess.check_output([prefix / "bin" / name, *args], env=env, timeout=90)


def render(prefix, path, page, fmt, *options):
    start = time.monotonic()
    data = tool(prefix, "ddjvu", f"-format={fmt}", f"-page={page}", *options, path, "-")
    elapsed = time.monotonic() - start
    with Image.open(io.BytesIO(data)) as im:
        return im.copy(), elapsed


def same(a, b, label):
    if a.size != b.size or a.mode != b.mode or a.tobytes() != b.tobytes():
        raise SystemExit(f"Pixel mismatch: {label}")


def exact(prefix, work):
    # Compare against a literal area integral on an odd-sized bitonal sample.
    path = work / "strokes.djvu"
    w, h = 79, 53
    pbm = work / "strokes.pbm"
    image = Image.new("1", (w, h))
    image.putdata([255 if (x + 3*y) % 7 and x != 20 else 0
                   for y in range(h) for x in range(w)])
    image.save(pbm)
    tool(prefix, "cjb2", pbm, path)
    for rotation in range(4):
        tool(prefix, "djvused", "-s", "-e", f"select 1; set-rotation {rotation}", path)
        full, _ = render(prefix, path, 1, "pgm", "-1")
        w, h = full.size
        rw, rh = (31, 21) if w > h else (21, 31)
        scaled, _ = render(prefix, path, 1, "pgm", f"-size={rw}x{rh}", "-aspect=no")
        expected = Image.new("L", (rw, rh))
        for y in range(rh):
            for x in range(rw):
                total = 0
                for j in range(y*h//rh, ((y+1)*h+rh-1)//rh):
                    dy = min((j+1)*rh, (y+1)*h) - max(j*rh, y*h)
                    for i in range(x*w//rw, ((x+1)*w+rw-1)//rw):
                        dx = min((i+1)*rw, (x+1)*w) - max(i*rw, x*w)
                        total += dx * dy * full.getpixel((i, j))
                expected.putpixel((x, y), (total+w*h//2)//(w*h))
        same(scaled, expected, f"exact coverage, rotation {rotation}")
    print("PASS #18: native coverage and all four orientations")


def sample(args, name, page, fmt):
    path = args.source / "doc" / name
    full, _ = render(args.prefix, path, page, fmt, "-1")
    for percent in (13, 39, 50, 73):
        w, h = [round(n * percent / 100) for n in full.size]
        options = [f"-size={w}x{h}", "-aspect=no"]
        image, _ = render(args.prefix, path, page, fmt, *options)
        if image.size != (w, h):
            raise SystemExit("Incorrect output dimensions")
        tile, _ = render(args.prefix, path, page, fmt, *options, "-segment=119x122+37+59")
        same(tile, image.crop((37, h-181, 156, h-59)), f"{name} {page} {percent}%")
        if not args.baseline:
            continue
        old, _ = render(args.baseline, path, page, fmt, *options)
        if percent == 50:
            same(image, old, "integral half scale")
        reference = full.resize((w, h), Image.Resampling.LANCZOS)

        def difference(im):
            return statistics.mean(ImageStat.Stat(ImageChops.difference(im, reference)).mean)

        times = {args.baseline: [], args.prefix: []}
        order = [args.baseline, args.prefix]
        for _ in range(args.runs):
            for prefix in order:
                _, elapsed = render(prefix, path, page, fmt, *options)
                times[prefix].append(elapsed)
            order.reverse()
        before, after = [statistics.median(v) for v in times.values()]
        print(f"{name} {page} {percent}% MAE {difference(old):.3f} -> {difference(image):.3f}, "
              f"median {before:.4f} s -> {after:.4f} s")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--runs", type=int, default=3)
    args = parser.parse_args()
    if args.runs < 1 or (args.baseline and args.baseline.resolve() == args.prefix.resolve()):
        parser.error("Use positive repetitions and separate prefixes")
    with tempfile.TemporaryDirectory() as tmp:
        exact(args.prefix, Path(tmp))
    for book, number, mode in (("djvulibre-book-en.djvu", 1, "pgm"),
                               ("djvulibre-book-en.djvu", 2, "pgm"),
                               ("lizard2002.djvu", 1, "ppm"),
                               ("djvulibre-book-ru.djvu", 5, "ppm")):
        sample(args, book, number, mode)
    print("PASS #18: 16 grayscale and color tiles")
