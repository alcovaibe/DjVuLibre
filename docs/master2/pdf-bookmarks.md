# Recover local PDF bookmarks

[Issue 24](https://github.com/alcovaibe/DjVuLibre/issues/24) · [P2 work log](p2.md)

A PDF destination such as `[page-reference /FitH]` has a usable page
reference even when the top coordinate is missing. DjVu page bookmarks
need only the physical page number. The optional [recovery tool](../../tools/djvu-bookmarks.py)
reads the original PDF outline and rebuilds it in a new DjVu file.

## Usage

Install the tools from this branch. Recovery requires Python 3, pypdf 6
and djvused. Point DJVUSED to the executable if it is outside PATH.

```sh
djvu-bookmarks.py source.pdf converted.djvu recovered.djvu
```

The existing conversion must be a standalone or bundled DjVu of the same
pages in the same order. Equal page counts are checked. The program cannot
detect a permutation or a different document with the same page count.
The new file receives a replacement outline, so retain the original file
if it contains custom bookmarks.

When a Ghostscript build with the djvusep device is available, the
[converter](../../tools/djvudigital) can also invoke the helper after
conversion and any requested Poppler edits.

```sh
djvudigital --recover-bookmarks source.pdf recovered.djvu
```

Use a plain PDF input and a new destination. This mode needs temporary
space for a separated stream and the generated document. It cannot be
combined with `--sepfile`. Without this switch the existing outline
is preserved. The helper also transfers [PDF page labels](pdf-labels.md)
by default when available.

## Destination and output rules

- Resolve each local page object by its object number and generation
  against the PDF page tree. Accept a direct destination or a local GoTo
  action, including names from the catalog's Dests dictionary or name tree.
  Transfer the page target only. PDF zoom and position are discarded.
- Skip entries without a usable local page or title. Promote their valid
  children to the nearest retained ancestor in document order. Ignore
  remote actions. No PDF action is executed by the recovery tool.
- Preserve UTF-8 titles and escape quotes and backslashes as DjVu strings.
  Replace ASCII controls with spaces. Limit nesting to 128 and the input
  outline to 65,535 entries. Reject repeated nodes or ambiguous page IDs.
- Fail if no local bookmarks remain, the page counts differ or the
  destination exists. Apply the outline to a private copy and compare the
  reopened titles, order, hierarchy, targets and page count. Publish with
  a hard link on the destination filesystem, which must support hard links.
  Neither input is opened for writing.

## Verification on 30 December 2026

Run the [regression](../../tests/master2/pdf-bookmarks.py) on Linux with
the installed tools, pypdf and stock Ghostscript with the pbmraw device.

```sh
python3 tests/master2/pdf-bookmarks.py "$PREFIX"
```

Using pypdf 6.21.4 and Ghostscript 10.05.1, the test created a two-page
PDF, rendered its pages, encoded them with cjb2 and combined them with
djvm. Five local bookmarks survived, including a direct and a named FitH
destination without the top coordinate. Three entries were skipped for
an unknown name, a remote action and a missing page. A valid child of a
skipped entry survived. Both page rasters matched before and after editing.
Existing output, unequal counts and an empty outline were rejected.

The shell integration test supplied a fixture separated stream to the
real csepdjvu and djvused executables. It checked dry run, recovery
and the failure path. A separate local build of GPL Ghostscript 10.05.1
used the unchanged [GSDjVu driver](https://github.com/alcovaibe/GSDjVu/tree/9aaf6c97842c126b7935b837c290c822012dc77d).
With that device, both 72 dpi and 300 dpi conversions preserved the
five local destinations and produced identical page pixels to the
ordinary conversion. The reporter's private PDF was unavailable.
Repeat the live comparison with the path to a suitable Ghostscript.

~~~sh
python3 tests/master2/pdf-bookmarks.py PREFIX --gsdjvu /path/to/gs
~~~
