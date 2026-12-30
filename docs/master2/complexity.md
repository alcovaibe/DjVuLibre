# Function complexity after the C++11 migration

The [fourth pass](#fourth-pass-at-6dcaf9e) brought every measured
function within the review threshold. The earlier sections retain the
measurements for their respective revisions.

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

## Third pass at 4333771

A fresh measurement of [4333771](https://github.com/alcovaibe/DjVuLibre/commit/4333771bbd6c913428e007e59593739ad2826121)
found 96 functions above CCN 15. The previous report of 100 predates
the intervening refactoring. Both sides of this comparison use Lizard
1.26.2, the same three directories and the same threshold.

| Measure | Before | After |
| --- | ---: | ---: |
| Functions counted | 3,848 | 3,957 |
| CCN above 15 | 96 | 46 |
| Maximum CCN | 30 | 20 |
| Selected functions above 15 | 50 | 0 |
| New functions above 15 | — | 0 |

### Selection and results

Run the [analysis commands](#reproduce-the-checks) on each revision.
For the table, filter the baseline CSV to column 2 greater than 15.
Sort by descending CCN, then by relative path (column 7) and numeric
start line (column 10). Take the first 50, including the first three
of seven tied at 20. The locations below refer to the baseline.
Match overloads by signature. The file-local XML helper
`make_child_layer` dropped top-level `const` on three by-value parameters.
The remaining 46 entries have identical paths, signatures and CCNs.

| Rank | Source and original line | Function | Before | After |
| ---: | --- | --- | ---: | ---: |
| 1 | `libdjvu/DataPool.cpp:1110` | `DataPool::get_data` | 30 | 11 |
| 2 | `libdjvu/GBitmap.cpp:636` | `GBitmap::blit` | 30 | 14 |
| 3 | `libdjvu/IW44EncodeCodec.cpp:1087` | `IW44Image::Codec::Encode::estimate_decibel` | 30 | 3 |
| 4 | `libdjvu/JB2Image.cpp:1353` | `JB2Dict::JB2Codec::code` | 30 | 14 |
| 5 | `libdjvu/XMLParser.cpp:638` | `make_child_layer` | 30 | 10 |
| 6 | `libdjvu/miniexp.cpp:1834` | `read_c_string` | 30 | 6 |
| 7 | `tools/cjb2.cpp:732` | `main` | 30 | 4 |
| 8 | `libdjvu/ddjvuapi.cpp:3417` | `subset_outline` | 29 | 10 |
| 9 | `tools/csepdjvu.cpp:1443` | `csepdjvu_page` | 29 | 14 |
| 10 | `tools/csepdjvu.cpp:1703` | `main` | 29 | 14 |
| 11 | `tools/tiff2pdf.c:1975` | `t2p_read_tiff_size` | 29 | 12 |
| 12 | `libdjvu/DjVuAnno.cpp:1170` | `DjVuANT::get_map_areas` | 28 | 5 |
| 13 | `libdjvu/GString.cpp:1911` | `GStringRep::UTF8toUCS4` | 28 | 12 |
| 14 | `libdjvu/IW44Image.cpp:689` | `IW44Image::Map::image` | 28 | 14 |
| 15 | `libdjvu/XMLTags.cpp:186` | `lt_XMLTags::init` | 28 | 14 |
| 16 | `tools/cpaldjvu.cpp:359` | `cpaldjvu` | 28 | 6 |
| 17 | `tools/djvused.cpp:272` | `ParsingByteStream::get_token` | 28 | 4 |
| 18 | `tools/tiff2pdf.c:3144` | `t2p_process_jpeg_strip` | 28 | 15 |
| 19 | `libdjvu/DjVmDir.cpp:443` | `DjVmDir::encode` | 27 | 15 |
| 20 | `libdjvu/DjVuMessageLite.cpp:253` | `check_body` | 27 | 11 |
| 21 | `libdjvu/IW44EncodeCodec.cpp:668` | `interpolate_mask` | 27 | 10 |
| 22 | `libdjvu/miniexp.cpp:1482` | `printer_t::print` | 27 | 11 |
| 23 | `tools/jb2tune.cpp:230` | `tune_jb2image` | 27 | 9 |
| 24 | `libdjvu/DjVmDoc.cpp:282` | `DjVmDoc::write` | 26 | 10 |
| 25 | `libdjvu/GContainer.cpp:170` | `GArrayBase::resize` | 26 | 12 |
| 26 | `libdjvu/IW44EncodeCodec.cpp:768` | `forward_mask` | 26 | 3 |
| 27 | `libdjvu/DjVuPalette.cpp:223` | `DjVuPalette::compute_palette` | 25 | 15 |
| 28 | `libdjvu/miniexp.cpp:1064` | `print_c_string` | 25 | 4 |
| 29 | `xmltools/djvutoxml.cpp:90` | `main` | 25 | 14 |
| 30 | `libdjvu/BSEncodeByteStream.cpp:806` | `BSByteStream::Encode::encode` | 24 | 14 |
| 31 | `libdjvu/DjVuDocEditor.cpp:2036` | `DjVuDocEditor::save_as` | 24 | 14 |
| 32 | `libdjvu/DjVuToPS.cpp:2067` | `append_page_range` | 24 | 3 |
| 33 | `libdjvu/GUnicode.cpp:276` | `GStringRep::Unicode::create` | 24 | 14 |
| 34 | `libdjvu/JB2Image.cpp:951` | `JB2Dict::JB2Codec::code_record` | 24 | 11 |
| 35 | `libdjvu/ddjvuapi.cpp:3312` | `ddjvu_savejob_s::parse_pagespec` | 24 | 1 |
| 36 | `tools/djvutxt.cpp:188` | `parse_pagespec` | 24 | 2 |
| 37 | `tools/jb2cmp/frames.cpp:194` | `donut_transform_pixel` | 24 | 2 |
| 38 | `libdjvu/JB2Image.cpp:1526` | `JB2Dict::LibRect::compute_bounding_box` | 23 | 15 |
| 39 | `tools/csepdjvu.cpp:764` | `CRLEImage::make_ccs_from_ccids` | 23 | 2 |
| 40 | `libdjvu/DataPool.cpp:522` | `DataPool::BlockList::add_range` | 22 | 9 |
| 41 | `libdjvu/DjVuImage.cpp:1217` | `do_bitmap` | 22 | 15 |
| 42 | `libdjvu/DjVuImage.cpp:1291` | `do_pixmap` | 22 | 15 |
| 43 | `libdjvu/GBitmap.cpp:561` | `GBitmap::blit` | 22 | 11 |
| 44 | `tools/cpaldjvu.cpp:575` | `main` | 22 | 2 |
| 45 | `tools/djvused.cpp:1643` | `construct_djvutxt_sub` | 22 | 12 |
| 46 | `tools/jb2cmp/frames.cpp:145` | `donut_connectivity_test` | 22 | 1 |
| 47 | `libdjvu/BSEncodeByteStream.cpp:283` | `_BSort::quicksort3r` | 21 | 9 |
| 48 | `libdjvu/DjVuDocEditor.cpp:611` | `DjVuDocEditor::insert_file` | 20 | 15 |
| 49 | `libdjvu/XMLParser.cpp:319` | `area_shape` | 20 | 14 |
| 50 | `libdjvu/ddjvuapi.cpp:1415` | `ddjvu_document_get_pageinfo_imp` | 20 | 6 |

### Design and regression coverage

* **Documents and streams.** The data pool splits missing intervals,
  merges adjacent runs and unregisters a waiting reader on every exit.
  The bundled writer uses the same header when measuring offsets and
  when writing the document. Directory flags still precede strings.
  The editor handles include aliases and indirect saves separately.
  [Document tests](../../tests/master2/lizard-documents.cpp) cover gaps,
  overlapping writes, nested pools, reserved names, titles and offsets.
* **Page selection and rendering.** [PageRange.h](../../libdjvu/PageRange.h)
  shares number parsing and ordered iteration across printing, saving and
  text extraction. Printing retains its own missing-endpoint rule.
  Save jobs clamp to page one and select by mask. The other callers
  preserve order and repetitions. Outline remapping retains headings
  with surviving children. Bitmap and pixmap rendering share reduction
  tests but retain their different scale choices. The [C test](../../tests/master2/print-options.c)
  checks that the original three-field page-info prefix leaves later
  fields untouched.
* **Codecs and containers.** The [codec checks](../../tests/master2/lizard-codecs.cpp)
  cover array growth, raw and compressed bitmap placement, palette
  splits, direct and refined JB2 shapes, masked IW44 and BZZ runs.
  JB2 always adds new shapes to the library, so the encoder no longer
  counts future uses to decide whether to add them. IW44 preserves the
  summation and partition order used to choose the stopping slice.
* **Text and XML.** [Text tests](../../tests/master2/lizard-text.cpp)
  exercise UTF-8 consumption, encoding aliases, MiniExp escapes, wrapping,
  malformed strings, XML messages and annotation shapes. The string
  reader releases its temporary buffer before reporting a malformed
  expression. XML layer construction retains child order and separators.
* **Command-line tools and TIFF.** [Executable checks](../../tests/master2/build-check.sh)
  cover encoder options, comma-separated inputs, OCR tokens, page ranges
  and XML layer selection. The [glyph test](../../tests/master2/switch-frames.cpp)
  checks all 19,683 three-level neighborhoods and an in-place glyph.
  [TIFF checks](../../tests/master2/tiff-page.c) exercise JPEG frame
  height, restart interval and marker placement when JPEG is available.

All five groups run through `make check` in applicable native builds.
The internal range parser is distributed with the sources. Installed
headers, compiler requirements and runtime dependencies stay unchanged.

### Results and compatibility

The [reproduction steps](#reproduce-the-checks) use the same threshold
and build profiles as the previous passes. The numbers below compare
the selected change with `4333771`.

| Check | Result |
| --- | --- |
| Linux x86-64, C++11, full and minimal | Both passed `make check` before and after the change. Installed builds passed 20 and 16 smoke groups respectively. |
| Rendering and text | Six documents, 219 pages. Pixels and extracted text matched. |
| JB2 encoding | 29 cases for each of three tools in both builds. Encoded files and lossless rasters matched. |
| TIFF and PDF | 14 TIFF groups and 657 PDF page comparisons passed. |
| Linux symbols | Identical names and types for 2,864 dynamic and 2,867 distinct static definitions. |
| Headers and layouts | 38 header probes passed. 72 vtables and 262 class sizes and alignments matched in both C++11 and C++17. |
| LLVM-MinGW | The DLL export lists matched for x86 (3,052), x64 (3,053) and ARM64 (3,055). Imports resolved for 17 tools and a C client on each target. Windows execution remains untested. |

In separate comparisons, the new document, codec and text tests were
compiled with the old headers and run with both libraries. An additional
harness enumerated the 19,608 strings of length zero through five over
`0`, `2`, `$`, `-`, comma, space and `x` for five pages. Acceptance and
page selection matched the earlier parsers. Printing handles the empty
selector in its caller. Other one-off checks matched 40 XML document
pairs, 200 IW44 encodes and 1,200 regional decodes, 100 JB2 cases,
2,400 raster operations and 48 BZZ streams.

Inlining affected two Windows exports and the GCC static archive during
development. [LegacyExports.cpp](../../libdjvu/LegacyExports.cpp) keeps
typed references to `DjVuInfo::create` and the reader list search on
LLVM-MinGW. [DataPool.cpp](../../libdjvu/DataPool.cpp) keeps both weak
`Incrementor` destructor variants in the GCC ELF archive without adding
exports to the shared library.

C11 and C++98 clients built with upstream 3.5.28, 3.5.29 and 3.5.30.1
ran with the new shared library. All 152 public C and 25 C++ MiniExp
definitions compared by the API 23 check matched. The 90 other upstream
definitions previously absent or different remain outside that guarantee.
See the [private cache client limits](cxx11.md#private-cache-clients).

The configured clang-tidy checks passed for 80 translation units and
the C++11 and C++17 header runs. ShellCheck passed for five scripts.
The [five CodeQL maintainability queries](../../tests/master2/quality.qls)
still reported the same 50 classes with many dependencies. The final
comparison showed changes for `DjVmDoc` (39 to 38), `DjVuANT` (37 to 27)
and `GMapImpl` (12 to 11). An intermediate build counted 12 for
`GMapImpl` and 32 for `DjVuPalette` instead of the final 11 and 31.
These counts are independent of Lizard's per-function CCN.

`make distcheck` passed. The gzip, bzip2 and xz source archives contained
the same 480 files, including all 457 tracked files.

## Fourth pass at 6dcaf9e

The starting point is [master2 at 6dcaf9e](https://github.com/alcovaibe/DjVuLibre/commit/6dcaf9ec8b8d7ffeb3555d1cb6ec5eb563fbcd43).
Lizard 1.26.2 scanned `libdjvu`, `tools` and `xmltools` in C++ mode
on both revisions. The threshold is strictly greater than 15. No files
or functions were excluded. All 46 original signatures are present and
all newly measured helpers are within the threshold.

| Measure | Before | After |
| --- | ---: | ---: |
| Functions counted | 3,957 | 3,998 |
| CCN above 15 | 46 | 0 |
| Maximum CCN | 20 | 15 |

### Rechecking the threshold

Use the [analysis setup](analysis-tools.md) with a fresh report directory.
The assertion also rejects an empty scan. Lizard is a separate developer
check and adds no dependency to the build.

```sh
python3 tests/master2/analyze.py "$report" --only lizard
python3 - "$report/summary.json" <<'CHECK'
import json, sys
with open(sys.argv[1]) as source:
    result = json.load(source)["lizard"]
if not result["functions"] or result["ccn_above_15"] or result["maximum_ccn"] > 15:
    raise SystemExit(result)
CHECK
```

### Function measurements

The table gives original source locations, in descending order of CCN.
Match rows of `complexity.csv` by relative path and full signature
(columns seven and nine). Column two gives the CCN and column ten gives
the start line. This distinguishes the editor overloads and the tool
entry points.

| Rank | Source and original line | Function | Before | After |
| ---: | --- | --- | ---: | ---: |
| 1 | `tools/cjb2.cpp:479` | `read_tiff_page` | 20 | 13 |
| 2 | `tools/djvused.cpp:2341` | `main` | 20 | 5 |
| 3 | `tools/tiff2pdf.c:150` | `getopt` | 20 | 15 |
| 4 | `tools/tiff2pdf.c:3672` | `t2p_write_pdf_info` | 20 | 3 |
| 5 | `libdjvu/ByteStream.cpp:602` | `ByteStream::Stdio::init` | 19 | 9 |
| 6 | `libdjvu/DjVuAnno.cpp:1320` | `DjVuANT::encode_raw` | 19 | 15 |
| 7 | `libdjvu/DjVuInfo.cpp:96` | `DjVuInfo::decode` | 19 | 13 |
| 8 | `libdjvu/DjVuMessageLite.cpp:352` | `substitute_fields` | 19 | 13 |
| 9 | `libdjvu/ddjvuapi.cpp:1239` | `ddjvu_document_get_fileinfo_imp` | 19 | 15 |
| 10 | `tools/csepdjvu.cpp:409` | `BufferByteStream::read_ps_string` | 19 | 9 |
| 11 | `tools/csepdjvu.cpp:592` | `CRLEImage::CRLEImage` | 19 | 7 |
| 12 | `tools/tiff2pdf.c:1526` | `t2p_can_join_jpeg_strips` | 19 | 14 |
| 13 | `libdjvu/DjVuImage.cpp:575` | `DjVuImage::is_legal_compound` | 18 | 14 |
| 14 | `libdjvu/GIFFManager.cpp:339` | `GIFFManager::add_chunk` | 18 | 14 |
| 15 | `libdjvu/IW44EncodeCodec.cpp:1301` | `encode_wavelet_chunk` | 18 | 13 |
| 16 | `tools/djvuserve.cpp:356` | `main` | 18 | 3 |
| 17 | `libdjvu/BSEncodeByteStream.cpp:662` | `_BSort::run` | 17 | 15 |
| 18 | `libdjvu/DjVuDocument.cpp:563` | `DjVuDocument::check_unnamed_files` | 17 | 15 |
| 19 | `libdjvu/DjVuImage.cpp:1581` | `DjVuImage::writeXMLPage` | 17 | 15 |
| 20 | `libdjvu/DjVuToPS.cpp:1610` | `write_level_one` | 17 | 13 |
| 21 | `libdjvu/GContainer.h:538` | `GArrayTemplate<TYPE>::sort` | 17 | 14 |
| 22 | `libdjvu/GPixmap.cpp:1581` | `GPixmap::stencil` | 17 | 8 |
| 23 | `libdjvu/IW44EncodeCodec.cpp:903` | `IW44Image::Codec::Encode::encode_prepare` | 17 | 8 |
| 24 | `libdjvu/ddjvuapi.cpp:923` | `ddjvu_document_s::want_pageinfo` | 17 | 9 |
| 25 | `libdjvu/miniexp.cpp:1982` | `read_symbol_or_number` | 17 | 4 |
| 26 | `tools/csepdjvu.cpp:530` | `CRLEImage::read_integer` | 17 | 8 |
| 27 | `tools/jb2-components.h:18` | `jb2::group_runs_by_ccid` | 17 | 7 |
| 28 | `tools/tiff2pdf.c:2114` | `t2p_read_tiff_size_tile` | 17 | 9 |
| 29 | `libdjvu/DjVmDir.cpp:656` | `DjVmDir::insert_file` | 16 | 14 |
| 30 | `libdjvu/DjVuDocEditor.cpp:529` | `DjVuDocEditor::insert_file` | 16 | 11 |
| 31 | `libdjvu/DjVuDocument.cpp:422` | `DjVuDocument::init_thread` | 16 | 15 |
| 32 | `libdjvu/DjVuDocument.cpp:1443` | `DjVuDocument::request_data` | 16 | 15 |
| 33 | `libdjvu/DjVuDumpHelper.cpp:288` | `display_chunks` | 16 | 9 |
| 34 | `libdjvu/DjVuToPS.cpp:1035` | `write_pattern_blits` | 16 | 11 |
| 35 | `libdjvu/DjVuToPS.cpp:1935` | `DjVuToPS::print_image` | 16 | 13 |
| 36 | `libdjvu/GMapAreas.cpp:475` | `GMapPoly::does_side_cross_rect` | 16 | 10 |
| 37 | `libdjvu/GPixmap.cpp:1161` | `GPixmap::downsample43` | 16 | 1 |
| 38 | `libdjvu/GPixmap.cpp:1251` | `GPixmap::upsample23` | 16 | 1 |
| 39 | `libdjvu/GScaler.cpp:594` | `GPixmapScaler::scale` | 16 | 10 |
| 40 | `libdjvu/GString.cpp:1046` | `GStringRep::substr` | 16 | 11 |
| 41 | `libdjvu/ddjvuapi.cpp:3975` | `anno_fgetc` | 16 | 14 |
| 42 | `tools/bzz.cpp:118` | `main` | 16 | 9 |
| 43 | `tools/csepdjvu.cpp:1191` | `Comments::textflush` | 16 | 10 |
| 44 | `tools/djvuextract.cpp:130` | `extract_chunk` | 16 | 8 |
| 45 | `tools/djvused.cpp:553` | `print_size` | 16 | 11 |
| 46 | `tools/tiff2pdf.c:5011` | `t2p_write_pdf` | 16 | 12 |

### Implementation and mandatory tests

Run `make check` in both [native build profiles](cxx11.md). The following
checks extend existing test targets. Cross builds compile them and skip
execution. The full profile also exercises TIFF, JPEG and XML support.

* **Directory and document handling.** Directory insertion now counts
  preceding pages during the search for the physical position. Legacy
  navigation, pending component pools and editor validation have distinct
  helpers. [Document checks](../../tests/master2/lizard-documents.cpp)
  insert pages around a dictionary, reopen a bundle and check component
  lengths and rejection of an unrelated URL.
* **C API and annotations.** Both directory formats use the same
  page-information trigger logic. File information still respects the
  caller's structure size. The [C client](../../tests/master2/print-options.c)
  checks a short prefix with sentinel pointers and reads a single-page
  file from memory. Its legacy annotation contains a raw tab, an unknown
  escape and an escaped quotation mark.
* **Streams, text and IFF.** The [IFF tests](../../tests/master2/iff-manager.cpp)
  cover borrowed streams, update modes, short INFO records, orientations,
  parent creation and nested dumps. [Text tests](../../tests/master2/lizard-text.cpp)
  cover bounded and relative byte ranges, adjacent MiniExp tokens, field
  substitutions, geometry and annotation alignment.
* **Images and codecs.** Both fixed-ratio scaling operations emit 3 by 3
  blocks. A partial input repeats the last valid row or column before
  filtering. The output is cropped after filtering. The [codec checks](../../tests/master2/lizard-codecs.cpp)
  compare full and partial results, exercise the general scaler and
  stencil and sort ranges with repeated keys and a negative lower bound.
  The array template keeps the 51-element insertion sort cutoff.
  The BZZ and IW44 changes separate sorting, coefficient selection and
  stopping decisions. PostScript pattern output uses one intersection
  test for the first and all subsequent shapes.
* **Tools.** The [executable checks](../../tests/master2/build-check.sh)
  cover R6 input, OCR coordinates and escapes, IW44 extraction and sizes,
  BZZ standard streams, CGI redirects and a download HEAD request. A
  bitonal TIFF round trip runs when the codec is available. The [TIFF
  test](../../tests/master2/tiff-page.c) checks grouped options, attached
  arguments, the copyright fallback, escaped metadata, an explicit
  subject override, strip markers and the PDF cross-reference offset.
  Tile and whole-image streams share the PDF object and length writer.
  Color resources are emitted before the image objects.

### Validation against 6dcaf9e

Repeat the [comparison commands](#reproduce-the-checks) with separate
installations. Both Linux x86-64 builds passed `make check` before and
after the changes. Installed smoke tests passed in both revisions
(20 groups with codecs, 16 in the minimal build).

| Comparison | Result |
| --- | --- |
| Six DjVu documents | Pixels and extracted text matched across 219 pages. |
| PDF and TIFF | 657 PDF page comparisons and 14 TIFF groups passed. The bundled option parser also passed the TIFF test with the system getopt and unistd headers disabled in a separate build. |
| JB2 | 87 pairs of encoded documents and lossless rasters matched in each profile. |
| PostScript | 55 outputs matched after removing creation timestamps. |
| One-off codec comparisons | 7,156 scaled regions, 332 array sorts, 200 IW44 encodes, 1,200 regional decodes, 100 JB2 cases, 2,400 raster operations and 48 BZZ streams matched. |
| Additional text checks | 40 serialized XML imports and the Unicode and MiniExp outputs matched. |
| Linux ABI | All 2,864 dynamic and 2,867 distinct static definitions matched by name and type. 72 vtables and 262 class sizes and alignments matched in C++11 and C++17. All 38 header probes passed. |
| Windows cross builds | Export sets matched on x86 (3,052), x64 (3,053) and ARM64 (3,055). DLL imports resolved for 17 tools and a C client per architecture. No native Windows execution was performed. |
| Local analysis | The configured clang-tidy rules produced no diagnostics for 80 translation units and the C++11 and C++17 header runs. ShellCheck passed for five scripts. |

The supported installed headers and C++11 build requirement are unchanged.
C11 and C++98 clients built with upstream 3.5.28, 3.5.29 and 3.5.30.1
ran with the new shared library. The API 23 comparison matched all 152 C
and 25 C++ MiniExp definitions. The previously documented 90 other
definitions and [private cache limitations](cxx11.md#private-cache-clients)
remain outside that guarantee. The sort check also ran with the original
3.5.30.1 headers in C++98 mode. The fork's internal `GContainer.h` already
uses `[[noreturn]]` and requires C++11 for a strict build.

The [five CodeQL maintainability queries](../../tests/master2/quality.qls)
reported the same 50 classes with many dependencies. The measured count
for `ddjvu_document_s` went from 39 to 35. `GMapImpl` went from 11 to 12,
within the variation observed in the previous pass. These class-level
results are independent of the per-function Lizard threshold.
