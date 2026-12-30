#!/usr/bin/env python3
"""Exercise PDF bookmark recovery with real PDF pages and a temporary DjVu."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from pypdf import PdfWriter
from pypdf.generic import (ArrayObject, DecodedStreamObject, DictionaryObject,
                           NameObject, NullObject, TextStringObject)


def check(ok, why):
    if not ok:
        raise SystemExit(why)


def create_pdf(path):
    writer = PdfWriter()
    for x in (8, 24):
        page = writer.add_blank_page(64, 32)
        stream = DecodedStreamObject()
        stream.set_data(f"{x} 8 8 16 re f\n".encode("ascii"))
        page.replace_contents(stream)

    parent = writer.add_outline_item('Глава "A" \\ B', 1)
    first = parent.get_object()
    del first["/A"]
    # Original report: /FitH is missing its top coordinate.
    first[NameObject("/Dest")] = ArrayObject([writer.pages[1].indirect_reference,
                                             NameObject("/FitH")])
    writer.add_outline_item("東京", 0, parent=parent)
    named = writer.add_named_destination("part", 1)
    named.get_object()["/D"].pop()
    link = writer.add_outline_item("Named", 1, parent=parent)
    link.get_object()["/A"][NameObject("/D")] = TextStringObject("part")
    missing = writer.add_outline_item("Unresolved", 1)
    missing.get_object()["/A"][NameObject("/D")] = TextStringObject("unknown")
    writer.add_outline_item("Retained child", 0, parent=missing)
    remote = writer.add_outline_item("External", 0)
    remote.get_object()["/A"][NameObject("/S")] = NameObject("/GoToR")
    missing_page = writer.add_outline_item("No page", 1)
    missing_page.get_object()["/A"][NameObject("/D")] = ArrayObject([NullObject(), NameObject("/Fit")])
    writer.root_object[NameObject("/Dests")] = DictionaryObject({
        NameObject("/legacy"): ArrayObject([writer.pages[1].indirect_reference, NameObject("/Fit")])
    })
    legacy = writer.add_outline_item("Classic", 1)
    del legacy.get_object()["/A"]
    legacy.get_object()[NameObject("/Dest")] = NameObject("/legacy")
    writer.write(path)


def exercise(prefix, work, gsdjvu):
    env = dict(os.environ, LC_ALL="C.UTF-8", DJVUSED=str(prefix / "bin/djvused"),
               CSEPDJVU=str(prefix / "bin/csepdjvu"))
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))

    def run(name, *args, fail=False):
        result = subprocess.run([prefix / "bin" / name, *args], cwd=work, env=env,
                                capture_output=True, timeout=60)
        check(bool(result.returncode) == fail, f"{name} status {result.returncode}: {result.stderr!r}")
        return result

    def outline(path):
        actual = run("djvused", "-u", "-e", "print-outline", path).stdout.decode("utf-8")
        expected = r'(bookmarks ("Глава \"A\" \\ B" "#2" ("東京" "#1") ("Named" "#2")) ("Retained child" "#1") ("Classic" "#2"))'
        tokens = r'"(?:\\.|[^"\\])*"|[()]|[^"()\s]+'
        check(re.findall(tokens, actual) == re.findall(tokens, expected), f"Wrong outline {actual!r}")

    pdf = work / "two pages.pdf"
    create_pdf(pdf)
    # This fixture uses stock Ghostscript for the two page images.
    subprocess.run(["gs", "-q", "-dSAFER", "-dBATCH", "-dNOPAUSE", "-sDEVICE=pbmraw", "-r72",
                    "-sOutputFile=page%d.pbm", "-f", pdf], cwd=work, check=True, timeout=60)
    for i in (1, 2):
        run("cjb2", f"page{i}.pbm", f"page{i}.djvu")
    book = work / "converted.djvu"
    run("djvm", "-c", book, "page1.djvu", "page2.djvu")
    originals = pdf.read_bytes(), book.read_bytes()
    output = work / "result's book.djvu"
    ok = run("djvu-bookmarks.py", pdf, book, output)
    check(b"Recovered 5 local bookmarks, skipped 3" in ok.stderr, "Wrong recovery counts")
    outline(output)
    for page in ("-page=1", "-page=2"):
        a, b = [run("ddjvu", "-1", "-format=pbm", page, f, "-").stdout for f in (book, output)]
        check(a and a == b, "Page pixels changed")
    print("PASS #24: /FitH without top, local GoTo, named destination, nesting, quotes and pixels")

    before = output.read_bytes()
    run("djvu-bookmarks.py", pdf, book, output, fail=True)
    check(output.read_bytes() == before, "Overwrote output")
    rejected = work / "rejected.djvu"
    run("djvu-bookmarks.py", pdf, "page1.djvu", rejected, fail=True)
    empty = PdfWriter()
    empty.add_blank_page(64, 32)
    empty.add_blank_page(64, 32)
    empty.write(work / "empty.pdf")
    run("djvu-bookmarks.py", "empty.pdf", book, rejected, fail=True)
    check(not rejected.exists() and originals == (pdf.read_bytes(), book.read_bytes()),
          "Changed source or left partial output")
    print("PASS #24: unequal page counts, empty outline and pre-existing output refused")

    if gsdjvu:
        env["GSDJVU"] = str(gsdjvu.resolve(strict=True))
        env["PATH"] = str(prefix / "bin") + os.pathsep + env["PATH"]
        devices = subprocess.check_output([env["GSDJVU"], "-h"], env=env, timeout=30)
        check(b"djvusep" in devices, "Ghostscript lacks the djvusep device")
        for dpi in (72, 300):
            plain, marked = work / f"plain{dpi}.djvu", work / f"marked{dpi}.djvu"
            run("djvudigital", f"--dpi={dpi}", pdf, plain)
            result = run("djvudigital", f"--dpi={dpi}", "--recover-bookmarks", pdf, marked)
            check(b"Recovered 5 local bookmarks, skipped 3" in result.stderr, "Wrong counts")
            outline(marked)
            pixels = []
            for page in ("-page=1", "-page=2"):
                a, b = [run("ddjvu", "-1", "-format=pbm", page, f, "-").stdout
                        for f in (plain, marked)]
                check(a and a == b, "Recovery altered a rendered page")
                pixels.append(a)
            check(pixels[0] != pixels[1], "Different input pages produced identical output")
            print(f"PASS #24: real djvusep and recovered outline at {dpi} dpi")

    # Exercise shell orchestration separately. Stub only the djvusep device.
    gs = work / "fixture-gs"
    gs.write_text("""#!/bin/sh
if [ "$1" = -h ]; then echo djvusep; exit 0; fi
for arg do
    case "$arg" in
      -sOutputFile=*) cp fixture.sep "${arg#-sOutputFile=}" || exit 1 ;;
    esac
done
""", encoding="ascii")
    gs.chmod(0o700)
    env["GSDJVU"] = str(gs)
    with (work / "fixture.sep").open("wb") as stream:
        for x in (8, 24):
            stream.write(b"R4 64 32\n" + bytes([64]) * 8 + bytes((x, 8, 56-x)) * 16 + bytes([64]) * 8)
    published = work / "converted with outline.djvu"
    run("djvudigital", "--recover-bookmarks", "--dryrun", pdf, published)
    check(not published.exists(), "Dry run wrote an output")
    run("djvudigital", "--recover-bookmarks", pdf, published)
    outline(published)
    run("djvudigital", "--recover-bookmarks", "empty.pdf", rejected, fail=True)
    check(not rejected.exists(), "Shell published an incomplete output")
    print("PASS #24: shell integration with a fixture djvusep stream and real csepdjvu")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("--gsdjvu", type=Path, help="Ghostscript binary with djvusep")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exercise(args.prefix.resolve(), Path(tmp).resolve(), args.gsdjvu)
