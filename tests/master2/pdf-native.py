#!/usr/bin/env python3
"""Check ddjvu -pdftext with the installed command line tools and Poppler."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET


def check(ok, reason):
    if not ok:
        raise SystemExit(reason)


def verify_xref(file):
    """Catch incorrect stream lengths or offsets even if a reader repairs them."""
    data = file.read_bytes()
    start = int(data.rsplit(b"startxref\n", 1)[1].splitlines()[0])
    table = data[start:].splitlines()
    check(table[0] == b"xref", "Missing PDF cross-reference table")
    count = int(table[1].split()[1])
    offsets = []
    for i, row in enumerate(table[3:count+2], 1):
        offset = int(row[:10])
        check(data.startswith(f"{i} 0 obj\n".encode(), offset), f"Invalid offset for object {i}")
        offsets.append(offset)
    for offset, stop in zip(offsets, offsets[1:] + [start]):
        body = data[offset:stop]
        parts = body.split(b"\nstream\n", 1)
        if len(parts) == 1:
            continue
        length = re.search(rb"/Length\s+(\d+)(\s+0 R)?", parts[0])
        check(length, "Missing PDF stream length")
        size = int(length[1])
        if length[2]:
            size = int(data[offsets[size-1]:].split(b"\n", 2)[1])
        check(parts[1][size:].lstrip().startswith(b"endstream"), "Incorrect PDF stream length")


def compact(s):
    # Readers choose their own word and line separators.
    return "".join(s.split())


def compare_exports(books, baseline, prefix, work):
    """Compare every rendered page and OCR stream with an installed reference."""
    diagnostics = 0
    total = 0
    for book in books:
        for quality, options in (("raw", ["-pdftext"]), ("zip", []), ("85", ["-pdftext"])):
            outputs = []
            for name, root in (("old", baseline), ("new", prefix)):
                dest = work / (name + ".pdf")
                env = dict(os.environ, LC_ALL="C.UTF-8")
                env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (
                    str(root / "lib"), str(root / "lib64"), env.get("LD_LIBRARY_PATH"))))
                result = subprocess.run([root / "bin/ddjvu", "-format=pdf", "-size=215x300",
                                         "-quality=" + quality, *options, book, dest],
                                        env=env, capture_output=True, timeout=180)
                check(result.returncode == 0 and (name == "old" or not result.stderr),
                      f"{book.name} {quality} {name}: {result.stderr!r}")
                diagnostics += result.stderr.count(b"TIFFWriteDirectorySec")
                verify_xref(dest)
                pixels = subprocess.check_output(["pdftoppm", "-scale-to", "225", "-gray", dest],
                                                 timeout=90)
                text = subprocess.check_output(["pdftotext", "-raw", dest, "-"], timeout=90)
                check(pixels.startswith(b"P5") and bool(text.strip()) == bool(options),
                      f"Missing pixels or unexpected OCR for {dest}")
                outputs.append((pixels, text))
            check(outputs[0] == outputs[1], f"{book.name} {quality} raster or text changed")
            total += outputs[1][1].count(b"\f")
    check(total == 3 * 219, f"Unexpected PDF page count: {total}")
    print(f"PASS {total} PDF pages, identical pixels and text, "
          f"TIFFWriteDirectorySec diagnostics {diagnostics} -> 0")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("--pdfium", action="store_true", help="also check with pypdfium2")
    parser.add_argument("--baseline", type=Path, help="installed full prefix for all-page comparison")
    args = parser.parse_args()
    prefix = args.prefix.resolve()
    books = sorted((args.source.resolve() / "doc").glob("*.djvu"))
    check(len(books) == 6, "Expected the six bundled DjVu files")
    env = dict(os.environ, LC_ALL="C.UTF-8")
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (
        str(prefix / "lib"), str(prefix / "lib64"), env.get("LD_LIBRARY_PATH"))))

    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        if args.baseline:
            compare_exports(books, args.baseline.resolve(), prefix, work)

        def run(*cmd):
            result = subprocess.run(cmd, cwd=work, env=env, capture_output=True, timeout=90)
            check(result.returncode == 0, f"{cmd} failed\n{result.stderr.decode(errors='replace')}")
            return result.stdout

        def convert(src, *options):
            for target, flags in (("plain.pdf", []), ("text.pdf", ["-pdftext"])):
                run(prefix / "bin/ddjvu", "-format=pdf", *flags, *options, src, target)
            verify_xref(work / "text.pdf")
            check(not run("pdftotext", "plain.pdf", "-").strip(), "Unexpected default text")
            return run("pdftotext", "-raw", "text.pdf", "-").decode().split("\f")

        def compare_pixels(page):
            def raster(file):
                return run("pdftoppm", "-r", "96", "-gray", "-f", str(page),
                           "-l", str(page), "-singlefile", file)
            pixels = raster("text.pdf")
            check(pixels.startswith(b"P5") and pixels == raster("plain.pdf"),
                  f"Image mismatch on page {page}")

        for book in books:
            pages = convert(book, "-quality=85", "-page=1-2")
            check(len(pages) == 3 and not pages[-1].strip(), f"Wrong page count for {book}")
            for n in (1, 2):
                compare_pixels(n)
                raw = run(prefix / "bin/djvutxt", f"-page={n}", book)
                expected = compact(raw.decode("utf-8", errors="replace"))
                check(expected and compact(pages[n-1]) == expected,
                      f"Text mismatch for {book} on page {n}")
            print(f"PASS {book.name} pixels and text in source order")

        # A non-square sheet with asymmetric boxes makes rotations visible.
        (work / "blank.pbm").write_bytes(b"P4\n400 300\n" + bytes(50 * 300))
        names = [f"page{i}.djvu" for i in range(5)]
        for name in names:
            run(prefix / "bin/cjb2", "blank.pbm", name)
        run(prefix / "bin/djvm", "-c", "book.djvu", *names)
        mixed = "Текст-中-🚀"
        script = "".join(
            f'select {i+1}\nset-txt\n(page 0 0 400 300 '
            f'(line 60 40 180 66 (word 60 40 180 66 "Text-{i}")) '
            f'(line 20 154 339 200 "{mixed}"))\n.\nset-rotation {i}\n'
            for i in range(4))
        (work / "ocr.txt").write_text(script, encoding="utf-8")
        run(prefix / "bin/djvused", "-s", "-f", "ocr.txt", "book.djvu")
        order = [3, 2, 1, 0, 4, 2]
        text = convert("book.djvu", "-page=4-1,5,3", "-size=300x190", "-aspect=no")
        pages = ET.fromstring(run("pdftotext", "-bbox", "text.pdf", "-")).findall(".//{*}page")
        check(len(pages) == len(order) == len(text)-1, "Incorrect output page count")
        expected = [f"Text-{i}{mixed}" if i != 4 else "" for i in order]
        check(list(map(compact, text[:-1])) == expected, "Wrong page order, text or empty page")
        if args.pdfium:
            import pypdfium2
            with pypdfium2.PdfDocument(work / "text.pdf") as document:
                for i, page in enumerate(document):
                    result = page.get_textpage().get_text_bounded()
                    check(compact(result) == expected[i], f"PDFium text mismatch on page {i+1}")
        for n, (page, rotation) in enumerate(zip(pages, order), 1):
            compare_pixels(n)
            if rotation == 4:
                continue
            word, = [w for w in page.iterfind(".//{*}word") if w.text == f"Text-{rotation}"]
            width = float(page.get("width"))
            height = float(page.get("height"))
            x1, y1, x2, y2 = 60/400, 40/300, 180/400, 66/300
            for _ in range(rotation):
                x1, y1, x2, y2 = 1-y2, x1, 1-y1, x2
            box = x1*width, (1-y2)*height, x2*width, (1-y1)*height
            for key, target in zip(("xMin", "yMin", "xMax", "yMax"), box):
                check(abs(float(word.attrib[key]) - target) < 0.1,
                      f"Shifted text for rotation {rotation}, {key}")
        run(prefix / "bin/ddjvu", "-format=pdf", "-pdftext", "-eachpage",
            "-page=3,5,1", "book.djvu", "single-%d.pdf")
        for i in (3, 5, 1):
            single = f"single-{i}.pdf"
            verify_xref(work / single)
            extracted = compact(run("pdftotext", "-raw", single, "-").decode())
            check(extracted == expected[order.index(i-1)], "Text leaked across separate outputs")
        # Exercise the 100-entry CMap batches, 256-code font boundaries
        # and both UTF-16 surrogates in the same word.
        many = "".join(chr(0x20000 + i) for i in range(522))
        (work / "ocr.txt").write_text(
            'select 1\nset-txt\n(page 0 0 400 300 '
            f'(line 1 1 399 5 (word 1 1 399 5 "{many}")))\n.\n', encoding="utf-8")
        run(prefix / "bin/djvused", "-s", "-f", "ocr.txt", names[4])
        check(compact(convert(names[4])[0]) == many, "Multiple CMaps lost characters")
        print("PASS 522 supplementary characters across three fonts")
        for options in (["-format=ppm"], ["-format=pdf", "-segment=50x40+30+40"]):
            result = subprocess.run([prefix / "bin/ddjvu", *options, "-pdftext", "book.djvu",
                                     "refuse.pdf"], cwd=work, env=env, capture_output=True, timeout=30)
            check(result.returncode and b"-pdftext" in result.stderr
                  and not (work / "refuse.pdf").exists(), "Expected incompatible option refusal")
        print("PASS four orientations, mixed scripts, blank page, page order, separate PDFs and options")


if __name__ == "__main__":
    main()
