# CodeQL review of long switch cases on master2

30 December 2026 · [Build guide](README.md) · [Five quality queries](../../tests/master2/quality.qls)

The full Linux build of [46a91b3](https://github.com/alcovaibe/DjVuLibre/commit/46a91b3e5d3cf64fc13afba5ad8c448d504fa407)
produced 11 results for `cpp/long-switch`. The query reports a switch
if at least one branch spans more than 30 lines. The report lists 14
long branches in those 11 switches. Each change below covers a single
reported switch. Line numbers refer to that starting revision.

The aim is to keep each dispatch readable while retaining format choices,
byte order, error handling and exported interfaces. All helpers are private
to their translation units. Public headers and the query suite stay unchanged.

Run checks from the source root. Set `BUILD` to an absolute configured build
directory and `PREFIX` to its installation. For comparisons, `BASE` points
to an unmodified source snapshot of 46a91b3. The tests use temporary inputs
and outputs and require no hosted jobs.

## Isolate XML encoding detection for a leading zero pair

[UnicodeByteStream.cpp, line 248](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/libdjvu/UnicodeByteStream.cpp#L248)
had a 34-line branch for a two-byte zero prefix. `init_zero_prefix` now
distinguishes UCS-4 byte orders and the UTF-8 fallback. It consumes a
byte order mark but keeps a literal opening angle bracket. The test
reads Cyrillic XML from a nonzero offset in big-endian and 2143 order,
with and without a byte order mark, then restarts the decoder.

```sh
c++ -std=c++11 -DHAVE_CONFIG_H -I"$BUILD" -Ilibdjvu tests/master2/switch-unicode.cpp \
  -L"$PREFIX/lib" -ldjvulibre -pthread -o "$BUILD/switch-unicode"
LD_LIBRARY_PATH="$PREFIX/lib:${LD_LIBRARY_PATH:-}" "$BUILD/switch-unicode"
```

## Separate MMR vertical offsets from reference run updates

[MMRDecoder.cpp, line 596](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/libdjvu/MMRDecoder.cpp#L596)
grouped seven vertical modes in a 41-line branch. `vertical_offset`
maps them to signed displacements. Only a negative value backs up one
reference run. Zero and positive values advance by one. The pixel test
uses a moving bar, mixed transitions, multiple strips and both polarities.

```sh
python3 tests/master2/switch-mmr.py "$PREFIX"
```

## Simplify the two-neighbor connectivity rule in JB2 smoothing

[frames.cpp, line 152](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/tools/jb2cmp/frames.cpp#L152)
used 33 lines to handle two direct neighbors. The local rule preserves
the center for opposite neighbors. With adjacent neighbors, the shared
diagonal determines whether a filled two-by-two square can lose its
center. The test exercises 5,832 three-color neighborhoods with exactly
two direct neighbors and the in-place transformation of a 7×7 glyph.

```sh
c++ -std=c++98 -Wall -Wextra -Werror tests/master2/switch-frames.cpp -o "$BUILD/check-frames"
"$BUILD/check-frames"
```

## Reuse the JB2 connectivity rule when transforming pixels

[frames.cpp, line 249](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/tools/jb2cmp/frames.cpp#L249)
repeated the 33-line decision in `donut_transform_pixel`. The white-center
guard stays ahead of the common rule. The other degrees, scan order and
rank calculation are unchanged. Repeat the preceding test. During this
review all 19,683 three-color neighborhoods and all 65,536 binary 4×4
glyphs matched 46a91b3. The two steps also matched in 16 byte comparisons
of cjb2 output across two build profiles and four compression settings.

## Extract TIFF codec selection from ddjvu format dispatch

[ddjvu.cpp, line 481](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/tools/ddjvu.cpp#L481)
contained a 41-line compression decision. The file-local selector
honors the raw override and returns the first applicable codec in
Group 4, JPEG, Deflate, LZW and PackBits order, then falls back to
uncompressed data. The temporary PDF raster retains its preference
for Deflate over LZW. The test checks eleven TIFF tags and five PDF
combinations in the full profile and both disabled-format diagnostics
in the small profile. Run with the matching installation for each.

```sh
python3 tests/master2/switch-ddjvu.py "$PREFIX" full
python3 tests/master2/switch-ddjvu.py "$SMALL_PREFIX" small
```

## Give ddjvu dedicated R4 and TIFF output functions

[ddjvu.cpp, line 567](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/tools/ddjvu.cpp#L567)
contained two long branches (36 and 77 lines). The format switch now
delegates R4 runs to `write_rle` and both TIFF and PDF raster output to
`write_tiff`. Repeat the two commands above. Seven R4 rows exercise
zero-length leading runs and the 191/192 and 16383/16384 transitions.
The full profile also compares cropped TIFF scanlines with PBM, PGM
and PPM output and checks the TIFF metadata. Against 46a91b3, output
bytes and verbose format messages matched in 34 full and 22 small
cases at each of the two ddjvu revisions.

## Factor TIFF palette and extra-sample handling out of the color switch

[tiff2pdf.c, line 1595](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/tools/tiff2pdf.c#L1595)
had long RGB, palette and separated-color branches (72, 41 and 69
lines). A shared palette reader interleaves high bytes from the color
maps. A second helper handles both alpha modes and the inverse CMYK
fallback. Indexed input no longer jumps between cases.

The test builds a small driver for the embedded converter. Run with
a TIFF-enabled Linux build, libtiff development files, Pillow and
pypdf. It checks RGB, associated and unassociated alpha, ordinary CMYK,
indexed RGB and gray. With `--baseline` it compares complete PDFs for
unchanged cases against the original converter using identical options
and a fixed creation date. Omit that argument for standalone checks.
The unusual four-channel indexed TIFF path lacks a representative sample.

```sh
python3 tests/master2/switch-tiff.py "$BUILD" --baseline "$BASE"
```

## Split JPEG strip configuration around codec selection

[tiff2pdf.c, line 2844](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/tools/tiff2pdf.c#L2844)
had a 45-line JPEG strip case. Copy YCbCr sampling and reference
levels first, enable JPEG, then set the table mode, color conversion and
quality. The caller retains its original buffer cleanup on codec failure.
The converter check above now decodes RGB and gray JPEG streams with
default quality and quality 88 and compares the PDFs with 46a91b3.

## Share JPEG settings with the TIFF tile writer

[tiff2pdf.c, line 3317](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/tools/tiff2pdf.c#L3317)
repeated 35 lines of JPEG configuration. Reuse the strip helpers,
retaining the tile writer's existing compression call and write-result
check. Run the same converter test on a 39×25 RGB page made of six
16×16 tiles. It checks full tiles and clipped right, bottom and corner
tiles by decoding each JPEG and reading its PDF dimensions.

## Isolate JPEG frame copying and restart interval calculation

[tiff2pdf.c, line 3687](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/tools/tiff2pdf.c#L3687)
used a 42-line case for start-of-frame markers. The new helper copies
the first strip's frame, computes the restart interval from the original
sampling factors and dimensions, and substitutes the full page height.
The three-strip test checks the height, restart interval and two restart
markers. The generated PDF was byte-identical to 46a91b3.

The same three-strip PDF decoded incorrectly on both revisions. The
isolated refactoring recorded this as an expected failure. The separate
JPEG fix below makes the pixel comparison mandatory.

## Resolve Group 4 image dimensions before writing the PDF filter

[tiff2pdf.c, line 5376](https://github.com/alcovaibe/DjVuLibre/blob/46a91b3e5d3cf64fc13afba5ad8c448d504fa407/tools/tiff2pdf.c#L5376)
had a 49-line CCITT Group 4 branch. Resolve columns and rows once for
the page or tile before serializing the filter parameters. Tile zero
is the whole page. The remaining one-based numbers map to zero-based
edge checks. The converter test compares both page polarities and all
six tiles of a 39×25 bitonal input, including a 7×9 corner.

The eleven refactorings preserve output bytes against the original
converter on the TIFF fixtures. The separate pixel issue recorded in
the preceding section is independent of the switch layout.

## Preserve all JPEG strips when embedding TIFF pages in PDF

The 48×41 YCbCr reproducer contains three strips of 16, 16 and 9 rows.
The first end-of-image marker stopped decoding before the first restart
marker. On 46a91b3 this left the lower two bands gray. Strip boundaries
now carry restart markers and the joined scan ends with one end-of-image
marker. For compatible baseline JPEG strips this preserves the compressed
data without another lossy encode.

The join requires shared tables and matching frame and scan headers
apart from the final strip height. When a strip defines its own tables
or uses a different header layout, libtiff decodes the strips separately.
The output then uses the requested compression, which can increase PDF
size. For contiguous multi-strip YCbCr input the decoder returns complete
RGB rows so that subsampled padding cannot shift the next strip.
Single-strip and tiled inputs retain their original paths.

Run the converter test above. It compares all decoded pixels at 1, 2, 3
and 10 strips, including a partial final strip and restart numbering
across RST7. The single-strip PDF must still match 46a91b3 byte for byte.
The forced JPEG encoder at quality 88 allows a difference of at most
three levels per channel on these samples. Lossless fallback tests cover
color and gray bands with private tables, one shared table type and
mixed shared luminance and private chroma quantization tables.

An independent PDFium rendering at native pixel dimensions with image
smoothing off matched every pixel on 16 PDFs (two heights, four table
modes, default output and forced JPEG). Poppler no longer diagnosed a
premature end-of-image marker. With smoothing on, the viewer can blend
adjacent rows at band boundaries.

## Integration checks against 46a91b3

- Linux full and small builds passed `make check`, the regression
  scripts and 20 and 16 smoke groups respectively. Rendered PGM and text
  hashes matched on all six bundled DjVu documents. Both the reference
  and updated full runs logged the existing libtiff warning about a
  directory at offset zero during PDF export.
- The installed public headers, SONAME `libdjvulibre.so.21` and 2,857
  defined dynamic symbol names and types matched in the full build.
  A C client built against the old installation opened the 48-page
  Russian book using the new shared object. All 38 header probes passed.
  The Windows check inspected project metadata only. No native Windows
  build or binary compatibility check was performed.
- CodeQL CLI 2.27.7 with `codeql/cpp-queries` 1.10.2 ran the same five
  maintainability queries on fresh full builds. The total fell from 95
  to 84. All 11 `cpp/long-switch` results disappeared. The remaining 77
  class dependency and 7 field-count reports matched by rule, location
  and message after sorting grouped message lines. No query or threshold
  changed. This comparison covers only the quality suite.

To repeat the CodeQL comparison, run these commands from a fresh,
configured full source tree for each revision. Use a new absolute
directory outside the sources for `OUT` each time.

```sh
mkdir -p "$OUT"
codeql database create "$OUT/database" --language=cpp --source-root="$PWD" --command='make -j4'
codeql database analyze "$OUT/database" tests/master2/quality.qls \
  --format=sarifv2.1.0 --output="$OUT/quality.sarif"
```
