#!/usr/bin/env python3
"""Overlay existing DjVu word or line boxes on the PDF rendered by ddjvu."""
import argparse
from io import BytesIO
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

from pypdf import PdfReader, PdfWriter
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen.canvas import Canvas


def add_text(page, obj, font, replace):
    if obj.find("PARAM[@name='ROTATE']") is not None or page.rotation:
        raise SystemExit("Rotated pages require a different coordinate transform")
    w, h = float(page.mediabox.width), float(page.mediabox.height)
    sx, sy = w / int(obj.attrib["width"]), h / int(obj.attrib["height"])
    stream = BytesIO()
    layer = Canvas(stream, pagesize=(w, h))
    ascent, descent = pdfmetrics.getAscentDescent(font.fontName, 1)
    count = 0
    substitutions = 0
    for zone in obj.iterfind(".//HIDDENTEXT//*[@coords]"):
        if len(zone):
            continue
        value = (zone.text or "").strip()
        if not value:
            continue
        if zone.tag not in ("WORD", "LINE"):
            raise SystemExit(f"Unsupported OCR granularity: {zone.tag}")
        mapped = []
        for char in value:
            if ord(char) > 0xffff or not font.face.charToGlyph.get(ord(char)):
                if not replace:
                    raise SystemExit(f"Cannot encode U+{ord(char):04X} in the selected font")
                char = "\ufffd"
                substitutions += 1
            mapped.append(char)
        value = "".join(mapped)
        left, bottom, right, top = map(int, zone.attrib["coords"].split(","))
        if bottom <= top or right <= left:
            raise SystemExit("Degenerate OCR box")
        # XML y increases downwards. ReportLab expects a baseline in PDF points.
        size = (bottom - top) * sy / (ascent - descent)
        advance = font.stringWidth(value, size)
        if advance <= 0:
            raise SystemExit("No horizontal advance for OCR text")
        text = layer.beginText(left * sx, h - (bottom + 1) * sy - descent * size)
        text.setFont(font.fontName, size)
        text.setTextRenderMode(3)
        text.setHorizScale(100 * (right - left) * sx / advance)
        text.textOut(value)
        layer.drawText(text)
        count += 1
    if count:
        layer.showPage()
        layer.save()
        page.merge_page(PdfReader(stream).pages[0])
    return count, substitutions


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--font", type=Path, required=True, help="embeddable TrueType font")
    parser.add_argument("--first", type=int, default=1)
    parser.add_argument("--last", type=int)
    parser.add_argument("--replace-unmapped", action="store_true",
                        help="replace invalid UTF-8 or missing glyphs with U+FFFD")
    args = parser.parse_args()
    if args.output.exists():
        parser.error("output already exists")
    prefix = args.prefix.resolve()
    src = args.input.resolve()
    env = dict(os.environ, LC_ALL="C.UTF-8")
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (
        str(prefix / "lib"), str(prefix / "lib64"), env.get("LD_LIBRARY_PATH"))))

    def run(program, *options):
        return subprocess.check_output([prefix / "bin" / program, *options], env=env)

    total = int(run("djvused", "-e", "n", src))
    last = total if args.last is None else args.last
    if not 1 <= args.first <= last <= total:
        parser.error(f"choose a range within pages 1..{total}")
    font = TTFont("DjVuOCR", str(args.font.resolve()))
    if args.replace_unmapped and not font.face.charToGlyph.get(0xfffd):
        parser.error("font has no replacement character")
    pdfmetrics.registerFont(font)
    with TemporaryDirectory() as tmp:
        base = Path(tmp) / "base.pdf"
        run("ddjvu", "-format=pdf", "-quality=85", f"-page={args.first}-{last}", src, base)
        reader = PdfReader(base)
        if len(reader.pages) != last - args.first + 1:
            raise SystemExit("Unexpected number of pages in rendered PDF")
        writer = PdfWriter()
        boxes = 0
        for n, page in enumerate(reader.pages, args.first):
            xml = run("djvutoxml", "--without-anno", "--page", str(n), src)
            try:
                data = xml.decode("utf-8")
            except UnicodeDecodeError:
                if not args.replace_unmapped:
                    raise SystemExit(f"Invalid UTF-8 on page {n}")
                print(f"Page {n} contains invalid UTF-8. Replacing with U+FFFD.")
                data = xml.decode("utf-8", errors="replace")
            obj, = ET.fromstring(data).findall("./BODY/OBJECT")
            count, replacements = add_text(page, obj, font, args.replace_unmapped)
            if replacements:
                print(f"Page {n}: replaced {replacements} missing glyphs with U+FFFD.")
            if not count:
                print(f"Page {n} has no supported OCR boxes. Keeping its image only.")
            boxes += count
            writer.add_page(page)
        if not boxes:
            raise SystemExit("No searchable text in the selected pages")
        result = Path(tmp) / "result.pdf"
        writer.write(result)
        with result.open("rb") as source, args.output.open("xb") as target:
            shutil.copyfileobj(source, target)
        print(f"Exported {len(reader.pages)} pages with {boxes} OCR boxes")


if __name__ == "__main__":
    main()
