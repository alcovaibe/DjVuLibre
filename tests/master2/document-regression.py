#!/usr/bin/env python3
"""Exercise document workflows on Linux with an installed prefix and source tree."""

import argparse
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile


def check(condition, message):
    if not condition:
        raise SystemExit(message)


def test(prefix, source, work):
    book = source / "doc" / "djvulibre-book-ru.djvu"
    config = prefix / "share" / "djvu" / "osi"
    lib = prefix / "lib"
    env = dict(os.environ, LC_ALL="C.UTF-8", DJVU_CONFIG_DIR=str(config))
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(lib), env.get("LD_LIBRARY_PATH"))))

    def run(tool, *args, language="en", reject=False):
        program = work / tool if tool in ("save-pages", "save-job") else prefix / "bin" / tool
        result = subprocess.run([program, *args], cwd=work, env=dict(env, LANGUAGE=language),
                                capture_output=True, timeout=40)
        expected = 1 if reject else 0
        check(result.returncode == expected,
              f"{tool} {args} returned {result.returncode}: {result.stderr.decode(errors='replace')}")
        return result.stdout

    def render(path, page, *flags):
        data = run("ddjvu", "-format=pgm", f"-page={page}", *flags, path, "-")
        magic, size, maximum, raster = data.split(b"\n", 3)
        w, h = map(int, size.split())
        check(magic == b"P5" and maximum == b"255" and len(raster) == w * h, "Expected 8-bit PGM")
        return w, h, raster

    def outline(path):
        return run("djvused", "-u", "-e", "print-outline", path).decode("utf-8").strip()

    check((prefix / "include/libdjvu/ddjvuapi.h").is_file(), "Missing installed ddjvuapi.h")
    for name in ("save-pages", "save-job"):
        subprocess.run(["cc", "-std=c11", "-O3", "-Wall", "-Wextra", "-Werror", "-pthread",
                        f"-I{prefix / 'include'}", "-c", source / "tests/master2" / (name + ".c"),
                        "-o", name + ".o"], cwd=work, check=True)
        if (lib / "libdjvulibre.so").is_file():
            link = ["cc", name + ".o", f"-L{lib}", "-ldjvulibre"]
        else:
            check((lib / "libdjvulibre.a").is_file(), "Missing installed library")
            flags = subprocess.check_output(["pkg-config", "--static", "--libs",
                                             lib / "pkgconfig/ddjvuapi.pc"], text=True)
            link = ["c++", name + ".o", *shlex.split(flags)]
        subprocess.run([*link, "-o", name], cwd=work, check=True)
    check((config / "languages.xml").is_file(), "Missing languages.xml")
    for lang in ("en", "cs", "de", "fr", "ja", "zh"):
        check((config / lang / "messages.xml").is_file(), f"Missing {lang} messages")
        output = work / f"{lang}.djvu"
        run("save-pages", book, output, "-pages=2", language=lang)
        check(run("djvused", "-e", "n", output).strip() == b"1", f"Failed with LANGUAGE={lang}")
    print("PASS #48: context creation and save with six LANGUAGE settings")

    copy = work / "Книга.djvu"
    shutil.copyfile(book, copy)
    marks = '(bookmarks ("Раздел А" "#2" ("Été 東京" "#3")) ("Низ страницы" "#5"))'
    sidecar = work / "outline.txt"
    sidecar.write_text(marks, encoding="utf-8")
    run("djvused", "-s", "-e", "set-outline outline.txt", copy)
    sidecar.unlink()
    (work / "moved").mkdir()
    copy = copy.rename(work / "moved" / copy.name)
    tokens = r'"[^"]*"|[^\s()]+|[()]'
    check(re.findall(tokens, outline(copy)) == re.findall(tokens, marks), "Changed outline")
    check(run("djvused", "-e", "n", copy).strip() == b"48", "Changed page count")
    text = run("djvutxt", book)
    check(text and run("djvutxt", copy) == text, "Changed page text")
    print("PASS #27: nested Unicode bookmarks survived a move without their input file")

    for scale, w, h, x, y in (("-1", 192, 126, 361, 2992), ("-1", 400, 500, 630, 1660),
                              ("-2", 200, 250, 315, 830), ("-scale=150", 192, 126, 180, 520)):
        width, height, image = render(book, 1, scale)
        segment = f"-segment={w}x{h}+{x}+{y}"
        # ddjvu measures y from the bottom. PGM stores the top row first.
        crop = b"".join(image[r*width+x:r*width+x+w] for r in range(height-y-h, height-y))
        check(min(crop) != max(crop) and render(book, 1, scale, segment) == (w, h, crop),
              f"Crop mismatch at {scale} {segment}")
    print("PASS #28: four pixel-exact segments at original, half and 150 dpi scales")

    subset = work / "Выборка.djvu"
    run("save-pages", copy, subset, "-pages=2-3,5")
    check(run("djvused", "-e", "n", subset).strip() == b"3", "Wrong subset length")
    check(not outline(subset), "Recheck subset bookmark behavior and update the example")
    for index, page in enumerate((2, 3, 5), 1):
        text = run("djvutxt", f"-page={page}", book)
        check(text and run("djvutxt", f"-page={index}", subset) == text, f"Text of page {page}")
        check(render(book, page, "-1") == render(subset, index, "-1"), f"Pixels of page {page}")
    for path in (copy, subset):
        before = path.read_bytes()
        run("save-pages", copy, path, "-pages=1", reject=True)
        check(path.read_bytes() == before, f"Overwrote {path}")
    for pages in ("0", "49", "3-2", "2,2", "2-3-5", ""):
        output = work / "invalid.djvu"
        run("save-pages", copy, output, "-pages=" + pages, reject=True)
        check(not output.exists(), f"Unexpected output for {pages}")
    # The installed command opts into outline remapping. The legacy API
    # example above intentionally exercises the unchanged default.
    selection = work / "selection.djvu"
    marks = ('(bookmarks ("omit" "#4") ("heading" "#1" ("keep" "#2" '
             '("Été 東京" "#nb0003.djvu")) ("omit too" "#48")) '
             '("five" "#5") ("site" "https://example.org/"))')
    expected = ('(bookmarks ("heading" "" ("keep" "#1" ("Été 東京" "#2"))) '
                '("five" "#3") ("site" "https://example.org/"))')
    sidecar.write_text(marks, encoding="utf-8")
    run("djvused", "-s", "-e", "set-outline outline.txt", copy)
    before = copy.read_bytes()
    run("djvm", "-s", copy, selection, "2-3,5")
    check(re.findall(tokens, outline(selection)) == re.findall(tokens, expected),
          "Incorrect remapped outline " + outline(selection))
    check(run("djvutxt", selection) == run("djvutxt", subset), "Selection OCR mismatch")
    for page in (1, 2, 3):
        check(render(selection, page, "-1") == render(subset, page, "-1"), "Pixel mismatch")
    target = work / "expanded"
    target.mkdir()
    target_index = target / "index.djvu"
    run("save-job", copy, f"-indirect={target_index}")
    complete = work / "complete.djvu"
    check(run("djvused", "-e", "n", complete).strip() == b"48", "Incomplete whole document")
    check(outline(complete) == outline(copy), "Whole-document outline changed")
    check(run("djvutxt", complete) == run("djvutxt", copy), "Whole-document OCR changed")
    check(outline(target_index) == outline(selection), "Indirect output outline changed")
    check(run("djvutxt", target_index) == run("djvutxt", selection), "Indirect output OCR changed")
    for page in (1, 2, 3):
        check(render(target_index, page, "-1") == render(selection, page, "-1"),
              f"Indirect output pixels changed on page {page}")
    print("PASS whole and indirect save jobs on one document")
    saved = selection.read_bytes()
    for path in (selection, copy):
        run("djvm", "-s", copy, path, "1", reject=True)
    check(copy.read_bytes() == before and selection.read_bytes() == saved, "Overwrote input or output")
    for bad in ("0", "49", "3-2", "2,2", "2-3-5", "", "2,"):
        run("djvm", "-s", copy, output, bad, reject=True)
        check(not output.exists(), f"Unexpected output for {bad}")
    indirect = work / "indirect"
    indirect.mkdir()
    index = indirect / "index.djvu"
    run("djvmcvt", "-i", copy, indirect, index.name)
    extracted = work / "indirect.djvu"
    run("djvm", "-save", index, extracted, "2-3,5")
    check(run("djvutxt", extracted) == run("djvutxt", selection), "Indirect OCR mismatch")
    check(outline(extracted) == outline(selection), "Indirect outline mismatch")
    print("PASS #38: bundled and indirect sources, retained headings, IDs, URLs and page numbers")
    run("djvused", "-s", "-e", "remove-outline", copy)
    check(not outline(copy), "Failed to remove bookmarks")
    print("PASS #38: pages 2, 3, 5 match at native resolution and in text, overwrite refused")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("source", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="djvu-docs-") as temp:
        test(args.prefix.resolve(), args.source.resolve(), Path(temp).resolve())
