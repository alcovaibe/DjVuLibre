# Working with DjVu documents on Linux

Run the examples from the source root in a UTF-8 shell. Set `prefix` to an
installed DjVuLibre build. Keep the output in a fresh directory.

```sh
prefix=/absolute/path/to/installation
src="$PWD"
export PATH="$prefix/bin:$PATH"
export LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
work=$(mktemp -d)
cd "$work"
cp "$src/doc/djvulibre-book-ru.djvu" book.djvu
```

## Embed bookmarks · [#27](https://github.com/alcovaibe/DjVuLibre/issues/27)

`set-outline` replaces the existing outline. The example changes only the
copy. The nested bookmark points to page 3. References use one-based pages.

```sh
printf '%s\n' '(bookmarks ("Раздел А" "#2" ("Été 東京" "#3")) ("Низ страницы" "#5"))' > outline.txt
djvused -s -e 'set-outline outline.txt' book.djvu
djvused -u -e print-outline book.djvu
```

The bookmarks travel with the DjVu file. Use `remove-outline` in place of
`set-outline outline.txt` to delete them. The [selection editor](selections.md#bookmark-a-selection) can append to
the current tree and populate a title from OCR.

## Highlight an OCR word · [#9](https://github.com/alcovaibe/DjVuLibre/issues/9) and [#13](https://github.com/alcovaibe/DjVuLibre/issues/13)

The [selection editor](selections.md) adds an installed CLI and Tk window.
Use `djvu-select.py view book.djvu --page 2` to see or change highlights.
The older example below also serves as a regression check.

Use a bundled document with OCR line and word boxes. In the sample book,
page 2, line 2, word 3 contains “программе”. Numbers start at 1 and follow
the stored OCR order, including headers and footers.

```sh
python3 "$src/tests/master2/annotation-regression.py" "$prefix" "$src" \
  --input book.djvu --output highlighted.djvu \
  --page 2 --line 2 --word 3 --comment 'Проверить слово "программе"'
djvused -u -e 'select 2; print-ant' highlighted.djvu
```

The example reads `print-txt` coordinates, appends a yellow rectangular
`maparea` with an empty URL and a comment to the local page annotations,
then reopens the copy and checks its OCR and annotations. Shared entries
stay in their original component. The destination must be new. Without
`--output` the script discards the annotated copy after checking it.
Omit `--input` to test the bundled sample. Missing OCR boxes stop the
operation. The viewer controls highlight opacity and comment display.
The workflow uses the command line and adds no DjView interface controls.

## Crop a page · [#28](https://github.com/alcovaibe/DjVuLibre/issues/28)

For a DjView highlight, OCR selection or mouse drag use the
[region export](selections.md#export-an-image-region). The equivalent
lower-level commands for native or scaled pixels are shown below.

```sh
ddjvu -format=pgm -page=1 -1 -segment=192x126+361+2992 book.djvu native.pgm
ddjvu -format=pgm -page=1 -scale=150 -segment=192x126+180+520 book.djvu scaled.pgm
```

The segment is `width x height + left + bottom` in pixels **after scaling**.
The examples show different regions. `-1` uses native pixels, `-2` halves
the dimensions and `-scale=150` requests 150 dpi. For coordinates measured
from the top use `bottom = rendered_height - top - height`.

## Save selected pages · [#38](https://github.com/alcovaibe/DjVuLibre/issues/38)

Use the installed command to create a new bundled file from a bundled
or indirect source. Page numbers start at one and must increase. Repeated
numbers, reversed ranges, missing pages and existing destinations are
rejected before writing.

~~~sh
djvm -s book.djvu selected-with-outline.djvu 2-3,5
djvused -u -e print-outline selected-with-outline.djvu
~~~

This command passes the downstream option -bookmarks to ddjvu_document_save.
Numeric local targets and exact page IDs become positions in the new file.
For example #5 becomes #3. A target on an omitted page becomes a heading
if descendants survive. Other missing local targets disappear. External
URLs retain their text. Relative or viewer-specific fragments are outside
the supported local syntax. Links inside page annotations retain their
original values. Page images and OCR are copied without recompression.

To check the original API behavior without -bookmarks, build the C11
example against a shared installation.

```sh
cc -std=c11 "$src/tests/master2/save-pages.c" $(pkg-config --cflags --libs ddjvuapi) -o save-pages
./save-pages book.djvu selected.djvu -pages=2-3,5
djvused -e n selected.djvu
```

The output contains pages 2, 3 and 5 in that order. This example accepts
bundled documents and strictly increasing page numbers or ranges. It refuses
an existing destination, including the input file. It uses
`ddjvu_document_save` and creates a new bundled document without rasterizing
the pages. **The document outline is omitted.** Create new bookmarks using
the output page numbers. For example, original page 5 becomes page 3.

## Repeat the checks · [#48](https://github.com/alcovaibe/DjVuLibre/issues/48)

```sh
python3 "$src/tests/master2/document-regression.py" "$prefix" "$src"
```

The test uses Python's standard library and a C11 compiler. Static builds also
need a C++ linker and pkg-config. It verifies the bookmarks after removing
the text file and moving the book, compares four crops pixel for pixel and
checks the extracted text and native-resolution grayscale pixels of all three
selected pages. It also checks context creation and saving with `LANGUAGE`
set to `en`, `cs`, `de`, `fr`, `ja` and `zh` using the installed message files.
This Linux check leaves the original MSYS2 GCC 16.2 and DjView startup
scenario unverified.

## Export a searchable PDF · [#32](https://github.com/alcovaibe/DjVuLibre/issues/32)

For direct conversion with the full build, run
`ddjvu -format=pdf -pdftext -quality=85 book.djvu book.pdf`.
This opt-in path preserves existing hidden text, including content that
may be invisible in the image. See the [native export guide](searchable-pdf.md)
for rotations, page selection, unsupported crops and extraction checks.

The optional [Python example](../../tests/master2/searchable-pdf.py) uses the
full Linux build with XML and PDF support. It runs locally on trusted
documents and requires ReportLab and pypdf (tested with 4.4.10 and 6.21.4
respectively). Provide a TrueType font that permits embedding. These
dependencies are separate from the library and its build.

```sh
font=/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
python3 "$src/tests/master2/searchable-pdf.py" "$prefix" book.djvu page.pdf \
  --font "$font" --first 1 --last 1
pdftotext -layout page.pdf -
python3 "$src/tests/master2/pdf-regression.py" "$prefix" "$src" "$font"
```

The page range is one-based and inclusive. Omitting both limits selects the
whole document. The helper uses `ddjvu -format=pdf -quality=85` for the
image and `djvutoxml` for word or line boxes. It maps the top-left XML
coordinates to PDF points and overlays invisible text. It leaves the
installed tools unchanged and refuses to overwrite a file.

Use `--replace-unmapped` only if you accept substituting U+FFFD for invalid
UTF-8 or glyphs outside the font or supported character range. Strict mode
stops on those inputs. The example supports unrotated horizontal text in
the Unicode Basic Multilingual Plane. It performs no OCR. Pages without
text stay image-only and a selection with no usable boxes fails. Check
word separation, column order and copy/paste in the intended viewer.
The script assembles the PDF in memory. Prefer short page ranges for large
books. Bookmarks, links and source metadata are outside its scope.

The regression requires Poppler's `pdftotext` and `pdftoppm`. On the first
two pages of each bundled document it checks grayscale pixel equality at
96 dpi and non-whitespace character frequencies after documented
substitutions. A Cyrillic word must land within 0.1 point of all four
intended box edges. Character frequencies alone cannot establish reading
order. The older specification has non-UTF-8 text, and the Russian book
uses a private symbol absent from DejaVu Sans. Both require explicit
replacement for this two-page test.
