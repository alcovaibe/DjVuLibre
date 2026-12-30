# Searchable PDF export on master2

[Issue 32](https://github.com/alcovaibe/DjVuLibre/issues/32) asks for text
that can be searched and copied after conversion. Build the fork with TIFF
and PDF support. The [ddjvu command](../../tools/ddjvu.1) can now transfer
the existing hidden text directly.

```sh
ddjvu -format=pdf -pdftext -quality=85 book.djvu book.pdf
pdftotext -raw book.pdf -
ddjvu -format=pdf -pdftext -page=3,1-2 book.djvu selection.pdf
ddjvu -format=pdf -pdftext -eachpage book.djvu page-%d.pdf
```

Text export is opt-in. The original raster export remains the default.
Searchable output can expose text that differs from the visible image.
Inspect documents before distributing them. Cropped output with
`-segment` is refused because the underlying text covers the entire page.
The command does no new OCR and keeps pages without text as images.

## How it works

[ddjvu](../../tools/ddjvu.cpp) records the source page number, dimensions
and orientation after each successful render. When [tiff2pdf](../../tools/tiff2pdf.c)
writes each PDF page, a callback reads that page's text through
`ddjvu_document_get_pagetext` with word detail. This keeps reversed ranges,
repeated pages and skipped pages aligned with the TIFF directories. The
callback releases each text tree before processing the next page.

The output keeps the raster stream and adds invisible text operators. A
page transform scales unrotated DjVu coordinates to PDF points and applies
the initial quarter-turns. Each word, or coarser leaf where no words exist,
fills its original rectangle. Individual character positions use equal
advances. Empty and degenerate boxes are skipped. The writer emits leaves
in source order. PDF viewers can infer different spaces, line breaks and
reading order, particularly in columns and bidirectional passages.
This output has no tagged accessibility structure.

Each distinct Unicode scalar receives a compact code, shared across the
output file. Every group of 256 codes uses one nonpainting Type 3 font and
a ToUnicode map with UTF-16BE destinations. Supplementary characters use
surrogate pairs. Invalid UTF-8 is replaced with U+FFFD and C0 separators
become spaces. This path requires no font files, Python, XML tools or OCR
engine at runtime. The [Python example](document-tools.md) remains available
for workflows that need an external TrueType font.

## Repeat the checks

Use a full installation as PREFIX and the repository as SOURCE. The
[regression test](../../tests/master2/pdf-native.py) needs Python 3 and
Poppler's `pdftotext` and `pdftoppm`. Add `--pdfium` with pypdfium2
installed to check mixed scripts on the rotated fixture in a second reader.

```sh
python3 tests/master2/pdf-native.py PREFIX SOURCE
```

On Linux the first two pages of all six bundled documents produced the
same grayscale pixels at 96 dpi with and without text. Poppler's raw text
matched `djvutxt` in order after whitespace removal. The synthetic book
checked all four orientations, nonuniform scaling, text rectangles within
0.1 PDF point, Cyrillic, CJK, a supplementary symbol, a blank page, reordered
and repeated pages, and separate outputs. Another test copied 522 distinct
supplementary characters across three fonts. The test also checks PDF object
offsets and stream lengths and rejects incompatible command options.
