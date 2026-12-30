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

## Known PDF diagnostic

Both libtiff versions reported `TIFFWriteDirectorySec` at directory
offset zero during some PDF conversions, including those from the
baseline source. The converter calls `TIFFWriteDirectory` to reset its
encoder while the callbacks discard TIFF directory writes to keep them
out of the PDF. During this step, seeking to the virtual end with an
offset of zero returns zero. The diagnostic remains visible. The tests
above cover the specified files and output comparisons. This type
migration leaves the virtual stream's behavior unchanged.
