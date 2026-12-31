#!/usr/bin/env python3
"""Compare XML bytes and warm export times on two installed Linux builds."""
import argparse
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import tempfile
import time
from xml.etree import ElementTree as ET


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def tool(prefix, name, *args, cwd=None):
    env = os.environ.copy()
    libs = env.get("LD_LIBRARY_PATH")
    env["LD_LIBRARY_PATH"] = str(prefix / "lib") + (":" + libs if libs else "")
    env["LC_ALL"] = "C.UTF-8"
    return subprocess.run([prefix / "bin" / name, *args], env=env, cwd=cwd,
                          stdout=subprocess.PIPE, check=True, timeout=90).stdout


def compare_bytes(prefixes, path, *options, utf8=False):
    old, new = (tool(p, "djvutoxml", *options, path) for p in prefixes)
    if utf8 and path.name == "djvu2spec.djvu" and old != new:
        text = old.decode("utf-8", "replace")
        require(text.count("\ufffd") == 43, "Unexpected legacy OCR input")
        old = text.encode("utf-8")
    require(old == new, f"Changed XML for {path.name} {options}")
    return new


def compare(prefixes, path, *options):
    return ET.fromstring(compare_bytes(prefixes, path, *options))


def check_layers(prefixes, sample, work):
    # Create one set of test files. Both executables must see the same URLs.
    book = work / "rotated.djvu"
    shutil.copyfile(sample, book)
    (work / "shared.ant").write_text('(maparea "#2" "handbook" (rect 50 50 75 55))\n',
                                     encoding="ascii")
    tool(prefixes[0], "djvused", "-s", "-e",
         "create-shared-ant; set-ant shared.ant; select 1; set-rotation 1; "
         "select 2; set-rotation 3", book, cwd=work)
    indirect = work / "indirect"
    indirect.mkdir()
    tool(prefixes[0], "djvmcvt", "-i", book, indirect, "index.djvu")
    for path in (book, indirect / "index.djvu"):
        root = compare(prefixes, path)
        require(len(root.findall(".//AREA[@alt='handbook']")) == 2, "Lost shared links")
        require({p.get("value") for p in root.iter("PARAM") if p.get("name") == "ROTATE"}
                == {"90", "270"}, "Lost rotation")
        require(all(int(o.get("width")) > int(o.get("height")) for o in root.iter("OBJECT")),
                "Orientation did not swap dimensions")
        for options in (("--with-text",), ("--without-anno",), ("--with-anno",),
                        ("--without-text",), ("--with-text", "--with-anno"),
                        ("--without-text", "--without-anno"), ("--page", "2")):
            compare(prefixes, path, *options)

    single = work / "single.djvu"
    tool(prefixes[0], "djvused", "-e", "select 1; save-page-with single.djvu", sample, cwd=work)
    root = compare(prefixes, single)
    require(len(root.findall(".//OBJECT")) == 1 and root.find(".//WORD") is not None,
            "Missing single-page OCR")
    # Add an IFF metadata chunk to a standalone page, in each supported encoding.
    raw = single.read_bytes()
    require(raw[:8] == b"AT&TFORM" and raw[12:16] == b"DJVU", "Unexpected page format")
    meta = work / "meta.xml"
    compressed = work / "meta.bzz"
    meta.write_bytes(b'<METADATA>example</METADATA>')
    tool(prefixes[0], "bzz", "-e", meta, compressed)
    for name, payload in ((b"METa", meta.read_bytes()), (b"METz", compressed.read_bytes())):
        body = raw[12:] + bytes(len(raw) % 2) + name + len(payload).to_bytes(4, "big") + payload
        single.write_bytes(raw[:8] + len(body).to_bytes(4, "big") + body)
        require(compare(prefixes, single).findtext(".//METADATA") == "example", "Lost metadata")
    print("PASS: single page, rotated bundled and indirect books, links, options, METa and METz")


def benchmark(prefixes, book, runs, *options):
    expected = tool(prefixes[0], "djvutoxml", *options, book)
    require(tool(prefixes[1], "djvutoxml", *options, book) == expected, "Warmup mismatch")
    times = ([], [])
    for i in range(runs):
        for j in ((1, 0) if i % 2 else (0, 1)):
            start = time.perf_counter()
            result = tool(prefixes[j], "djvutoxml", *options, book)
            times[j].append(time.perf_counter() - start)
            require(result == expected, "Timed export changed the XML")
    old, new = map(statistics.median, times)
    label = " ".join(options) or "default"
    print(f"{book.name} {label}, {len(expected)} bytes, {runs} pairs, "
          f"median {old:.4f} s -> {new:.4f} s ({old / new:.2f}x)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--utf8", action="store_true",
                        help="expect repaired legacy OCR in djvu2spec, validate every XML document")
    args = parser.parse_args()
    prefixes = args.baseline.resolve(), args.candidate.resolve()
    require(prefixes[0] != prefixes[1] and args.runs > 0, "Use distinct prefixes and positive runs")
    docs = args.source.resolve() / "doc"
    files = sorted(docs.glob("*.djvu"))
    pages = 0
    for doc in files:
        data = compare_bytes(prefixes, doc, utf8=args.utf8)
        count = int(tool(prefixes[0], "djvused", "-e", "n", doc))
        require(data.count(b"<OBJECT ") == count, f"Wrong page count for {doc}")
        if args.utf8 or doc.name != "djvu2spec.djvu":
            ET.fromstring(data)
        pages += count
    mode = "UTF-8" if args.utf8 else "byte-identical"
    print(f"PASS: {mode} XML for {len(files)} documents and {pages} pages")
    with tempfile.TemporaryDirectory() as tmp:
        check_layers(prefixes, docs / "lizard2002.djvu", Path(tmp))
    book = docs / "djvulibre-book-ru.djvu"
    benchmark(prefixes, book, args.runs)
    benchmark(prefixes, book, args.runs, "--without-text", "--without-anno")


if __name__ == "__main__":
    main()
