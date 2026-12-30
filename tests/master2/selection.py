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
