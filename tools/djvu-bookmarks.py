#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Copy a PDF's local bookmarks or page labels to a new DjVu conversion."""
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
    raise SystemExit("PDF navigation requires Python 3 and pypdf 6") from None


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


def label_number(style, value):
    if style is None:
        return ""
    if style == "/D":
        return str(value)
    if style in ("/A", "/a"):
        # PDF sequences use AA, BB, ... after Z.
        repeat, letter = divmod(value - 1, 26)
        if repeat >= 4096:
            raise ValueError("PDF alphabetic label too long")
        return chr(ord(style[1]) + letter) * (repeat + 1)
    if style not in ("/R", "/r") or value > 3999999:
        raise ValueError("Unsupported PDF page numbering")
    text = ""
    for unit, symbol in ((1000, "M"), (900, "CM"), (500, "D"), (400, "CD"),
                         (100, "C"), (90, "XC"), (50, "L"), (40, "XL"),
                         (10, "X"), (9, "IX"), (5, "V"), (4, "IV"), (1, "I")):
        n, value = divmod(value, unit)
        text += symbol * n
    return text if style == "/R" else text.lower()


def page_labels(reader):
    root = field(reader.root_object, "/PageLabels")
    if root is None:
        raise ValueError("PDF has no PageLabels")
    count = len(reader.pages)
    if not 1 <= count <= 65535:
        raise ValueError("Unsupported PDF page count")
    # /Limits indexes the first and last *keys* of a node. A numbering
    # range can continue past a leaf's last key, up to the next range.
    pending = [root]
    seen = set()
    ranges = []
    while pending:
        node = resolve(pending.pop())
        key = reference(getattr(node, "indirect_reference", None)) or id(node)
        if not isinstance(node, dict) or key in seen or len(seen) >= 131072:
            raise ValueError("Missing or repeated PDF PageLabels node")
        seen.add(key)
        kids, nums = field(node, "/Kids"), field(node, "/Nums")
        if isinstance(kids, list) and kids and nums is None:
            pending.extend(reversed(kids))
            continue
        if kids is not None or not isinstance(nums, list) or not nums or len(nums) % 2:
            raise ValueError("Invalid PageLabels number tree")
        for i in range(0, len(nums), 2):
            index, spec = resolve(nums[i]), resolve(nums[i + 1])
            if (not isinstance(index, int) or not isinstance(spec, dict) or
                    not 0 <= index < count or (not ranges and index != 0) or
                    (ranges and index <= ranges[-1][0])):
                raise ValueError("Invalid PDF page label range")
            ranges.append((index, spec))

    labels = {}
    total = 0
    for i, (start, spec) in enumerate(ranges):
        stop = ranges[i + 1][0] if i + 1 < len(ranges) else count
        prefix = resolve(spec.get("/P", ""))
        first = resolve(spec.get("/St", 1))
        style = field(spec, "/S")
        if ((style is not None and not isinstance(style, NameObject)) or
                not isinstance(first, int) or not 1 <= first <= 0x7fffffff or
                not isinstance(prefix, str) or isinstance(prefix, NameObject)):
            raise ValueError("Invalid PDF page label prefix or start")
        prefix = re.sub(r"[\x00-\x1f\x7f]", " ", prefix)
        for index in range(start, stop):
            title = prefix + label_number(style, first + index - start)
            length = len(title.encode("utf-8"))
            total += length
            if length > 4096 or total > 8 * 1024**2:
                raise ValueError("PDF page labels too long")
            if title.strip():
                labels[index + 1] = title
    if not labels:
        raise ValueError("No nonempty PDF page labels")
    return count, labels


def set_labels(work, edit, labels):
    with (work / "titles").open("w", encoding="utf-8", newline="\n") as script:
        for page, title in labels.items():
            quoted = title.replace("\\", "\\\\").replace('"', '\\"')
            script.write(f'select {page}\nset-page-title "{quoted}"\n')
    edit("-s", "-f", "titles")


def verify_labels(listing, labels):
    found = set()
    for line in listing.decode("utf-8").split("\n"):
        match = re.match(r"^ *(\d+) P +\d+  (.*)$", line)
        if match and int(match[1]) in labels:
            page = int(match[1])
            # djvused omits T= when the title equals the component ID.
            if not (match[2].endswith(" T=" + labels[page]) or match[2] == labels[page]):
                raise ValueError(f"Reopened title differs on page {page}")
            found.add(page)
    if found != labels.keys():
        raise ValueError("Missing DjVu page titles")


def convert(pdf, djvu, output, bookmarks, titles):
    if os.path.lexists(output):
        raise ValueError("Output already exists")
    with pdf.open("rb") as stream:
        reader = PdfReader(stream)
        if bookmarks:
            count, marks, kept, skipped = recover(reader)
        if titles:
            count, labels = page_labels(reader)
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
        if bookmarks:
            (work / "outline").write_bytes(marks.encode("utf-8"))
            edit("-s", "-e", "set-outline outline")
        else:
            marks = edit("-e", "print-outline").decode("utf-8")
        if titles:
            set_labels(work, edit, labels)
            verify_labels(edit("-e", "ls"), labels)
        actual = edit("-e", "print-outline").decode("utf-8")
        tokens = r'"(?:\\.|[^"\\])*"|[()]|[^"()\s]+'
        if re.findall(tokens, marks) != re.findall(tokens, actual) or int(edit("-e", "n")) != count:
            raise ValueError("Reopened DjVu outline or page count differs")
        # Same filesystem, atomic publication, no overwrite even on a race.
        os.link(copy, output)
    if bookmarks:
        print(f"Recovered {kept} local bookmarks, skipped {skipped} unresolved or unsupported entries",
              file=sys.stderr)
    if titles:
        print(f"Transferred {len(labels)} PDF page labels", file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--recover-bookmarks", action="store_true",
                        help="replace outline (default when no options are given)")
    parser.add_argument("--page-labels", action="store_true", help="copy logical page titles")
    parser.add_argument("--has-page-labels", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("pdf", type=Path)
    parser.add_argument("djvu", nargs="?", type=Path, help="same pages in the same order as the PDF")
    parser.add_argument("output", nargs="?", type=Path, help="new DjVu file")
    args = parser.parse_args()
    try:
        if args.has_page_labels:
            if args.djvu or args.recover_bookmarks or args.page_labels:
                parser.error("--has-page-labels takes only a PDF input")
            with args.pdf.open("rb") as stream:
                page_labels(PdfReader(stream))
            return
        if args.output is None:
            parser.error("expected PDF, DjVu input and new DjVu output")
        convert(args.pdf, args.djvu, args.output, args.recover_bookmarks or not args.page_labels,
                args.page_labels)
    except (OSError, ValueError, PyPdfError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"PDF navigation failed: {error}\n")


if __name__ == "__main__":
    main()
