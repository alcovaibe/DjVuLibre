#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Select DjVu text or regions, save highlights and bookmarks, or export pixels."""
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
        if value[:1] in b"01234567":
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


def save(path, output, page, items, *, outline=False):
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
        script = "set-outline data" if outline else f"select {page}; set-ant data"
        command("djvused", "-s", "-u", "-e", script, copy, cwd=work)
        for query, number in (("print-outline", None), ("print-ant", page)):
            changed = outline if number is None else not outline
            expected = items if changed else forms(read(path, query, number))
            if forms(read(copy, query, number)) != expected:
                raise ValueError(f"Saved document differs from requested data ({query})")
        if read(copy, "print-txt", page) != read(path, "print-txt", page):
            raise ValueError("Saving changed OCR")
        os.link(copy, output)


def bookmark(path, output, selection, title, parent=None):
    text = selection["text"] if title is None else title
    if not text.strip():
        raise ValueError("Enter a bookmark title or choose OCR text")
    items = forms(read(path, "print-outline")) or [["bookmarks"]]
    if len(items) != 1 or items[0][:1] != ["bookmarks"]:
        raise ValueError("Unrecognized outline")
    node = items[0]
    if parent is not None:
        if not re.fullmatch(r"[1-9][0-9]*(\.[1-9][0-9]*)*", parent):
            raise ValueError("Use a one-based outline path such as 1.2")
        for part in parent.split("."):
            children = node[1:] if node is items[0] else node[2:]
            if int(part) > len(children):
                raise ValueError("Missing parent bookmark")
            node = children[int(part)-1]
    page = selection["page"]
    node.append([quote(text), quote(f"#{page}")])
    save(path, output, page, items, outline=True)


def marks(items):
    result = []
    for item in items:
        if not (isinstance(item, list) and len(item) >= 5 and
                item[:2] == ["maparea", '""'] and isinstance(item[2], str) and
                isinstance(item[3], list) and item[3][:1] == ["rect"]):
            continue
        props = {p[0]: p[1] for p in item[4:] if isinstance(p, list) and len(p) == 2}
        if "hilite" in props:
            result.append({"id": len(result)+1, "comment": unquote(item[2]),
                           "rect": list(map(int, item[3][1:])), "color": props["hilite"],
                           "opacity": int(props.get("opacity", "50"))})
    return result


def style(area, comment, color, opacity):
    if comment is not None:
        area[2] = quote(comment)
    if color is not None and not re.fullmatch(r"#[a-fA-F0-9]{6}", color):
        raise ValueError("Use #RRGGBB for the highlight color")
    if opacity is not None and not 0 <= opacity <= 100:
        raise ValueError("Opacity must be between 0 and 100")
    for key, value in (("hilite", color), ("opacity", opacity)):
        if value is not None:
            area[4:] = [p for p in area[4:] if not isinstance(p, list) or p[:1] != [key]]
            area.append([key, str(value)])


def annotate(path, output, selection, comment, color=None, opacity=None, index=None, remove=False):
    page = selection["page"]
    items = forms(read(path, "print-ant", page))
    if index is None:
        for box in selection["rects"]:
            area = ["maparea", '""', '""', ["rect", *map(str, box)], ["none"]]
            style(area, comment, color if color is not None else "#FFFF00",
                  50 if opacity is None else opacity)
            items.append(area)
    else:
        matches = [i for i, area in enumerate(items) if marks([area])]
        if not 1 <= index <= len(matches):
            raise ValueError("No such local highlight")
        if remove:
            del items[matches[index-1]]
        else:
            style(items[matches[index-1]], comment, color, opacity)
    save(path, output, page, items)


def rotated(box, dims):
    x, y, w, h = box
    width, height, turns = dims
    for _ in range(turns):
        x, y, w, h = height-y-h, x, h, w
        width, height = height, width
    return x, y, w, h


def rectangle(value, dims):
    fields = value.split(",")
    if len(fields) != 4:
        raise ValueError("Expected x,y,width,height")
    return checked(tuple(map(int, fields)), dims)


def crop(path, output, selection):
    dims = size(path, selection["page"])
    boxes = [checked(r, dims) for r in selection["rects"]]
    if not boxes:
        raise ValueError("Select an area to export")
    left, bottom = min(r[0] for r in boxes), min(r[1] for r in boxes)
    right = max(x+w for x, y, w, h in boxes)
    top = max(y+h for x, y, w, h in boxes)
    x, y, w, h = rotated((left, bottom, right-left, top-bottom), dims)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        result = Path(tmp).resolve() / "region.ppm"
        command("ddjvu", "-format=ppm", "-1", f"-page={selection['page']}",
                f"-segment={w}x{h}+{x}+{y}", path.resolve(), result)
        with result.open("rb") as stream:
            if (stream.readline().strip() != b"P6" or
                    stream.readline().split() != [str(w).encode(), str(h).encode()] or
                    stream.readline().strip() != b"255" or
                    result.stat().st_size != stream.tell() + 3*w*h):
                raise ValueError("Unexpected image size from ddjvu")
        os.link(result, output)


def crop_box(value, dims, from_top):
    fields = value.split(",")
    if len(fields) == 5 and re.fullmatch(r"#?[a-fA-F0-9]{6}", fields[-1]):
        fields.pop()
    x, y, w, h = rectangle(",".join(fields), dims)
    return (x, dims[1]-y-h if from_top else y, w, h)


class Viewer:
    """A single page editor. All model coordinates stay in original page pixels."""

    def __init__(self, root, path, page):
        import tkinter as tk
        from tkinter import ttk
        self.root, self.path = root, path
        self.total = int(read(path, "n"))
        self.page = tk.IntVar(value=page)
        self.comment = tk.StringVar()
        self.color = tk.StringVar(value="#FFFF00")
        self.opacity = tk.IntVar(value=50)
        self.mode = tk.StringVar(value="Rectangle")
        self.caption = tk.StringVar()
        bar = ttk.Frame(root, padding=4)
        bar.pack(fill="x")
        ttk.Label(bar, text=f"Page (1–{self.total})").pack(side="left")
        ttk.Spinbox(bar, from_=1, to=self.total, textvariable=self.page,
                    width=6).pack(side="left")
        ttk.Button(bar, text="Go", command=lambda: self.attempt(self.load)).pack(side="left")
        for mode in ("Rectangle", "Word", "Line"):
            ttk.Radiobutton(bar, text=mode, variable=self.mode, value=mode).pack(side="left")
        self.column, self.line, self.word = tk.StringVar(), tk.StringVar(), tk.StringVar()
        find = ttk.Frame(root, padding=4)
        find.pack(fill="x")
        for label, variable in (("Column", self.column), ("Line", self.line), ("Word", self.word)):
            ttk.Label(find, text=label).pack(side="left")
            ttk.Entry(find, textvariable=variable, width=8).pack(side="left")
        ttk.Button(find, text="Locate", command=lambda: self.attempt(self.locate)).pack(side="left")
        body = ttk.Frame(root)
        body.pack(fill="both", expand=True)
        self.canvas = tk.Canvas(body, width=660, height=660, highlightthickness=0, bg="#40454b")
        self.canvas.pack(side="left", fill="both", expand=True)
        self.canvas.bind("<Button-1>", self.press)
        self.canvas.bind("<B1-Motion>", self.drag)
        self.canvas.bind("<ButtonRelease-1>", lambda e: self.attempt(lambda: self.release(e)))
        side = ttk.Frame(body, padding=6)
        side.pack(side="left", fill="y")
        ttk.Label(side, text="Page highlights").pack(anchor="w")
        self.listbox = tk.Listbox(side, width=32, height=10, exportselection=False)
        self.listbox.pack(fill="x")
        self.listbox.bind("<<ListboxSelect>>", self.pick)
        ttk.Label(side, textvariable=self.caption, wraplength=225).pack(anchor="w")
        for label, variable in (("Comment", self.comment), ("Color #RRGGBB", self.color),
                                ("Opacity 0–100", self.opacity)):
            ttk.Label(side, text=label).pack(anchor="w")
            ttk.Entry(side, textvariable=variable).pack(fill="x")
        for action in ("Add", "Update", "Delete"):
            ttk.Button(side, text=action + " and save as…",
                       command=lambda a=action: self.attempt(lambda: self.write(a))).pack(fill="x")
        ttk.Button(side, text="Export region as PPM…",
                   command=lambda: self.attempt(self.export)).pack(fill="x")
        self.title = tk.StringVar()
        ttk.Label(side, text="Bookmark title").pack(anchor="w", pady=(12, 0))
        ttk.Entry(side, textvariable=self.title).pack(fill="x")
        ttk.Button(side, text="Add bookmark and save as…",
                   command=lambda: self.attempt(self.add_bookmark)).pack(fill="x")
        self.load()

    def attempt(self, operation):
        from tkinter import messagebox, TclError
        try:
            operation()
        except (ValueError, KeyError, OSError, subprocess.CalledProcessError, TclError) as error:
            messagebox.showerror("DjVu selection", str(error), parent=self.root)

    def load(self):
        import tkinter as tk
        number = self.page.get()
        if not 1 <= number <= self.total:
            raise ValueError("Invalid page")
        dims = size(self.path, number)
        raw = command("ddjvu", "-format=ppm", "-size=660x660", f"-page={number}",
                      self.path.resolve(), "-")
        image = tk.PhotoImage(data=raw, format="PPM")
        saved = marks(forms(read(self.path, "print-ant", number)))
        ocr = forms(read(self.path, "print-txt", number))
        self.number, self.dims, self.image, self.ocr = number, dims, image, ocr
        self.saved = saved
        self.width, self.height = dims[:2] if dims[2] % 2 == 0 else dims[1::-1]
        self.root.title(f"{self.path.name} — page {number}")
        self.canvas.delete("all")
        self.canvas.create_image(0, 0, image=image, anchor="nw")
        self.listbox.delete(0, "end")
        for mark in saved:
            self.listbox.insert("end", f"{mark['id']}. {mark['comment']}")
            color = mark["color"]
            if re.fullmatch(r"#[0-9a-fA-F]{6}", color) and mark["opacity"] > 0:
                pattern = "gray" + str(min((12, 25, 50, 75), key=lambda v: abs(mark["opacity"]-v)))
                self.canvas.create_rectangle(*self.display(mark["rect"]),
                                             fill=color, stipple=pattern, outline=color)
        self.choose([], "", None)
        self.comment.set("")

    def display(self, box):
        x, y, w, h = rotated(box, self.dims)
        sx = self.image.width()/self.width
        sy = self.image.height()/self.height
        return x*sx, (self.height-y-h)*sy, (x+w)*sx, (self.height-y)*sy

    def point(self, event):
        x = round(self.width*event.x/self.image.width())
        y = self.height - round(self.height*event.y/self.image.height())
        inverse = self.width, self.height, -self.dims[2] % 4
        return rotated((x, y, 0, 0), inverse)[:2]

    def choose(self, boxes, text, index):
        self.selection = {"page": self.number, "rects": boxes, "text": text}
        self.index = index
        self.title.set(text)
        self.caption.set(text[:120] or ("Selected area" if boxes else "Drag or select text"))
        self.canvas.delete("focus")
        for box in boxes:
            self.canvas.create_rectangle(*self.display(box), outline="#0080ff", width=2,
                                         tags="focus")

    def locate(self):
        if self.page.get() != self.number:
            self.load()
        found = select(self.path, self.number, self.column.get() or None,
                       self.line.get(), self.word.get() or None)
        self.listbox.selection_clear(0, "end")
        self.choose(found["rects"], found["text"], None)

    def pick(self, event):
        if self.listbox.curselection():
            mark = self.saved[self.listbox.curselection()[0]]
            self.choose([mark["rect"]], "", mark["id"])
            self.comment.set(mark["comment"])
            self.color.set(mark["color"])
            self.opacity.set(mark["opacity"])

    def press(self, event):
        self.start = event
        self.listbox.selection_clear(0, "end")
        self.choose([], "", None)

    def drag(self, event):
        self.canvas.delete("focus")
        self.canvas.create_rectangle(self.start.x, self.start.y, event.x, event.y,
                                     outline="#0080ff", tags="focus")

    def release(self, event):
        x, y = self.point(self.start)
        u, v = self.point(event)
        if self.mode.get() == "Rectangle":
            box = (min(x, u), min(y, v), abs(x-u), abs(y-v))
            self.choose([checked(box, self.dims)], "", None)
            return
        items = list(zones(self.ocr, self.mode.get().lower()))

        def hit(a, b):
            for i, z in enumerate(items):
                left, bottom, w, h = rect(z)
                if left <= a < left+w and bottom <= b < bottom+h:
                    return i
            raise ValueError("Click or drag between OCR zones of the chosen type")

        first, last = sorted([hit(x, y), hit(u, v)])
        chosen = items[first:last+1]
        self.choose([checked(rect(z), self.dims) for z in chosen],
                    " ".join(map(content, chosen)), None)

    def export(self, output=None):
        from tkinter import filedialog
        if not self.selection["rects"] or self.page.get() != self.number:
            raise ValueError("Select an area on the current page first")
        output = output or filedialog.asksaveasfilename(parent=self.root, defaultextension=".ppm")
        if output:
            crop(self.path, Path(output), self.selection)

    def add_bookmark(self, output=None):
        from tkinter import filedialog
        if self.page.get() != self.number:
            raise ValueError("Press Go to load the requested page first")
        if not self.title.get().strip():
            raise ValueError("Select text or enter a bookmark title")
        output = output or filedialog.asksaveasfilename(parent=self.root, defaultextension=".djvu")
        if output:
            bookmark(self.path, Path(output), self.selection, self.title.get())
            self.path = Path(output)
            self.load()

    def write(self, action, output=None):
        from tkinter import filedialog
        if self.page.get() != self.number:
            raise ValueError("Press Go to load the requested page first")
        if not self.selection["rects"] or (action == "Add") != (self.index is None):
            raise ValueError("Select new content to add or an existing item to update or delete")
        output = output or filedialog.asksaveasfilename(parent=self.root, defaultextension=".djvu")
        if output:
            annotate(self.path, Path(output), self.selection, self.comment.get(),
                     self.color.get(), self.opacity.get(), self.index, action == "Delete")
            self.path = Path(output)
            self.page.set(self.number)
            self.load()


def view(path, page):
    try:
        import tkinter as tk
    except ImportError:
        raise ValueError("The view command requires Python Tk") from None
    try:
        root = tk.Tk()
        root.viewer = Viewer(root, path, page)
        root.mainloop()
    except tk.TclError as error:
        raise ValueError(str(error)) from error


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    for name in ("locate", "highlight", "view", "list", "edit", "remove", "bookmark", "crop"):
        sub = commands.add_parser(name)
        sub.add_argument("input", type=Path)
        sub.add_argument("--page", type=int, required=name != "view", default=1)
        if name in ("highlight", "edit", "remove", "bookmark", "crop"):
            sub.add_argument("output", type=Path)
        if name in ("highlight", "edit"):
            sub.add_argument("--comment")
            sub.add_argument("--color")
            sub.add_argument("--opacity", type=int)
        if name in ("edit", "remove"):
            sub.add_argument("--id", type=int, required=True)
        if name == "bookmark":
            sub.add_argument("--title")
            sub.add_argument("--parent", help="one-based outline path, e.g. 1.2")
        if name == "crop":
            sub.add_argument("--top", action="store_true", help="measure --rect y from the top")
        if name in ("locate", "highlight", "bookmark", "crop"):
            sub.add_argument("--column")
            sub.add_argument("--line")
            sub.add_argument("--word")
            sub.add_argument("--rect", help="x,y,width,height in original bottom-left pixels")
    args = parser.parse_args()
    try:
        if args.action == "view":
            return view(args.input, args.page)
        if args.action in ("list", "edit", "remove"):
            if args.action == "edit":
                if args.comment is None and args.color is None and args.opacity is None:
                    raise ValueError("Choose a comment, color or opacity")
                annotate(args.input, args.output, {"page": args.page}, args.comment,
                         args.color, args.opacity, args.id)
            elif args.action == "remove":
                annotate(args.input, args.output, {"page": args.page}, None,
                         index=args.id, remove=True)
            result = marks(forms(read(args.input if args.action == "list" else args.output,
                                      "print-ant", args.page)))
        else:
            if args.action == "crop" and args.top and args.rect is None:
                raise ValueError("--top requires --rect")
            if (args.action == "bookmark" and args.title is not None and
                    all(v is None for v in (args.line, args.column, args.word, args.rect))):
                size(args.input, args.page)
                result = {"page": args.page, "rects": [], "text": ""}
            elif args.rect is None:
                result = select(args.input, args.page, args.column, args.line, args.word)
            else:
                if any(x is not None for x in (args.line, args.column, args.word)):
                    raise ValueError("Choose either --rect or OCR")
                dims = size(args.input, args.page)
                if args.action == "crop":
                    box = crop_box(args.rect, dims, args.top)
                else:
                    box = rectangle(args.rect, dims)
                result = {"page": args.page, "rects": [box], "text": ""}
            if args.action == "crop":
                crop(args.input, args.output, result)
            elif args.action == "bookmark":
                bookmark(args.input, args.output, result, args.title, args.parent)
                result["title"] = result["text"] if args.title is None else args.title
            elif args.action == "highlight":
                annotate(args.input, args.output, result, args.comment, args.color, args.opacity)
        print(json.dumps(result, ensure_ascii=False))
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
