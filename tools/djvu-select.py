#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""View DjVu OCR selections and store page-local highlights in a new copy."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def command(tool, *args, cwd=None):
    sibling = Path(__file__).resolve().with_name(tool)
    return subprocess.check_output([sibling if sibling.is_file() else tool, *args],
                                   cwd=cwd)


def read(path, query, page=None):
    if page is not None:
        if page < 1:
            raise ValueError("Page numbers start at 1")
        query = f"select {page}; {query}"
    return command("djvused", "-u", "-e", query, path.resolve()).decode("utf-8")


# Retain the original string literals, unknown forms and their order when editing.
TOKEN = re.compile(r'\s+|"(?:\\.|[^"\\])*"|[()]|[^\s()"]+')


def forms(data):
    stack = [[]]
    pos = 0
    while pos < len(data):
        match = TOKEN.match(data, pos)
        if not match:
            raise ValueError("Invalid DjVu string")
        token = match.group()
        pos = match.end()
        if token == "(":
            stack[-1].append([])
            stack.append(stack[-1][-1])
        elif token == ")":
            if len(stack) == 1:
                raise ValueError("Unmatched ')'")
            stack.pop()
        elif not token.isspace():
            stack[-1].append(token)
    if len(stack) != 1:
        raise ValueError("Unclosed list")
    return stack[0]


def serialize(node):
    if isinstance(node, str):
        return node
    return "(" + " ".join(map(serialize, node)) + ")"


def quote(text):
    if any(ord(c) < 32 or ord(c) == 127 for c in text):
        raise ValueError("Use a single line without control characters")
    return json.dumps(text, ensure_ascii=False)


def unquote(token):
    # djvused -u emits UTF-8 but may use octal byte escapes.
    data = token[1:-1].encode("utf-8")

    def decode(match):
        value = match[1]
        if value.isdigit():
            return bytes([int(value, 8)])
        return {b"n": b"\n", b"r": b"\r", b"t": b"\t"}.get(value, value)

    return re.sub(rb"\\([0-7]{1,3}|.)", decode, data).decode("utf-8")


def zones(items, kind):
    for item in items:
        if isinstance(item, list) and item:
            if item[0] == kind:
                yield item
            else:
                yield from zones(item[5:], kind)


def content(zone):
    parts = [content(x) if isinstance(x, list) else unquote(x) for x in zone[5:]]
    return ("" if zone[0] == "word" else " ").join(parts).strip()


def rect(zone):
    x, y, right, top = map(int, zone[1:5])
    return x, y, right - x, top - y


def size(path, page):
    values = dict(item.split("=") for item in read(path, "size", page).split())
    return int(values["width"]), int(values["height"]), int(values.get("rotation", 0))


def checked(box, dimensions):
    x, y, w, h = box
    if min(x, y) < 0 or min(w, h) <= 0 or x+w > dimensions[0] or y+h > dimensions[1]:
        raise ValueError("The selection is outside the page or empty")
    return box


def interval(value, items):
    if not value or not re.fullmatch(r"[0-9]+(-[0-9]+)?", value):
        raise ValueError("Use a one-based number or inclusive range, e.g. 2-4")
    indices = list(map(int, value.split("-")))
    if not 1 <= indices[0] <= indices[-1] <= len(items):
        raise ValueError(f"No such selection ({len(items)} available)")
    return items[indices[0]-1:indices[-1]]


def select(path, page, column, line, word):
    items = forms(read(path, "print-txt", page))
    if column is not None:
        if not column.isdecimal():
            raise ValueError("Choose one column")
        items = interval(column, list(zones(items, "column")))
    lines = interval(line, list(zones(items, "line")))
    if word is not None:
        if "-" in line:
            raise ValueError("Select words on a single line")
        words = interval(word, list(zones(lines, "word")))
        bounds = [rect(z) for z in words]
        x, y = min(r[0] for r in bounds), min(r[1] for r in bounds)
        boxes = [(x, y, max(a+w for a, b, w, h in bounds)-x,
                  max(b+h for a, b, w, h in bounds)-y)]
        lines = words
    else:
        boxes = [rect(z) for z in lines]
    dims = size(path, page)
    return {"page": page, "text": " ".join(map(content, lines)),
            "rects": [checked(box, dims) for box in boxes]}


def save(path, output, page, items):
    with path.open("rb") as stream:
        header = stream.read(25)
    if not (header[12:16] == b"DJVU" or
            (len(header) == 25 and header[12:20] == b"DJVMDIRM" and header[24] & 128)):
        raise ValueError("Convert indirect documents to bundled DjVu before editing")
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        work = Path(tmp).resolve()
        copy = work / "copy.djvu"
        shutil.copyfile(path, copy)
        (work / "data").write_text("\n".join(map(serialize, items)) + "\n", encoding="utf-8")
        command("djvused", "-s", "-u", "-e", f"select {page}; set-ant data", copy, cwd=work)
        if forms(read(copy, "print-ant", page)) != items:
            raise ValueError("Saved annotations differ from the requested annotations")
        if read(copy, "print-txt", page) != read(path, "print-txt", page):
            raise ValueError("Saving changed OCR")
        os.link(copy, output)


def highlight(path, output, selection, comment):
    page = selection["page"]
    items = forms(read(path, "print-ant", page))
    for box in selection["rects"]:
        items.append(["maparea", '""', quote(comment), ["rect", *map(str, box)],
                      ["none"], ["hilite", "#FFFF00"], ["opacity", "50"]])
    save(path, output, page, items)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    for name in ("locate", "highlight"):
        sub = commands.add_parser(name)
        sub.add_argument("input", type=Path)
        if name == "highlight":
            sub.add_argument("output", type=Path)
            sub.add_argument("--comment", default="")
        sub.add_argument("--page", type=int, required=True)
        sub.add_argument("--column")
        sub.add_argument("--line", required=True)
        sub.add_argument("--word")
    args = parser.parse_args()
    try:
        selection = select(args.input, args.page, args.column, args.line, args.word)
        if args.action == "highlight":
            highlight(args.input, args.output, selection, args.comment)
        print(json.dumps(selection, ensure_ascii=False))
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
