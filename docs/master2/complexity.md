# Function complexity after the C++11 migration

The [second pass](#second-pass-at-90b442b) covers the next 25 functions
and records the latest verification results.

## First pass at d26db61

The starting point is [master2 at d26db61](https://github.com/alcovaibe/DjVuLibre/commit/d26db61697323e3c97b5234c86848176edc49c45).
This pass covers the ten highest cyclomatic complexity numbers (CCN) and
23 related functions. Lizard 1.26.2 scans `libdjvu`, `tools` and `xmltools`
as C++ in both trees. The review threshold remains strictly greater than
15. No files or diagnostics were excluded.

| Measure | Before | After |
| --- | ---: | ---: |
| Functions counted, including conditional implementations | 3,514 | 3,649 |
| CCN above 15 | 158 | 125 |
| CCN above 30 | 39 | 25 |
| CCN above 50 | 10 | 0 |
| Maximum CCN | 111 | 50 |
| Sum of CCN points above 15 | 2,064 | 1,230 |

The last row sums `max(CCN - 15, 0)` for every function. It falls by
40.4%. Extracting helpers increases the total function count. Comparing
file, function and score for the entries above 15 shows 33 removals and
no additions. The largest remaining scores are 50 for
`IW44Image::Codec::decode_buckets`, 48 for `GStringRep::Unicode::create`
and 48 for `filter_ant` in `djvused`.

## Ten highest starting scores

| Source | Function | Before | After |
| --- | --- | ---: | ---: |
| [tiff2pdf.c](../../tools/tiff2pdf.c) | `t2p_read_tiff_data` | 111 | 10 |
| [ddjvuapi.cpp](../../libdjvu/ddjvuapi.cpp) | `ddjvu_document_print` | 101 | 3 |
| [ddjvu.cpp](../../tools/ddjvu.cpp) | `parse_option` | 98 | 15 |
| [DjVuFile.cpp](../../libdjvu/DjVuFile.cpp) | `DjVuFile::decode_chunk` | 79 | 15 |
| [GURL.cpp](../../libdjvu/GURL.cpp) | `GURL::expand_name` | 73 | 8 |
| tiff2pdf.c | `t2p_readwrite_pdf_image` | 65 | 11 |
| [c44.cpp](../../tools/c44.cpp) | `parse` | 63 | 11 |
| [JB2Image.cpp](../../libdjvu/JB2Image.cpp) | `JB2Dict::JB2Codec::code_record` for images | 61 | 15 |
| ddjvu.cpp | `render` | 55 | 14 |
| [djvumake.cpp](../../tools/djvumake.cpp) | `main` | 51 | 3 |

## Responsibilities and invariants

- **TIFF and PDF.** Directory selection, sample layout, color information,
  compression selection and strip processing have separate helpers.
  Raw strips, JPEG, old JPEG and decoded pixels retain their own paths.
  The caller owns the final image buffer and releases it on failure.
  `t2p_read_tiff_init` went from 41 to 9. A separate
  [PDF offset correction](#transfer-function-offsets) changes output for
  TIFF transfer functions.
- **C API.** Print options are processed in order. An invalid option
  reports its original spelling and prevents the job from starting. Pixel
  packing and row selection are independent of page geometry.
  `ddjvu_format_create` went from 32 to 11, the color and grayscale
  `fmt_convert_row` overloads from 22 and 23 to 14 and 15, and
  `ddjvu_page_render` from 16 to 14.
- **Page decoding.** A standalone PM44 or BM44 derives its dimensions and
  100 dpi default from the first wavelet chunk. A BG44 uses the page's
  INFO. Later chunks refine the existing image. INCL notifications happen
  after releasing the child lock. Saving writes each merged component
  once at its first occurrence or at the end if it had no original chunk.
  `add_djvu_data` went from 43 to 13, `decode` from 24 to 13,
  `process_incl_chunk` from 22 to 11 and `decode_ndir` from 20 to 15.
- **Paths.** Unix home expansion, Windows drive and network roots,
  component traversal, file authorities and escaping have separate
  implementations. URL cleanup leaves the query and fragment intact.
  `UTF8Filename` went from 30 to 14, `beautify_path` from 25 to 7 and
  `encode_reserved` from 16 to 10.
- **JB2.** An image record specifies how to encode a shape, whether to
  add it to the dictionary and whether it has a placement. A matched
  copy retains the legacy positioning mode. The dictionary overload of
  `code_record` is separate and remains at 24.
- **ddjvu.** Option groups share validation and argument consumption.
  Page selection, file lifetime, TIFF compression and PDF text handle
  distinct parts of rendering. `openfile` went from 27 to 8,
  `parse_pagespec` from 24 to 14, `closefile` from 23 to 11, `main`
  from 23 to 8, `select_tiff_compression` from 21 to 10 and
  `pdf_scalar` from 16 to 14.
- **c44 and djvumake.** Input loading is separate from target quality
  and chroma options. Page assembly defers a palette supplied before
  its mask and preserves the order of wavelet refinements. In c44,
  `main` went from 27 to 5 and `resolve_quality` from 16 to 13.
  In djvumake, `create_info_chunk` went from 35 to 8,
  `create_bg44_chunk` from 30 to 6 and `separate_page` from 16 to 12.

## Transfer function offsets

For a TIFF with tag 301, the converter wrote the five bytes of
`/GS1 ` into the page resources without adding them to the running
byte count. This shifted subsequent object offsets and `startxref`.
One baseline file pointed to 33748 instead of 33753. Counting the
existing write fixes the offsets without changing image samples.

The [converter regression](../../tests/master2/switch-tiff.py) generates
an 8-bit grayscale TIFF with 256 transfer entries. Before the fix,
`PdfReader(strict=True)` reported a broken cross-reference table.
The test now resolves the graphics state and its sampled function
and checks every grayscale pixel. It exempts this fixture from the old
byte comparison because the reference is known to have incorrect offsets.
The other TIFF cases keep their previous comparison rules.

## Reproduce the checks

Use the [analysis setup](analysis-tools.md) in each source tree with a
different empty output directory. Column two of `complexity.csv` is CCN.
Compare overloads by their signatures in column nine.

```sh
python3 tests/master2/analyze.py "$report" --only lizard
python3 tests/master2/analyze.py "$tidy" --only clang-tidy -j3
python3 tests/master2/analyze.py "$shell" --only shellcheck
```

Run `make check` in both the [full and minimal builds](cxx11.md).
The native checks include [the direct C print and pixel tests](../../tests/master2/print-options.c),
[page and path tests](../../tests/master2/page-operations.cpp) and
[executable comparisons](../../tests/master2/build-check.sh). The latter
check equivalent ddjvu options, conflicting sizes, c44 slice and chroma
settings, djvumake palette order and the three encoders' JB2 bytes.
Cross builds compile the tests and skip execution.

After installing both versions, set `old` and `new` to the respective
installation prefixes, `old_src` to the baseline tree and `build` to the
new configured build directory. Use matching codec search paths for
both builds. Run the first three commands with each profile, setting
`profile` to `full` or `small`. The remaining commands need the full build.

```sh
python3 tests/master2/cli-regression.py "$new" "$profile"
python3 tests/master2/switch-ddjvu.py "$new" "$profile" --baseline "$old"
python3 tests/master2/reading-order.py "$old" "$new"
python3 tests/master2/switch-tiff.py "$build" --baseline "$old_src"
bash tests/master2/compare.sh "$old" "$new" .
python3 tests/master2/pdf-native.py "$new" . --baseline "$old" --pdfium
```

The converter suite uses Pillow and pypdf. The all-page PDF comparison
uses Poppler and the optional PDFium checks use pypdfium2. For the
installed headers, symbols and client programs, see the
[API and ABI procedures](cxx11.md).

## Verification for this pass

The baseline and the candidate used GCC 14.2, C++11 and Linux x86-64.
The full build used the pinned JPEG, TIFF and zlib libraries. The small
build used a static library without JPEG, TIFF or XML tools.

| Check | Result |
| --- | --- |
| Native `make check`, full and small | 24 and 20 PASS lines before, 31 and 27 after adding tests |
| Installed smoke tests | 20 full and 16 small groups passed on both versions |
| Six documents | Identical rendered pixels and extracted text across 219 pages |
| Three PDF settings | 657 page comparisons with identical pixels and text |
| Three JB2 encoders | 87 byte-identical file pairs and lossless rasters per profile |
| Installed ABI on Linux | Same 2,864 dynamic and 2,867 distinct static definitions by name and type |
| C++ layout checks | 72 virtual tables and 262 class sizes and alignments matched in C++11 and C++17 |
| Client and header checks | Previously linked C11 and C++98 clients ran with each library, 38 header probes passed |
| Static analysis | No diagnostics in 80 clang-tidy translation units under the four configured rules, four scripts passed ShellCheck |

Additional one-off comparisons covered 42,407 Unix path and URL outputs,
104 PostScript option cases and 224 packed raster tiles. The PostScript
comparison ignored creation time and source line metadata. The TIFF
comparison covered 35 unchanged PDF outputs plus the corrected transfer
function case. Three old-JPEG samples were rejected by both builds.
They do not establish successful old-JPEG conversion.

LLVM-MinGW initially inlined both calls to `DjVuNavDir::create(const GURL &)`
and dropped its out-of-line export on all three targets.
[LegacyExports.cpp](../../libdjvu/LegacyExports.cpp) now retains a reference
to that overload in the existing LLVM-MinGW block. The repeated comparison
found identical DLL export names, 3,052 on x86, 3,053 on x64 and 3,055
on ARM64. All DjVuLibre imports from 17 tools and a C client resolved on
each target. x86 and x64 were built without optional image codecs. ARM64
used JPEG and TIFF. The Windows checks covered cross-compilation, linking
and PE inspection. Native Windows execution remains unverified.

## Second pass at 90b442b

The baseline is [90b442b](https://github.com/alcovaibe/DjVuLibre/commit/90b442b498ebf07d1ea7ca758e9ddfd25e2d11c4).
The same Lizard 1.26.2 invocation and source directories were used on
both trees. All 25 functions that started above 30 now score at most 15.
Comparing the multiset of file, function name and CCN for entries above
15 gives 25 removals and no additions. The remaining 100 functions have
scores from 16 to 30. The project still uses 15 as the review threshold.

| Measure | Before | After |
| --- | ---: | ---: |
| Functions counted | 3,649 | 3,747 |
| CCN above 15 | 125 | 100 |
| CCN above 30 | 25 | 0 |
| Maximum CCN | 50 | 30 |
| Sum of CCN points above 15 | 1,230 | 682 |

The helper functions are included in these counts. Splitting work across
functions reduced the sum of points above the threshold by 548 (44.6%).
This measure describes control flow within functions. It does not measure
runtime performance or dependencies between classes.

| Source | Function | Before | After |
| --- | --- | ---: | ---: |
| [IW44Image.cpp](../../libdjvu/IW44Image.cpp) | `IW44Image::Codec::decode_buckets` | 50 | 12 |
| [GUnicode.cpp](../../libdjvu/GUnicode.cpp) | `GStringRep::Unicode::create(const void *, unsigned int, EncodeType)` | 48 | 7 |
| [djvused.cpp](../../tools/djvused.cpp) | `filter_ant` | 48 | 14 |
| [tiff2pdf.c](../../tools/tiff2pdf.c) | `t2p_readwrite_pdf_image_tile` | 46 | 3 |
| [IW44EncodeCodec.cpp](../../libdjvu/IW44EncodeCodec.cpp) | `IW44Image::Codec::Encode::encode_buckets` | 45 | 10 |
| tiff2pdf.c | `tiff2pdf` | 45 | 7 |
| [MMRDecoder.cpp](../../libdjvu/MMRDecoder.cpp) | `MMRDecoder::scanruns` | 44 | 12 |
| [IFFByteStream.cpp](../../libdjvu/IFFByteStream.cpp) | `IFFByteStream::get_chunk` | 41 | 12 |
| IW44EncodeCodec.cpp | `filter_fv` | 38 | 15 |
| IW44Image.cpp | `filter_bv` | 37 | 14 |
| [DjVuMessage.cpp](../../libdjvu/DjVuMessage.cpp) | `DjVuMessage::GetProfilePaths` | 36 | 5 |
| [BSByteStream.cpp](../../libdjvu/BSByteStream.cpp) | `BSByteStream::Decode::decode` | 33 | 6 |
| [miniexp.cpp](../../libdjvu/miniexp.cpp) | `read_miniexp` | 33 | 15 |
| GUnicode.cpp | `checkmarks` | 33 | 7 |
| tiff2pdf.c | `t2p_compose_pdf_page` | 33 | 4 |
| [BSEncodeByteStream.cpp](../../libdjvu/BSEncodeByteStream.cpp) | `_BSort::quicksort3d` | 32 | 8 |
| [DjVuAnno.cpp](../../libdjvu/DjVuAnno.cpp) | `GLParser::get_token` | 32 | 15 |
| tiff2pdf.c | `t2p_process_ojpeg_tables` | 32 | 8 |
| [DjVmDir.cpp](../../libdjvu/DjVmDir.cpp) | `DjVmDir::decode` | 31 | 14 |
| [DjVuText.cpp](../../libdjvu/DjVuText.cpp) | `DjVuTXT::find_text_in_rect` | 31 | 8 |
| [JB2Image.cpp](../../libdjvu/JB2Image.cpp) | `JB2Dict::JB2Codec::CodeNum` | 31 | 14 |
| [ByteStream.cpp](../../libdjvu/ByteStream.cpp) | `ByteStream::create(int, const char *, bool)` | 31 | 7 |
| [djvups.cpp](../../tools/djvups.cpp) | `main` | 31 | 13 |
| [csepdjvu.cpp](../../tools/csepdjvu.cpp) | `Comments::parse_comment_line` | 31 | 8 |
| [djvutxt.cpp](../../tools/djvutxt.cpp) | `main` | 31 | 7 |

### Implementation and mandatory tests

Run `make check` in the full and small native builds. The new tests use
the built programs and libraries and require no additional Python packages.
Cross builds compile the test programs and skip execution.

* **IW44.** The private [shared kernels](../../libdjvu/IW44CodecHelpers.h)
  keep forward and inverse rounding, edge samples and scalar tails in
  sync. Both directions derive coding contexts from reconstructed
  coefficients in the same order. [codec-roundtrip.cpp](../../tests/master2/codec-roundtrip.cpp)
  checks progressive decoding, odd and small dimensions, and an independent
  19-byte grayscale reference produced at 90b442b. This catches matching
  encoder and decoder mistakes that a round trip alone could miss.
* **BZZ, JB2 and MMR.** The sort separates partitioning from stack management.
  The decoder keeps the move-to-front state and block reconstruction in
  distinct steps. JB2 retains adaptive context updates across numeric
  coding phases. MMR dispatches horizontal, pass and vertical operations
  separately. The same test checks a 32,771-byte BZZ input, JB2 shapes and
  coordinates, and all seven MMR vertical displacements.
* **Streams and documents.** [stream-structures.cpp](../../tests/master2/stream-structures.cpp)
  checks descriptor ownership and pipe fallback, nested IFF boundaries
  and odd padding, both versions of DIRM in bundled and indirect storage,
  and locale lookup with fallback. It also checks single and multi-line
  OCR with and without paragraph zones. Selection uses explicit line
  indices because testing two valid list positions for equality could
  collapse a multi-line selection into one line.
* **Unicode.** Detection of byte order and conversion of complete units
  are separate. The stream tests cover split inputs, byte orders and
  native units. The existing [XML restart tests](../../tests/master2/switch-unicode.cpp)
  now run as part of every native check.
* **Expressions and tools.** [cxx11.cpp](../../tests/master2/cxx11.cpp)
  exercises reader callbacks, dotted pairs, escaping and error handling.
  [check-tools.sh](../../tests/master2/check-tools.sh) builds a separated
  page with text, a link, a bookmark and a title. It checks annotation
  escapes, XMP removal, preserved metadata and OCR, XML when available,
  reversed page ranges, EPS and option errors.
* **TIFF.** The converter separates tile passthrough from recompression,
  page geometry from orientation, and old-JPEG tables from tile handling.
  [tiff-page.c](../../tests/master2/tiff-page.c) converts a 12 by 8 image in
  a 16 by 16 tile and checks the PDF options and cross-reference offsets.
  This check reports a skip when TIFF support is disabled.

### Second pass verification

Use the same commands and prefix variables as in the first pass, with
90b442b as the old tree. For each installed prefix, run these additional
checks from the source directory. Use the corresponding full build for
the last two commands.

```sh
python3 tests/master2/switch-mmr.py "$prefix"
for check in annotation-regression selection document-regression
do
    python3 "tests/master2/$check.py" "$prefix" .
done
python3 tests/master2/context-languages.py "$prefix" doc/lizard2002.djvu
python3 tests/master2/xml-regression.py "$prefix" . --build "$build"
```

| Check | Result |
| --- | --- |
| Linux x86-64, GCC 14.2, C++11, full and small | 31 and 27 PASS lines before, 45 and 40 after adding mandatory coverage |
| Installed smoke tests | 20 full and 16 small groups passed on both versions |
| Six documents and three PDF settings | Identical pixels and text across 219 DjVu pages and 657 PDF page comparisons |
| JB2 encoders | 87 byte-identical file pairs and matching rasters per profile |
| TIFF converter | 14 groups passed including tile orientation, planar input, JPEG passthrough and transfer functions |
| Linux API and ABI | 38 header probes, unchanged sets of 2,864 dynamic and 2,867 distinct static definitions, existing C11 and C++98 clients ran against both libraries |
| Layout reference from the C++11 migration | 72 virtual tables and 262 class sizes and alignments matched in C++11 and C++17 |
| Static analysis | No diagnostics from the configured clang-tidy rules across 80 translation units and the header checks, five scripts passed ShellCheck |

Additional one-off comparisons included 85 IW44 geometry and colour
combinations and three BZZ block sizes. The encoded bytes matched.
For TIFF, 48 PDF outputs matched the baseline with each of libtiff 4.7.0
and 4.7.2. The 96 synthetic old-JPEG table comparisons exercise the header
logic only. Successful end-to-end old-JPEG conversion remains unverified.

No installed API header changed. LLVM-MinGW inlined all remaining calls
to `ZPCodec::decoder(BitContext &)`. A typed reference in
[LegacyExports.cpp](../../libdjvu/LegacyExports.cpp) preserves the previous
DLL export. After relinking, the export names matched on x86 (3,052),
x64 (3,053) and ARM64 (3,055). All DjVuLibre imports from 17 tools and
a C client resolved on each target. These checks cover cross-compilation
and linking. Native Windows execution and MSVC were not tested.
