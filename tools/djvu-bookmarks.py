#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Copy a PDF's local page bookmarks into a new copy of its DjVu conversion."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

try:
    from pypdf import PdfReader
    from pypdf.errors import PyPdfError
    from pypdf.generic import IndirectObject, NameObject
except ImportError:
    raise SystemExit("Bookmark recovery requires Python 3 and pypdf 6") from None


def resolve(value):
    return value.get_object() if isinstance(value, IndirectObject) else value


def reference(ref):
    return (ref.idnum, ref.generation) if isinstance(ref, IndirectObject) else None


def field(obj, name):
    return resolve(obj.get(name)) if isinstance(obj, dict) else None


def named_destinations(root):
    # Read the original arrays. A view parser's default page on a malformed
    # destination would turn a missing reference into a spurious link to #1.
    names = {}
    seen = set()
    pending = [field(field(root, "/Names"), "/Dests")]
    while pending:
        node = resolve(pending.pop())
        if not isinstance(node, dict):
            continue
        key = reference(getattr(node, "indirect_reference", None)) or id(node)
        if key in seen:
            raise ValueError("Repeated PDF name tree node")
        seen.add(key)
        pending.extend(field(node, "/Kids") or [])
        items = field(node, "/Names") or []
        if len(items) % 2:
            raise ValueError("Incomplete PDF name tree")
        for i in range(0, len(items), 2):
            name = resolve(items[i])
            if name in names:
                raise ValueError("Ambiguous PDF destination name")
            names[name] = items[i + 1]
    return names


def recover(reader):
    root = reader.root_object
    pages = {}
    for number, page in enumerate(reader.pages, 1):
        key = reference(page.indirect_reference)
        if key is None or key in pages:
            raise ValueError("Ambiguous PDF page reference")
        pages[key] = number
    names = named_destinations(root)
    legacy = field(root, "/Dests")
    seen = set()
    skipped = 0

    def target(node):
        dest = field(node, "/Dest")
        if dest is None:
            action = field(node, "/A")
            if field(action, "/S") != "/GoTo":
                return None
            dest = field(action, "/D")
        if isinstance(dest, NameObject):
            dest = field(legacy, dest)
        elif isinstance(dest, (str, bytes)):
            dest = resolve(names.get(dest))
        if isinstance(dest, dict):
            dest = field(dest, "/D")
        # A local /FitH destination can omit its top coordinate. DjVu only
        # needs the page reference. Never use a remote or numeric page index.
        if isinstance(dest, list) and dest:
            return pages.get(reference(dest[0]))
        return None

    def walk(node, depth):
        nonlocal skipped
        result = []
        while isinstance(node, dict):
            key = reference(getattr(node, "indirect_reference", None)) or id(node)
            if key in seen or depth > 128 or len(seen) >= 65535:
                raise ValueError("Repeated or oversized PDF outline")
            seen.add(key)
            number = target(node)
            title = field(node, "/Title")
            children = walk(field(node, "/First"), depth + 1)
            if number and isinstance(title, str) and title.strip():
                title = re.sub(r"[\x00-\x1f\x7f]", " ", title)
                if len(title.encode("utf-8")) > 65535:
                    raise ValueError("Bookmark title too long for DjVu")
                quoted = title.replace("\\", "\\\\").replace('"', '\\"')
                result.append(f'("{quoted}" "#{number}"{"".join(children)})')
            else:
                skipped += 1
                result.extend(children)
            node = field(node, "/Next")
        return result

    entries = walk(field(field(root, "/Outlines"), "/First"), 1)
    if not entries:
        raise ValueError("No local PDF bookmarks with resolvable pages")
    return len(pages), "(bookmarks " + " ".join(entries) + ")", len(seen) - skipped, skipped


def convert(pdf, djvu, output):
    if os.path.lexists(output):
        raise ValueError("Output already exists")
    with pdf.open("rb") as stream:
        count, marks, kept, skipped = recover(PdfReader(stream))
    with djvu.open("rb") as stream:
        header = stream.read(25)
    if header[:8] != b"AT&TFORM" or not (
            header[12:16] == b"DJVU" or
            (len(header) == 25 and header[12:20] == b"DJVMDIRM" and header[24] & 128)):
        raise ValueError("Expected a standalone or bundled DjVu")
    command = shutil.which(os.environ.get("DJVUSED") or "djvused")
    if not command:
        raise ValueError("Cannot locate djvused")
    executable = str(Path(command).absolute())

    with tempfile.TemporaryDirectory(dir=output.absolute().parent) as tmp:
        work = Path(tmp)
        copy = work / "book.djvu"
        shutil.copyfile(djvu, copy)

        def edit(*options):
            return subprocess.check_output([executable, "-u", *options, copy.name], cwd=work)

        if int(edit("-e", "n")) != count:
            raise ValueError("PDF and DjVu page counts differ")
        (work / "outline").write_bytes(marks.encode("utf-8"))
        edit("-s", "-e", "set-outline outline")
        actual = edit("-e", "print-outline").decode("utf-8")
        tokens = r'"(?:\\.|[^"\\])*"|[()]|[^"()\s]+'
        if re.findall(tokens, marks) != re.findall(tokens, actual) or int(edit("-e", "n")) != count:
            raise ValueError("Reopened DjVu outline or page count differs")
        # Same filesystem, atomic publication, no overwrite even on a race.
        os.link(copy, output)
    print(f"Recovered {kept} local bookmarks, skipped {skipped} unresolved or unsupported entries",
          file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pdf", type=Path)
    parser.add_argument("djvu", type=Path, help="same pages in the same order as the PDF")
    parser.add_argument("output", type=Path, help="new DjVu file with a replaced outline")
    args = parser.parse_args()
    try:
        convert(args.pdf, args.djvu, args.output)
    except (OSError, ValueError, PyPdfError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Bookmark recovery failed: {error}\n")


if __name__ == "__main__":
    main()
