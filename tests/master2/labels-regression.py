#!/usr/bin/env python3
"""Check page labels and valid bookmarks at the csepdjvu input boundary.

The fixture follows tools/csepdjvu.1. PDF interpretation, Ghostscript,
GSDjVu and recovery of unresolved destinations are outside this test.
"""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile


LABELS = ("i", "ii", "1", "2", "Прил. А")
BOOKMARKS = """# B 0 (Предисловие) (#1)
# B 2 (Main) (#3)
# B 0 (Été) (#3)
# B 0 (Текст) (#4)
# B 0 (Appendix) (#5)
"""
OUTLINE = """(bookmarks
  ("Предисловие" "#1")
  ("Main" "#3" ("Été" "#3") ("Текст" "#4"))
  ("Appendix" "#5"))"""


def page(number):
    # A 64 x 32 bitonal foreground. Move an eight-pixel bar right on each page.
    left = 8 * number
    runs = bytes((left, 8, 64 - left - 8))
    return b"R4 64 32\n" + bytes([64]) * 8 + runs * 16 + bytes([64]) * 8


def test(prefix, work):
    env = dict(os.environ, LC_ALL="C.UTF-8")
    env["LD_LIBRARY_PATH"] = os.pathsep.join(
        filter(None, (str(prefix / "lib"), env.get("LD_LIBRARY_PATH")))
    )

    def run(tool, *args):
        return subprocess.check_output(
            [prefix / "bin" / tool, *args], cwd=work, env=env, timeout=30
        )

    for annotated in (False, True):
        name = "labelled" if annotated else "plain"
        document = name + ".djvu"
        source = work / (name + ".sep")
        with source.open("wb") as stream:
            for number, label in enumerate(LABELS, 1):
                stream.write(page(number))
                if annotated:
                    stream.write(f"# P ({label})\n".encode("utf-8"))
                    if number == 1:
                        stream.write(BOOKMARKS.encode("utf-8"))
        run("csepdjvu", source, document)
        source.unlink()

        rows = run("djvused", "-u", "-e", "ls", document).decode("utf-8").splitlines()
        if len(rows) != len(LABELS):
            raise SystemExit(f"{name} has unexpected components {rows!r}")
        for number, (label, row) in enumerate(zip(LABELS, rows), 1):
            # A logical title of "1" belongs to the third physical page.
            fields = row.split(maxsplit=4)
            expected = [f"p{number:04d}.djvu"]
            if annotated:
                expected.append("T=" + label)
            if fields[:2] != [str(number), "P"] or fields[3:] != expected:
                raise SystemExit(f"{name} page {number} has unexpected identity {row!r}")
            image = run("ddjvu", "-1", "-format=pbm", f"-page={number}", document, "-")
            bar = bytes(number) + b"\xff" + bytes(7 - number)
            raster = bytes(64) + bar * 16 + bytes(64)
            if image != b"P4\n64 32\n" + raster:
                raise SystemExit(f"{name} page {number} has unexpected pixels")

        actual = run("djvused", "-u", "-e", "print-outline", document).decode("utf-8")
        tokens = r'"[^"]*"|[^\s()]+|[()]'
        if re.findall(tokens, actual) != re.findall(tokens, OUTLINE if annotated else ""):
            raise SystemExit(f"{name} has an unexpected outline {actual!r}")

    print("PASS #21  Five logical labels match the correct physical pages and pixels")
    print("PASS #24  Five valid UTF-8 bookmarks preserve hierarchy, order and targets")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("source", type=Path, help="Suite source path. This test generates its own data.")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="djvu-labels-") as temp:
        test(args.prefix.resolve(), Path(temp).resolve())
