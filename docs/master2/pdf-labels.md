# Logical PDF page titles

[Issue 21](https://github.com/alcovaibe/DjVuLibre/issues/21) asks the
[converter](../../tools/djvudigital) to preserve labels such as `i`, `ii`,
`1`, `2` and `Прил. А` by default. Page three can have title `1` while
its physical page number, pixels and bookmark target remain unchanged.

## Usage

Install the tools together. Conversion needs Ghostscript with the
`djvusep` device and `csepdjvu`. The optional title transfer needs
Python 3, pypdf 6, `djvu-bookmarks.py` next to `djvudigital` and
`djvused`. Set `GSDJVU` or `DJVUSED` for tools outside PATH.

```sh
djvudigital book.pdf book.djvu
djvudigital --page-labels --recover-bookmarks book.pdf with-outline.djvu
djvudigital --no-page-labels book.pdf native.djvu
djvused -u -e ls book.djvu
```

The automatic check runs on regular files beginning with `%PDF-`. If
the helper, dependencies or usable PageLabels are absent, the usual
conversion continues. Use `--page-labels` to require successful transfer.
Use `--no-page-labels` to bypass this step. Titles already emitted by
the Ghostscript device are left alone in that mode. Transferring titles
preserves the generated outline. [Bookmark recovery](pdf-bookmarks.md)
remains a separate choice.

Use an uncompressed full PDF and a new destination. `--sepfile`,
`--gsarg` and `--cseparg` disable the automatic step and are incompatible
with an explicit request. Custom backend arguments can reorder pages
without changing the page count. For an existing conversion, first
verify that it contains the same pages in the same order, then run

```sh
djvu-bookmarks.py --page-labels book.pdf original.djvu titled.djvu
```

Without any switches this helper retains its original bookmarks-only
behavior. It accepts a standalone or bundled DjVu. A standalone page
can become a one-page bundle because titles live in the document directory.
The helper checks equal page counts. It cannot detect a permutation or
an unrelated document of equal length.

## Transfer and verification

The [helper](../../tools/djvu-bookmarks.py) follows the catalog's
`/PageLabels` number tree, visiting `/Kids` in order and collecting
`/Nums` pairs. The first key must be zero. Every later key must increase
and refer to a physical page in the document. Each range extends to the
next key, even across a leaf boundary. A leaf's `/Limits` identifies its
first and last keys. Its last numbering rule can still apply beyond them.

For each zero-based page index, add the offset within its range to
`/St` (default 1), format using `/D`, `/r`, `/R`, `/a` or `/A` and prepend
`/P` when present. Alphabetic sequences continue after Z with AA, BB
and so on. A missing style gives just the prefix. Blank titles are
skipped. Controls are replaced with spaces. Quotes and backslashes
are escaped inside a quoted UTF-8 `set-page-title` argument. The helper
rejects repeated tree nodes, malformed ranges and unsupported styles.
Limits are 65,535 pages, 131,072 tree nodes, 4,096 UTF-8 bytes per
title and 8 MiB of title bytes overall.

The converter writes a temporary separated stream and runs `csepdjvu`.
After any requested Poppler edits the helper uses a private DjVu copy
to set titles by one-based physical page number. It reopens the file
with `djvused -u` to verify titles, outline and page count. Publishing
uses a hard link in the destination directory and never overwrites an
existing path. Allow disk space for the separated stream and DjVu copies.

## Regression checks

```sh
python3 tests/master2/pdf-labels.py PREFIX --gsdjvu /path/to/gs
python3 tests/master2/pdf-bookmarks.py PREFIX --gsdjvu /path/to/gs
python3 tests/master2/labels-regression.py PREFIX .
```

The first test builds a ten-page PDF with multiple number-tree leaves,
all five numbering styles and a Unicode prefix containing quotes and
command separators. It compares rendered pixels before and after transfer,
checks preservation of an existing outline and exercises rejection cases.
With `--gsdjvu` it also exercises automatic transfer, explicit opt-out,
combined outline recovery and custom backend argument guards. Omitting
this parameter runs the standalone helper checks.
