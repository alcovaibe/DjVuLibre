#!/usr/bin/env python3
"""Check logical PDF page titles from number tree through DjVu rendering."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from pypdf import PdfWriter
from pypdf.generic import (ArrayObject, DecodedStreamObject, DictionaryObject,
                           NameObject, NumberObject, TextStringObject)


PREFIX = 'Прил. "А" # ; \\ 東京'
TITLES = ["i", "ii", "1", "2", PREFIX, "IX", "AA", "BB", "a", "b"]


def check(ok, why):
    if not ok:
        raise SystemExit(why)


def create_pdf(path, labels=True, malformed=False):
    writer = PdfWriter()
    for i in range(len(TITLES)):
        page = writer.add_blank_page(64, 32)
        stream = DecodedStreamObject()
        stream.set_data(f"{2 + i * 5} 8 4 16 re f\n".encode("ascii"))
        page.replace_contents(stream)
    writer.add_outline_item("Opening", 0)
    writer.add_outline_item("Last", len(TITLES) - 1)
    if labels:
        # Page 2 still uses the first range, beyond that leaf's final key.
        kids = ArrayObject()
        for ranges in ([(0, "/r", 1)], [(2, "/D", 1), (4, None, 1)],
                       [(5, "/R", 9), (6, "/A", 27), (8, "/a", 1)]):
            nums = ArrayObject()
            for page, style, first in ranges:
                label = DictionaryObject()
                if style:
                    label[NameObject("/S")] = NameObject(style)
                    label[NameObject("/St")] = NumberObject(first)
                else:
                    label[NameObject("/P")] = TextStringObject(PREFIX)
                nums.extend([NumberObject(page), label])
            if malformed:
                nums.pop()
            limits = ArrayObject([NumberObject(ranges[0][0]), NumberObject(ranges[-1][0])])
            node = DictionaryObject({NameObject("/Nums"): nums, NameObject("/Limits"): limits})
            kids.append(writer._add_object(node))
        writer.root_object[NameObject("/PageLabels")] = DictionaryObject({NameObject("/Kids"): kids})
    writer.write(path)


def exercise(prefix, work, gs):
    env = dict(os.environ, LC_ALL="C.UTF-8", DJVUSED=str(prefix / "bin/djvused"),
               CSEPDJVU=str(prefix / "bin/csepdjvu"))
    env["PATH"] = str(prefix / "bin") + os.pathsep + env["PATH"]
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))

    def run(name, *args, fail=False):
        result = subprocess.run([prefix / "bin" / name, *args], cwd=work, env=env,
                                capture_output=True, timeout=60)
        check(bool(result.returncode) == fail and b"Traceback" not in result.stderr,
              f"{name} status {result.returncode}: {result.stderr!r}")
        return result

    def labels(book):
        listing = run("djvused", "-u", "-e", "ls", book).stdout.decode("utf-8")
        rows = [line.partition(" T=")[2] for line in listing.splitlines() if re.match(r" *\d+ P ", line)]
        check(rows == TITLES, f"Unexpected DjVu page titles {rows!r}")

    def outline(book):
        return run("djvused", "-u", "-e", "print-outline", book).stdout

    def same_pixels(a, b):
        for page in range(1, len(TITLES) + 1):
            images = [run("ddjvu", "-1", "-format=pbm", f"-page={page}", item, "-").stdout
                      for item in (a, b)]
            check(images[0] and images[0] == images[1], f"Image changed on page {page}")

    pdf = work / "number tree.pdf"
    create_pdf(pdf)
    create_pdf(work / "absent.pdf", labels=False)
    create_pdf(work / "invalid.pdf", malformed=True)
    with (work / "pages.sep").open("wb") as stream:
        for i in range(len(TITLES)):
            x = 2 + i * 5
            stream.write(b"R4 64 32\n" + bytes([64]) * 8 + bytes((x, 4, 60-x)) * 16 + bytes([64]) * 8)
            if i == 0:
                stream.write(b"# B 0 (Existing) (#2)\n")
                (work / "one.sep").write_bytes(b"R4 64 32\n" + bytes([64]) * 32)
    run("csepdjvu", "pages.sep", "original.djvu")
    run("csepdjvu", "one.sep", "short.djvu")
    run("djvu-bookmarks.py", "--page-labels", pdf, "original.djvu", "titles.djvu")
    labels("titles.djvu")
    before = outline("original.djvu")
    check(b"Existing" in before and before == outline("titles.djvu"), "Existing outline lost")
    same_pixels("original.djvu", "titles.djvu")
    for src, book in (("absent.pdf", "original.djvu"), ("invalid.pdf", "original.djvu"),
                      (pdf, "short.djvu")):
        run("djvu-bookmarks.py", "--page-labels", src, book, "rejected.djvu", fail=True)
        check(not (work / "rejected.djvu").exists(), "Published an invalid result")
    print("PASS #21: number tree, styles, Unicode quoting, existing outline, pixels and rejection cases")

    if not gs:
        return
    env["GSDJVU"] = str(gs.resolve(strict=True))
    for options, book in (([], "automatic.djvu"), (["--no-page-labels"], "native.djvu"),
                          (["--page-labels", "--recover-bookmarks"], "both.djvu")):
        result = run("djvudigital", "--dpi=72", *options, pdf, book)
        if book == "native.djvu":
            check(b"Transferred " not in result.stderr, "Option to disable transfer ignored")
        else:
            labels(book)
            check(b"Transferred 10 PDF page labels" in result.stderr, "Transfer not reported")
    check(b"Opening" in outline("both.djvu") and b"Last" in outline("both.djvu"),
          "Combined conversion lost PDF outline")
    same_pixels("native.djvu", "both.djvu")
    for opt in ("--gsarg=-dFirstPage=2", "--cseparg=-v", "--sepfile"):
        dry = run("djvudigital", "--dryrun", opt, pdf, "unused")
        check(b"djvu-bookmarks" not in dry.stdout, "Unexpected automatic transfer")
        run("djvudigital", "--page-labels", opt, pdf, "unused", fail=True)
    run("djvudigital", "--page-labels", pdf, "automatic.djvu", fail=True)
    run("djvudigital", "--page-labels", "absent.pdf", "unused", fail=True)
    check(not (work / "unused").exists(), "Published unexpected output")
    print("PASS #21: real djvusep automatic, opt-out, combined recovery and backend guards")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("--gsdjvu", type=Path, help="Ghostscript binary with djvusep")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exercise(args.prefix.resolve(), Path(tmp).resolve(), args.gsdjvu)
