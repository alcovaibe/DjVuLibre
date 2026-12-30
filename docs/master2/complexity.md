# Function complexity after the C++11 migration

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
