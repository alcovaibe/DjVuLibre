#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Integration checks with real OCR, links and synthetic column order."""
import argparse
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("prefix", type=Path)
parser.add_argument("source", type=Path)
parser.add_argument("--helper", type=Path)
parser.add_argument("--gui", action="store_true")
args = parser.parse_args()
prefix = args.prefix.resolve()
helper = (args.helper or prefix / "bin/djvu-select.py").resolve()
book = args.source.resolve() / "doc/djvulibre-book-ru.djvu"
for key, sub in [("PATH", "bin"), ("LD_LIBRARY_PATH", "lib")]:
    os.environ[key] = str(prefix / sub) + os.pathsep + os.getenv(key, "")


def run(*cmd, fail=False):
    proc = subprocess.run(cmd, capture_output=True)
    if fail:
        assert proc.returncode == 2 and b"Traceback" not in proc.stderr, proc.stderr
    else:
        assert proc.returncode == 0, proc.stderr
        return proc.stdout


def get(path, query):
    return run("djvused", "-u", "-e", "select 2; " + query, path)


with tempfile.TemporaryDirectory() as work:
    os.chdir(work)
    original = book.read_bytes()
    word = ["--page", "2", "--line", "2", "--word", "3"]
    result = json.loads(run(helper, "locate", book, *word))
    assert result == dict(text="программе", page=2, rects=[[456, 4223, 689, 84]])
    note = 'Слово "№3" \\ end'
    new = "marked book.djvu"
    run(helper, "highlight", book, new, *word, "--comment", note)
    assert get(new, "print-txt") == get(book, "print-txt")
    api = runpy.run_path(str(helper))
    def areas(path):
        return api["forms"](get(path, "print-ant").decode())
    assert areas(new)[:-1] == areas(book)
    assert b"(rect 456 4223 689 84)" in get(new, "print-ant")
    assert book.read_bytes() == original
    before = Path(new).read_bytes()
    run(helper, "highlight", book, new, *word, fail=True)
    assert Path(new).read_bytes() == before
    shutil.copyfile(book, "col.djvu")
    Path("zones").write_text("""(page 0 0 3307 4678
 (column 1500 50 2800 3500 (line 1500 50 2800 80
  (word 1500 50 1650 80 "Right") (word 1680 50 1810 80 "side")))
 (column 10 50 1300 3500 (line 10 100 1300 125 (word 10 100 200 125 "Left"))))""")
    run("djvused", "-s", "-e", "select 2; set-txt zones", "col.djvu")
    locate = [helper, "locate", "col.djvu", "--page", "2", "--line"]
    assert json.loads(run(*locate, "1-2"))["text"] == "Right side Left"
    assert json.loads(run(*locate, "1", "--column", "2"))["text"] == "Left"
    assert json.loads(run(*locate, "1", "--word", "1-2"))["rects"] == [[1500, 50, 310, 30]]
    run(helper, "highlight", "col.djvu", "lines.djvu", "--page", "2", "--line", "1-2")
    assert get("lines.djvu", "print-ant").count(b"(hilite ") == 2
    for bad in [["0"], ["1-3"], ["2-1"], ["1-2", "--word", "1"], ["2", "--word", "2"],
                ["1", "--column", "3"], ["1", "--page", "0"]]:
        run(*locate, *bad, fail=True)
    print("PASS OCR coordinates, column order, ranges, failed selections and copy isolation")

    assert json.loads(run(helper, "list", new, "--page", "2"))[0]["comment"] == note
    edit = [helper, "edit", new, "edited.djvu", "--page", "2", "--id", "1"]
    for bad in [["--opacity", "101"], ["--color", "#zzz"], ["--comment", "\na"],
                ["--id", "2", "--comment", "bad"]]:
        run(*edit, *bad, fail=True)
        assert not Path("edited.djvu").exists()
    updated = json.loads(run(*edit, "--color", "#33AA22", "--comment", "Иван", "--opacity", "23"))
    assert updated == [dict(id=1, comment="Иван", rect=[456, 4223, 689, 84],
                            color="#33AA22", opacity=23)]
    run(helper, "remove", "edited.djvu", "clean.djvu", "--page", "2", "--id", "1")
    assert areas("clean.djvu") == areas(book)
    run(helper, "highlight", book, "box.djvu", "--page", "2", "--rect", "0,0,20,20")
    assert json.loads(run(helper, "list", "box.djvu", "--page", "2"))[0]["rect"] == [0, 0, 20, 20]
    assert areas("box.djvu")[:-1] == areas(book)
    run(helper, "highlight", book, "bad.djvu", "--page", "2", "--rect", "0,0,4000,20", fail=True)
    assert not Path("bad.djvu").exists()
    print("PASS page-local comment editing, removal and preserved links")

    def outline(path):
        return api["forms"](run("djvused", "-u", "-e", "print-outline", path).decode())[0]

    run(helper, "bookmark", new, "outline.djvu", *word)
    Path("moved").mkdir()
    renamed = Path("outline.djvu").rename("moved/renamed.djvu")
    assert outline(renamed) == outline(new) + [['"программе"', '"#2"']]
    assert areas(renamed) == areas(new)
    run(helper, "bookmark", renamed, "nested.djvu", *word, "--parent", "1.2", "--title", note)
    expected = outline(renamed)
    expected[1][3].append([api["quote"](note), '"#2"'])
    assert outline("nested.djvu") == expected
    run(helper, "bookmark", book, "missing.djvu", *word, "--parent", "1.999", fail=True)
    assert not Path("missing.djvu").exists()
    shutil.copyfile(book, "empty.djvu")
    run("djvused", "-s", "-e", "remove-outline", "empty.djvu")
    run(helper, "bookmark", "empty.djvu", "first.djvu", "--page", "3", "--title", "Start")
    assert outline("first.djvu") == ["bookmarks", ['"Start"', '"#3"']]
    print("PASS embedded outline after rename, nested and empty outlines, titles and links")

    def image(path):
        kind, dimensions, maximum, data = Path(path).read_bytes().split(b"\n", 3)
        w, h = map(int, dimensions.split())
        assert kind == b"P6" and maximum == b"255" and len(data) == 3*w*h
        return w, h, data

    run(helper, "crop", book, "word.ppm", *word)
    run(helper, "crop", book, "top.ppm", "--page", "2", "--rect", "456,371,689,84", "--top")
    run(helper, "crop", book, "hint.ppm", "--page", "2", "--rect", "456,4223,689,84,ef2929")
    assert image("word.ppm") == image("top.ppm") == image("hint.ppm")
    expected = run("ddjvu", "-format=ppm", "-page=2", "-1",
                   "-segment=689x84+456+4223", book, "-")
    assert Path("word.ppm").read_bytes() == expected
    run(helper, "crop", book, "word.ppm", *word, fail=True)
    assert Path("word.ppm").read_bytes() == expected
    run(helper, "crop", book, "bad.ppm", *word, "--top", fail=True)
    run(helper, "crop", book, "bad.ppm", "--page", "2", "--rect", "0,4677,20,2", fail=True)
    assert not Path("bad.ppm").exists()
    shutil.copyfile(book, "angles.djvu")
    w, h, data = image("word.ppm")
    assert (w, h) == (689, 84) and min(data) != max(data)
    for turn in (1, 2, 3):
        run("djvused", "-s", "-e", f"select 2; set-rotation {turn}", "angles.djvu")
        name = f"r{turn}.ppm"
        run(helper, "crop", "angles.djvu", name, *word)
        data = b"".join(data[i:i+3] for x in reversed(range(w)) for y in range(h)
                        for i in [3*(y*w+x)])
        w, h = h, w
        assert image(name) == (w, h, data), turn
    print("PASS crop from OCR, top-left and highlight, four rotations and no overwrite")

    if args.gui:
        import tkinter as tk
        from types import SimpleNamespace
        root = tk.Tk()
        viewer = api["Viewer"](root, book, 2)
        root.update()
        viewer.line.set("2")
        viewer.word.set("3")
        viewer.locate()
        assert viewer.selection["text"] == "программе"
        viewer.mode.set("Word")

        def click_word():
            x, y, u, v = viewer.display((456, 4223, 689, 84))
            event = SimpleNamespace(x=round((x+u)/2), y=round((y+v)/2))
            viewer.press(event)
            viewer.release(event)
            assert viewer.selection["text"] == "программе"

        click_word()
        viewer.comment.set(note)
        viewer.write("Add", "gui.djvu")
        assert viewer.saved[0]["comment"] == note
        viewer.listbox.selection_set(0)
        viewer.pick(None)
        viewer.comment.set("замена")
        viewer.write("Update", "gui2.djvu")
        assert viewer.saved[0]["comment"] == "замена"
        viewer.listbox.selection_set(0)
        viewer.pick(None)
        viewer.write("Delete", "gui3.djvu")
        assert not viewer.saved and areas("gui3.djvu") == areas(book)
        viewer.mode.set("Rectangle")
        viewer.press(SimpleNamespace(x=10, y=15))
        viewer.drag(SimpleNamespace(x=80, y=65))
        viewer.release(SimpleNamespace(x=80, y=65))
        assert len(viewer.selection["rects"]) == 1
        for rotation in range(1, 4):
            run("djvused", "-s", "-e", f"select 2; set-rotation {rotation}", "gui3.djvu")
            viewer.load()
            viewer.mode.set("Word")
            click_word()
        viewer.export("from-window.ppm")
        assert image("from-window.ppm") == image("r3.ppm")
        print("PASS Tk native-pixel region export")
        assert viewer.title.get() == "программе"
        viewer.title.set(note)
        viewer.add_bookmark("bookmarked.djvu")
        assert outline("bookmarked.djvu") == outline(book) + [[api["quote"](note), '"#2"']]
        print("PASS Tk bookmark from selected OCR with an edited title")
        root.destroy()
        print("PASS Tk display, OCR hit testing at four rotations, rectangle, add, update, delete")
