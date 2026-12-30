#!/usr/bin/env python3
"""Compare searchable PDF output with unmodified raster pages and OCR boxes."""
import argparse
from collections import Counter
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


def check(condition, message):
    if not condition:
        raise SystemExit(message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("font", type=Path, help="DejaVuSans.ttf")
    args = parser.parse_args()
    helper = Path(__file__).with_name("searchable-pdf.py").resolve()
    prefix = args.prefix.resolve()
    books = sorted((args.source.resolve() / "doc").glob("*.djvu"))
    check(len(books) == 6, "Expected the six bundled DjVu files")
    env = dict(os.environ, LC_ALL="C.UTF-8")
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (
        str(prefix / "lib"), str(prefix / "lib64"), env.get("LD_LIBRARY_PATH"))))

    for book in books:
        with tempfile.TemporaryDirectory() as work:
            def run(*cmd):
                return subprocess.check_output(cmd, cwd=work, env=env, timeout=90)

            export = [sys.executable, helper, prefix, book, "text.pdf",
                      "--font", args.font.resolve(), "--last", "2"]
            # The older specification has non-UTF-8 data. The Russian book
            # uses a private glyph on page 2 absent from the sample font.
            if book.stem in ("djvu2spec", "djvulibre-book-ru"):
                result = subprocess.run(export, cwd=work, env=env, capture_output=True, timeout=90)
                check(result.returncode and not (Path(work) / "text.pdf").exists(),
                      "Strict mode should refuse unmapped text")
                export.append("--replace-unmapped")
            run(*export)
            run(prefix / "bin/ddjvu", "-format=pdf", "-quality=85", "-page=1-2", book, "base.pdf")
            text = run("pdftotext", "-raw", "text.pdf", "-").decode().split("\f")
            check(len(text) == 3 and not text[-1].strip(), "Expected two PDF pages")
            for n in (1, 2):
                def raster(name):
                    return run("pdftoppm", "-r", "96", "-gray", "-f", str(n),
                               "-l", str(n), "-singlefile", name)

                pixels = raster("text.pdf")
                check(pixels.startswith(b"P5") and pixels == raster("base.pdf"),
                      f"Page image changed: {book.name}, {n}")
                xml = run(prefix / "bin/djvutoxml", "--without-anno", "--page", str(n), book)
                obj = ET.fromstring(xml.decode("utf-8", errors="replace")).find("./BODY/OBJECT")
                raw = "".join(obj.find("HIDDENTEXT").itertext())
                mapped = raw.replace("\uf0b7", "\ufffd").replace("\x7f", "\ufffd")
                expected = Counter("".join(mapped.split()))
                check(expected and expected == Counter("".join(text[n - 1].split())),
                      f"Extracted characters changed: {book.name}, {n}")
                if n == 1 and book.stem == "djvulibre-book-ru":
                    data = run("pdftotext", "-bbox", "-f", "1", "-l", "1", "text.pdf", "-")
                    page = ET.fromstring(data).find(".//{*}page")
                    pdf_word = next(w for w in page.iterfind(".//{*}word") if w.text == "Руководство")
                    word = next(w for w in obj.iter("WORD") if w.text == pdf_word.text)
                    left, bottom, right, top = map(int, word.attrib["coords"].split(","))
                    sx = float(page.attrib["width"]) / int(obj.attrib["width"])
                    sy = float(page.attrib["height"]) / int(obj.attrib["height"])
                    box = (left * sx, (top + 1) * sy, right * sx, (bottom + 1) * sy)
                    for key, target in zip(("xMin", "yMin", "xMax", "yMax"), box):
                        check(abs(float(pdf_word.attrib[key]) - target) < 0.1, "Shifted OCR word")
            print(f"{book.name}: both images and character counts match")


if __name__ == "__main__":
    main()
