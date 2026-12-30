# TIFF field widths in ddjvu and PDF export

The [TIFF writer](../../tools/ddjvu.cpp) and the [embedded converter](../../tools/tiff2pdf.c)
use exact-width integers from `<stdint.h>`. TIFF field access is variadic.
The argument type depends on the tag. In particular, bits per sample and
samples per pixel use 16-bit values, image dimensions use 32-bit values,
and libtiff returns strip and tile byte counts through a pointer to an
array of 64-bit values. The previous local `uint64` macro could fall back
to `size_t`. The converter now uses `uint64_t` for those counts and
`toff_t` for the result of its TIFF seek wrapper.

The [private header](../../tools/tiff2pdf.h) defines
`TIFF_DISABLE_DEPRECATED` before including the TIFF headers. Libraries that
support the switch omit the legacy integer aliases. Introducing a new
use in either source then fails compilation. Earlier headers that ignore
the macro still receive standard fixed-width types. These changes apply
only to the tools. The installed C headers and the shared library's
interfaces are unchanged by this conversion.

## Native checks

Run `make check` in the configured build directory. With TIFF enabled,
[build-check.sh](../../tests/master2/build-check.sh) renders the same
57 × 97 RGB image as uncompressed TIFF and PPM. The
[C probe](../../tests/master2/tiff-types.c) checks the TIFF tags and two
strip byte counts (64 and 33 rows), compares every scanline and rejects
extra pages or bytes. The two strips have different lengths so a mistake
in element size or indexing is visible. The probe also builds without
TIFF and identifies that profile before the script requests TIFF output.
Cross-builds compile the probe and leave execution to the target.

For the additional full-profile regressions, use the same libtiff build
for both converters. Run from the repository root with a built and
installed full profile. `BASELINE` is the pre-migration source directory
and `BUILD` contains the matching `config.h`. Export `TIFF_CFLAGS`,
`TIFF_LIBS` and the runtime library path when using a private prefix.

```sh
python3 tests/master2/switch-ddjvu.py "$PREFIX" full
python3 tests/master2/switch-tiff.py "$BUILD" --baseline "$BASELINE"
```

The converter test uses Pillow and pypdf. Deprecation warnings fail the
candidate compile. A reference tree may still use the old aliases.

## Isolated migration results

The Linux x86-64 comparison used [1a542b9](https://github.com/alcovaibe/DjVuLibre/commit/1a542b977c4169a5a0ce1b0fe50959eaff83f47a),
GCC 14.2, C++11 and Debian libtiff 4.7.0-3+deb13u3. This run held the
dependency version constant to isolate the source change.

* The two original files failed to compile with the compatibility aliases
  disabled. The updated files compiled with the aliases disabled and no
  deprecation warnings. The baseline had 176 diagnostics at 158 unique
  source positions, 150 in the converter and eight in the writer.
* The native test passed on the updated build. Its pixel comparison also
  passed on the baseline files and rejected a deliberate change in the
  last row of the PPM.
* The installed command passed 11 TIFF cases, five PDF cases, three
  scanline comparisons and seven RLE rows. All seven converter groups
  passed, including JPEG strips, split tables, edge tiles and CCITT.

A second check used libtiff 4.7.2, libjpeg-turbo 3.2.2 and zlib 1.4.
Both sources passed syntax checks with the new headers. The C probe
and both converters were compiled against the new libraries. All seven
converter groups passed again. The installed command also passed the
same TIFF, PDF, scanline and RLE cases with these shared libraries loaded.

## PDF directory diagnostics after the C++11 migration

The full build at [342f1ab](https://github.com/alcovaibe/DjVuLibre/commit/342f1abffb34a3cd216c6f1f2a77c376ad2e2308)
returned success even when libtiff reported a directory at offset zero.
Two independent messages had the same prefix, `TIFFWriteDirectorySec`.

* The converter requested a TIFF directory to reset the encoder after each
  image or tile. Its callbacks discarded the directory and returned zero
  for a seek to the end of the virtual file. That offset is reserved for
  the TIFF header. Returning a fixed nonzero offset would leave libtiff
  looking for a previous directory that the converter never stored.
* The intermediate TIFF used Deflate tag 32946, which libtiff warns about.
  The PDF path now prefers tag 8 when available. It still accepts both
  tags on input. A user requesting a standalone ZIP-compressed TIFF gets
  the same tag 32946 as before and may still see the legacy-tag warning.

The PDF writer now appends objects sequentially. Compressed data eligible
for copying bypasses the encoder. Each image or tile requiring encoding
gets an independent libtiff handle for one strip. The callbacks count its
private TIFF header before attaching the PDF stream. A seek reports the
virtual position without moving the real file. The stream length counts
only the encoded bytes. After the synchronous `TIFFWriteEncodedStrip`
call, the converter detaches the PDF, sets the handle to read-only and
closes it. This releases codec state without flushing a TIFF directory.
Tag setup and strip failures propagate to the caller. The converter
does not install a libtiff message filter.

### Reproduce and verify

The native `make check` uses the compiled probe to detect PDF support,
exports both pages of lizard2002 with raw and ZIP settings and checks
the image and page counts. Unexpected stderr fails the test even when
the command returns success. The new test failed on the old binary
and also caught the remaining Deflate warning after the first fix.

Run the two converter checks above with the reference source at
`342f1ab`. For the installed comparison set `OLD_PREFIX` to an installation
of that revision built with the same codecs. Use Poppler, Pillow, pypdf
and pypdfium2. Omit `--pdfium` to skip the second PDF reader.

```sh
python3 tests/master2/pdf-native.py "$PREFIX" "$PWD" --baseline "$OLD_PREFIX" --pdfium
```

On Linux x86-64 with GCC 14.2, C++11 and the pinned codecs, native checks
went from 21 to 22. All 20 full smoke groups passed. The comparison
exports six documents at 215 × 300 with raw and JPEG quality 85 plus OCR,
and ZIP without OCR. Poppler compares grayscale renders scaled to 225
pixels and the extracted text. The test also checks cross-reference
offsets and stream lengths. The 219 pages in each of the three settings
gave 657 matching page results. Across 18 PDFs the directory diagnostics
fell from 876 to zero (657 offset errors and 219 Deflate warnings).
The separate 96 dpi checks compare the first two pages of each book
with and without OCR.

The eight direct converter groups passed with libtiff 4.7.0 and 4.7.2.
They include a new three-page fixture with different dimensions, exact
RGB pixels in order, and forced raw and Deflate encoding. Earlier JPEG,
CCITT and edge-tile coverage remains active. All 11 TIFF cases, five
PDF cases, three scanline comparisons and seven RLE rows also passed.
Only private tool code changed. Both installed headers and all 2,864
shared library names and types matched the baseline.
