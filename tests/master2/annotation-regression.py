#!/usr/bin/env python3
"""Highlight a word from OCR coordinates on a private copy of a bundled DjVu."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def rectangle(ocr, line, word):
    # djvused prints each zone on a new indented line, in stored OCR order.
    current = index = 0
    for match in re.finditer(r"(?m)^[ \t]*\((line|word) (-?\d+) (-?\d+) (-?\d+) (-?\d+)", ocr):
        if match[1] == "line":
            current += 1
            index = 0
        elif current == line:
            index += 1
            if index == word:
                left, bottom, right, top = map(int, match.groups()[1:])
                if right > left and top > bottom:
                    return left, bottom, right - left, top - bottom
                break
    raise SystemExit(f"No usable OCR box for line {line}, word {word}")


def highlight(args, work):
    prefix = args.prefix.resolve()
    book = (args.input or args.source / "doc/djvulibre-book-ru.djvu").resolve()
    with book.open("rb") as stream:
        header = stream.read(25)
    if len(header) < 25 or header[12:20] != b"DJVMDIRM" or not header[24] & 0x80:
        raise SystemExit("Expected a bundled multipage document")
    copy = work / "copy.djvu"
    shutil.copyfile(book, copy)
    env = dict(os.environ, LC_ALL="C.UTF-8")
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))

    def edit(command, save=False):
        cmd = [prefix / "bin/djvused", "-u"]
        if save:
            cmd.append("-s")
        return subprocess.check_output([*cmd, "-e", command, copy], cwd=work, env=env,
                                       timeout=45).decode("utf-8")

    if args.page > int(edit("n")):
        raise SystemExit("Page outside document")
    select = f"select {args.page}; "
    box = rectangle(edit(select + "print-txt"), args.line, args.word)
    coords = " ".join(map(str, box))
    note = json.dumps(args.comment, ensure_ascii=False)
    area = f'(maparea "" {note} (rect {coords}) (none) (hilite #FFFF00) (opacity 50))'
    text = edit("print-txt")
    before = edit(select + "print-merged-ant").rstrip()
    # Use page-local annotations. Merged annotations also include shared entries.
    previous = edit(select + "print-ant")
    original = edit("output-ant") if args.input is None and previous else None
    combined = previous + area + "\n"
    (work / "page.ant").write_text(combined, encoding="utf-8")
    edit(select + "set-ant page.ant", save=True)

    # Reopen the result and check the serialized annotation and all OCR zones.
    if edit(select + "print-ant").strip() != combined.strip() or edit("print-txt") != text:
        raise SystemExit("Annotation or OCR mismatch")
    after = edit(select + "print-merged-ant").rstrip()
    if not after.endswith(area) or after[:-len(area)].rstrip() != before:
        raise SystemExit("Merged annotations changed unexpectedly")
    if original and edit("output-ant").replace(area + "\n\n", "", 1) != original:
        raise SystemExit("The original annotations changed")
    if args.input is None and (args.page, args.line, args.word) == (2, 2, 3):
        if box != (456, 4223, 689, 84):
            raise SystemExit("Unexpected box for the sample word")
    if args.output:
        # The temporary file lives on the same filesystem. Never replace a file.
        try:
            os.link(copy, args.output)
        except FileExistsError:
            raise SystemExit(f"Destination already exists: {args.output}") from None
    print(f"PASS #9/#13: page {args.page}, line {args.line}, word {args.word}, rect {coords}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("--input", type=Path)
    parser.add_argument("--output", type=Path, help="keep a new annotated document")
    parser.add_argument("--page", type=int, default=2)
    parser.add_argument("--line", type=int, default=2)
    parser.add_argument("--word", type=int, default=3)
    parser.add_argument("--comment", default="Проверить выделение")
    opts = parser.parse_args()
    if min(opts.page, opts.line, opts.word) < 1:
        parser.error("page, line and word must be positive")
    if not opts.comment.strip() or not opts.comment.isprintable():
        parser.error("use a non-empty single-line comment")
    parent = opts.output.absolute().parent if opts.output else None
    with tempfile.TemporaryDirectory(prefix="djvu-annotation-", dir=parent) as tmp:
        highlight(opts, Path(tmp).resolve())
