# Reducing class dependencies on master2

[Build and test guide](README.md) · [Baseline b25aab9](https://github.com/alcovaibe/DjVuLibre/commit/b25aab9ed968e8ac9dccfdf8668325ef21552a7c)

## Thirteenth pass after 76764cb

The starting point is [76764cb](https://github.com/alcovaibe/DjVuLibre/commit/76764cb92b7972179e2f4f3f310c2f634acb0ac3).
While the checks ran, [57d4fb7](https://github.com/alcovaibe/DjVuLibre/commit/57d4fb72be00e6b907020e2bf4d17a0b827c41a5)
added the Windows build matrix and distribution entries. It changed
neither library nor tool sources. The final build includes that commit.
The [same five queries](../../tests/master2/quality.qls) ran on both
Linux x86-64 builds with CodeQL CLI 2.27.7, C++ queries 1.10.2 and
GCC 14.2 in C++11 mode. All **25 findings remain open**. The rule
`cpp/architecture/classes-with-many-dependencies` reports a type above
ten source dependencies. The sum for the same 25 types fell from
**496 to 494**. The other 23 findings kept their previous counts. The query suite and threshold
are unchanged and no finding was suppressed.

| Type with 12 dependencies at the start | Before | After | Remaining connections |
| --- | ---: | ---: | --- |
| `DjVuANT` | 12 | 11 | Public map, list, text and stream types, factory and base |
| `GUTF8String` | 12 | 11 | String conversions, mapping and decoder state in the interface |
| `GIFFManager` | 12 | 12 | Array and stream overloads, chunk handles, names, factory and base |
| `lt_XMLParser` | 12 | 12 | Eleven in declarations and the concrete parser in the factory |
| `ddjvu_message_s` | 12 | 12 | Union itself and eleven named alternatives in the installed C header |

CodeQL counts a template and its specialization separately. For example,
the array overload alone mentions both `TArray<TYPE>` and `TArray<char>`.
Even a different implementation of the XML factory would still leave
eleven dependencies. Further work on these five types needs to account
for existing member pointers, inline callers, virtual functions and
direct access to data members.

### Reading annotations and text

* [DjVuAnno.cpp](../../libdjvu/DjVuAnno.cpp) decodes the top-level list
  in one pass instead of searching it separately for eight fields.
  The parser owns the nodes until the last background, zoom, mode and
  alignment records have been converted. A malformed final scalar resets
  that option. Each alignment axis has its own fallback. Links and
  metadata accumulate in order, and the first usable XMP string wins
  even if empty. Merge still parses the existing and incoming bytes
  separately. [Mixed records](../../tests/master2/lizard-text.cpp) test
  these choices and reuse the object for a fresh empty decode. The
  [legacy adapters](cxx11.md#legacy-annotation-calls) preserve ten
  previously exported methods on Linux x86-64. Other targets keep the
  original member declarations and can report a different count.
* [GString.cpp](../../libdjvu/GString.cpp) shares UTF-8 slicing,
  concatenation and formatting across value constructors and operators.
  Appending a byte no longer needs a temporary string representation.
  The abstract representation supplies decoder state by virtual dispatch.
  A partial character can exist even when the visible string is empty.
  [The Unicode test](../../tests/master2/switch-unicode.cpp) resumes
  UTF-16 after copying a partial string and releasing the owners.
  It also checks negative lengths, appending an aliased range, NUL,
  numeric conversion and UTF-16 and UTF-32 input.

### Preserving exposed types

* [GIFFManager.cpp](../../libdjvu/GIFFManager.cpp) now uses the first
  logical byte of a nonempty array for both file input and payload
  output. The old pointer conversion addressed index zero. The
  [regression](../../tests/master2/iff-manager.cpp) failed on the old
  library when writing bytes at indices 2 through 4. A separate read
  starting at index −2 also failed. Tests cover both directions, empty
  arrays, and resuming a caller-owned stream after a nested FORM.
* [XMLParser.cpp](../../libdjvu/XMLParser.cpp) separates OCR registration
  from handling a request. Each request copies the callback and its
  argument under one lock, then releases the lock before creating an
  image or calling user code. No image is created without a handler.
  Callers own the argument until outstanding calls finish. The
  [XML session test](../../tests/master2/xml-session.cpp) replaces the
  callback from a second thread during a request, verifies the next
  call uses the replacement, then disables OCR for two existing sessions.
* [ddjvuapi.cpp](../../libdjvu/ddjvuapi.cpp) shares one queue reader
  between peek and wait. Marking a job as released and removing its
  undelivered messages use the same monitor as publication. A borrowed
  message retains its text until pop, with all matching origin pointers
  cleared. The [C client](../../tests/master2/print-options.c) checks
  both forms of the message header and the order of pending messages
  for a different document in the same context.

### Verification against 76764cb

* Full and minimal builds passed `make check` before and after the
  changes, with 81 and 74 PASS lines respectively. Installed smoke
  tests passed 20 and 16 groups. The [build guide](README.md) lists
  the test commands. Run the XML regression with `--build` for the
  session test and the shared [ABI check](cxx11.md#legacy-annotation-calls)
  with `--layout` and the original C++98 sources for the old calls.
* The two installed headers, SONAME, 2,865 dynamic and 2,868 distinct
  static symbol names and types matched. C++11 and C++17 checks covered
  76 virtual tables, 285 original layouts and 16 storage layouts.
  Checks also covered 38 headers, 68 protected paths and 231 fields in
  23 types. A C++98 client called all ten annotation entry points using
  the original declarations and produced identical bytes.
* Additional local comparisons matched 60,480 combinations of annotation
  output options and 12,000 decode and merge operations. The output
  test and a 65,098-byte UTF-8 comparison each matched in eight
  combinations of C++11 or C++17, old or new headers, and old or new
  shared libraries.
  The five changed library objects retained their global symbol sets
  when compiled without namespaces.
* LLVM-MinGW cross-builds produced the DLL, 17 tools and a C client for
  x86, x64 and ARM64. Each resolved 281 imports. The export sets matched
  at 3,052, 3,053 and 3,052 names respectively. Field offsets and sizes
  matched on all three targets.
* Native [MSVC core builds](windows-build.md) passed for x86, x64
  and ARM64 in Debug and Release, both [before the library changes](https://github.com/alcovaibe/DjVuLibre/actions/runs/53042454869)
  and [at 2871c6d](https://github.com/alcovaibe/DjVuLibre/actions/runs/53044068179).
  Each ran the C11 reader and a lossless PBM round trip. Comparing
  `dumpbin /exports` reports by architecture and configuration gave
  identical names and ordinals for all six pairs, with 1,794 entries
  in each Debug DLL and 1,793 in each Release DLL. These native tests
  cover the core without optional JPEG and TIFF libraries.
* Clang-tidy passed for 80 production units, ten changed C and C++ units
  including tests, and C++11 and C++17 header probes. ShellCheck passed
  for five scripts. Lizard reported a maximum complexity of 15 across
  4,472 production functions.
* Automake `distcheck` passed. The gzip, bzip2 and xz archives had
  identical contents with 495 files each, including 472 tracked files.
* Both profiles passed with fatal UBSan diagnostics. Rendered pixels,
  extracted text and XML matched for 219 pages in six documents.
  CLI, document, annotation and XML regressions passed, with two
  optional codec checks skipped in the minimal profile. All 14
  [benchmark operations](#measuring-the-cost-of-each-operation)
  matched in result, allocation count and requested bytes.
* The upstream 3.5.30.1 comparison passed for 16 C layouts, 152 C
  definitions and 25 C++ MiniExp definitions. The same 90 historical
  differences outside that installed interface remain. See the
  [scope of the comparison](cxx11.md#limits-of-the-upstream-comparison).

## Twelfth pass after 8729e8a

The starting point is [8729e8a](https://github.com/alcovaibe/DjVuLibre/commit/8729e8a16f2b7fbf57b0a9bdd27fb356fe15ab25).
The Linux x86-64 build used GCC 14.2, C++11, CodeQL CLI 2.27.7 and
`codeql/cpp-queries` 1.10.2. Both runs used the same
[five queries](../../tests/master2/quality.qls). The reporting threshold
is still more than ten dependencies. No result was suppressed.

The findings fell from **27 to 25**. All results came from
`cpp/architecture/classes-with-many-dependencies`. The two resolved
locations each lost three dependencies. Across the same 27 types, the
sum fell from **518 to 512**. The remaining 25 accounted for 496
dependencies before and after the change. The final run showed no
increase in any of the original 27 types.

| Class | Before | After | Status |
| --- | ---: | ---: | --- |
| `DjVuTXT::Zone` | 11 | 8 | Below threshold |
| `IWPixmap::Encode` | 11 | 8 | Below threshold |
| `JB2Image` | 11 | 11 | Open, direct element access retained |
| `GMapPoly` | 11 | 11 | Open, virtual API and array layout retained |

### Zone records and pixmap input

The OCR reader and writer now share one rule for the origin of each
relative coordinate. A first child uses its parent's upper left corner.
A following line, paragraph or page starts relative to the preceding
sibling's lower left corner, with Y increasing downwards. Other siblings
use the preceding lower right corner, with Y increasing upwards. The
root uses absolute coordinates. The recursive codec borrows one
`ByteStream` throughout traversal. Failed reads clear the partial tree.
The zone model no longer handles stream ownership.

The [wire test](../../tests/master2/zone-io.cpp) starts from independently
specified TXTa bytes. It checks both sibling directions, parent links,
text offsets and exact output. It then truncates the last record and
reuses the same object for a complete read. A separate C++98 program
built against upstream 3.5.30.1 generated 1,024 trees of up to seven
levels. It compared each decoded tree with its input and compared
624,381 encoded bytes across the three libraries.

The IW44 factory takes ownership of an empty encoder before starting
the import. Each input description borrows the pixels and mask only
until import completes. The progressive session owns its wavelet maps
and keeps separate encoder and decoder channels. The
[IW44 tests](../../tests/master2/iw44-chunks.cpp) release a pixmap and
a padded mask before encoding, then compare the encoded signature and
rendered pixels. The existing mixed-session test still covers decoding
and encoding on one instance without an intervening close.

Three non-virtual methods have historical linker names. On Linux x86-64
with the namespaced Itanium ABI, two zone adapters and the pixmap input
adapter provide those names. Other targets keep compiler-generated member
functions forwarding to the same implementations. The counts above
apply to the measured Linux configuration. See the
[ABI checks](cxx11.md#legacy-zone-and-pixmap-calls) before changing any
adapter or enabling it for another target.

### Why two findings remain open

Both classes use ten types through inheritance and their existing
interfaces, plus one private storage type. Old callers access the arrays
directly through inline code. A pointer to a separately allocated object
would change those offsets. Removing the public methods or changing a
virtual signature would affect callers.

* [Polygons](../../tests/master2/lizard-text.cpp) keep their two
  in-place axes. The new test invokes an override through `GMapArea`
  and makes a qualified `GMapPoly::get_coords` call. It verifies
  coordinate order, append behavior, inline reads, bounds, mapping,
  inverse mapping and independence of a copy. A client built against
  upstream 3.5.30.1 also exercised both factory signatures.
* [JB2 images](../../tests/master2/codec-roundtrip.cpp) keep the
  contiguous blit list and direct pointers. Appending a blit or shape
  from the same array previously let growth invalidate the source
  before the copy. The append operation now copies a small blit before
  growth and retains a shape when the source belongs to the local array.
  The new regression failed on the old library at the first incorrect
  blit copy. It now appends 128 records of each kind, edits blits,
  renders a region, checks encoded positions and verifies reset.
  Callers must still reacquire pointers after an append.

### Verification against 8729e8a

* Native Linux `make check` printed 80 then 81 PASS lines for the full
  profile and 73 then 74 for the minimal one. The installed smoke
  suites passed 20 and 16 groups on both versions. Both updated profiles
  also passed with fatal UBSan diagnostics. The four targeted programs
  passed with ASan and UBSan together. That separate run disabled leak
  detection because the host cannot run LeakSanitizer. It provides no
  leak result.
* Both installed headers, SONAME, 2,865 dynamic and 2,868 unique static
  symbol names and types matched. The comparison covered 76 virtual
  tables, 285 original layouts, 16 private storage layouts, 231 fields
  in 23 types, 68 protected member paths and 38 header probes.
  `IWPixmap::Encode` is defined in a source file. A separate GCC dump
  confirmed its 112-byte size, 8-byte alignment and 18 virtual table
  entries in C++11 and C++17.
* C11 and C++98 clients from upstream 3.5.30.1 passed with the replacement
  library. The [90 historical C++ differences](cxx11.md#limits-of-the-upstream-comparison)
  from upstream did not change. The six sample files, 219 pages of
  rendered pixels, extracted text and XML matched the baseline.
  CLI, annotation, document and XML regressions passed. The minimal
  configuration skips two CLI tests requiring optional codecs.
* LLVM-MinGW built the library, 17 tools and a C client for x86, x64 and
  ARM64. The same 281 imports resolved on each. All export sets matched
  at 3,052, 3,053 and 3,052 respectively. The 231 field checks passed
  on all three targets. Native Windows and MSVC were not run.
  Separate GCC object comparisons also matched for the two codecs
  without namespaces and for the decoder-only text build.
* Clang-tidy checked 80 production units, seven changed C++ units
  including tests, and C++11 and C++17 header probes. ShellCheck covered
  five scripts. Lizard reported a maximum of 15 across 4,452 production
  functions. The [allocation benchmark](#measuring-the-cost-of-each-operation)
  matched the result, allocation count and requested bytes in all 14
  operations across three runs. This does not measure peak memory.
* Automake `distcheck` passed. The gzip, bzip2 and xz archives had
  identical contents with 493 files each, including 470 tracked files.

## Eleventh pass after eae819d

The [starting revision](https://github.com/alcovaibe/DjVuLibre/commit/eae819d89f0a60f4db2ce18c31baed5cb2ecee4e)
and the updated C++11 build have the same **27 findings**. CodeQL CLI
2.27.7 and the C++ query pack 1.10.2 ran the same
[five maintainability queries](../../tests/master2/quality.qls).
All results are for `cpp/architecture/classes-with-many-dependencies`.
No finding was suppressed and the threshold remains strictly above ten.

The total for those 27 types went from **528 to 518** (1.9%).
Three counts fell, 24 stayed the same and none increased. All 466
dependencies in declarations remain. The count contributed exclusively
by implementations fell from 62 to 52.

| Class | Before | After | In declarations after |
| --- | ---: | ---: | ---: |
| `DjVuANT` | 13 | 12 | 12 |
| `DjVmDir` | 23 | 16 | 14 |
| `DjVuDocEditor` | 40 | 38 | 29 |

### What changed and how to check it

The following programs run under `make check` in both native profiles.

* [Directory indexes](../../tests/master2/stream-structures.cpp) use
  separate load ID and save name lookups. The test deliberately exchanges
  the two keys of a page and a dictionary, edits names and titles, then
  deletes each component. The physical component order drives page
  positions, index updates and save names. The first offset determines
  storage mode. Encoding still rejects inconsistent later offsets.
  A separate comparison across sizes, flags and encoding options
  matched all 576 DIRM byte sequences.
* [Annotation tests](../../tests/master2/lizard-text.cpp) compare
  streamed output with raw ANTa across the 200 KiB copy boundary.
  The printer owns the temporary stream. The stream destination no
  longer needs a second full string. The emptiness check uses the same
  records without printing them. Merge parses existing records before
  reading new ones. XML parameters and ANTa share a bounded zoom lookup
  that checks the range before negation. The test also covers `INT_MIN`,
  named presets, numeric zoom, parameter order and exact XML bytes.
  A separate comparison of 60,480 combinations of zoom, mode, alignment,
  background and metadata matched all XML parameters, ANTa bytes and
  emptiness results. The old implementation was not run on `INT_MIN`.
* [Editor tests](../../tests/master2/field-groups.cpp) cover a fresh
  editor, a bundle and, on Unix, a single-page file. The editor keeps
  the original document alive through thumbnail import and lock release.
  The original URL serves the converted `FORM:DJVM` bytes in memory
  without rewriting the source.
* [IW44 mixed sessions](../../tests/master2/iw44-chunks.cpp) decode two
  chunks on an encoder, then compare re-encoding with and without an
  intermediate `close_codec()`. The bytes agree. Closing both codecs
  preserves the image maps. This case rules out simply reusing decoder
  storage for the encoder. `IWPixmap::Encode` still has all eleven
  dependencies in its declaration. See the [other types at eleven](#design-constraints).

Every remaining class already exceeds ten in its declaration. Moving
more code out of method bodies alone cannot bring any of them below
the reporting threshold. Changing those declarations needs a separate
review of layout, inline accessors, exported symbols and existing clients.

### Verification against eae819d

* The [MiniExp correction](sanitizers.md#miniexp-numeric-regressions)
  addresses the signed shift reported in the previous pass and an
  out-of-range conversion of large doubles. Recompile clients using
  the [updated inline functions](cxx11.md#miniexp-integer-compatibility).
* GCC 14.2 on Linux x86-64 reported 78 to 80 PASS lines in the full
  profile and 71 to 73 in the minimal one. Installed smoke tests passed
  20 and 16 groups respectively on both versions. The full static UBSan
  and minimal static ASan+UBSan checks used fatal diagnostics. The latter
  ran separately without leak detection because the LeakSanitizer probe
  failed on this host.
* All 2,865 dynamic and 2,868 unique static definitions retained their
  names and types. SONAME, 76 virtual tables, 285 original layouts and
  16 storage layouts matched. All 38 public header probes and the
  68 protected member paths in C++11 subclasses passed. C11
  and C++98 clients built with upstream 3.5.30.1 also ran against the
  updated library. The [90 pre-existing differences](cxx11.md#limits-of-the-upstream-comparison)
  from upstream in C++ definitions remain unchanged.
* The six example files retained their input hashes, PGM renders,
  extracted text and XML across 219 pages in both the ordinary build
  and a separate build with UBSan. The [allocation benchmark](#measuring-the-cost-of-each-operation)
  matched the result, allocation count and requested bytes for each
  of 14 operations across three runs. This does not measure peak memory.
  CLI, editor, document and annotation regression tests passed. The minimal CLI suite skips
  the two cases requiring optional codecs.
* LLVM-MinGW linked the DLL, 17 tools and a C client for x86, x64 and
  ARM64. All 281 imports resolved on each target. Export sets matched
  at 3,052, 3,053 and 3,052 respectively. Layout checks matched all
  231 fields in 23 types. Native Windows and MSVC were not run.
* Clang-tidy checked 80 production units, nine changed C or C++ units
  including tests, and C++11 and C++17 header probes. ShellCheck covered
  five scripts. Lizard measured 4,444 production functions with maximum
  complexity 15. Automake `distcheck` passed. The gzip, bzip2 and xz
  source archives had the same 492 files, including all 469 tracked files.

## Tenth pass after f6f71c3

The [starting revision](https://github.com/alcovaibe/DjVuLibre/commit/f6f71c3fc48aa5c75d7c7891c6ebbe6284525666)
and this revision both have **27 findings**. CodeQL CLI 2.27.7 and the
C++ query pack 1.10.2 reported the same locations for
`cpp/architecture/classes-with-many-dependencies`. The [five queries](../../tests/master2/quality.qls),
the threshold of more than ten dependencies and the sample documents
are unchanged. No finding was suppressed.

Seven counts decreased and 20 stayed the same. The sum fell from
**554 to 528** (4.7%). Of those dependencies, 466 were already present
in declarations on both revisions. The remainder fell from 88 to 62.
No class reached ten. Only classes with a change appear below.

| Class or union | Before | After | In declarations after |
| --- | ---: | ---: | ---: |
| `DjVuMessageLite` | 17 | 16 | 15 |
| `DjVuPalette` | 18 | 16 | 13 |
| `lt_XMLTags` | 22 | 21 | 20 |
| `DataPool` | 28 | 25 | 20 |
| `DjVuDocEditor` | 49 | 40 | 29 |
| `DjVuDocument` | 51 | 46 | 39 |
| `DjVuFile` | 54 | 49 | 37 |

The last column counts dependencies already present in declarations.
It includes base classes, members, parameter and return types, and
template specializations. See the [counting method](#counting-the-original-50-locations).
All 27 declarations still exceed ten. Moving implementation code alone
cannot clear these findings. The [four classes at eleven](#design-constraints)
still have the same layouts and signatures. A further redesign has to
account for callers of the exported methods and code compiled with the
original inline accessors.

### Changes and mandatory regression cases

All six programs below run in both native `make check` profiles.

* [Stream structures](../../tests/master2/stream-structures.cpp) checks
  a four-byte range starting at offset three, a nested two-byte view,
  zero-length views and a range ending past EOF. A stream, standard
  input and a detached file now use the same copy loop. Availability
  and length use offsets relative to the selected range. Only the file
  seek adds the absolute start. Detaching preserves just that range
  after the original file is deleted. Registration of a waiting reader
  covers exactly the wait, including exceptional exits.
* [Page operations](../../tests/master2/page-operations.cpp) checks
  notification order, XML page selection, layer flags and byte equality
  before and after decoding. The directory reader publishes the type
  and directory when each becomes usable, keeping the IFF cursor open
  across those notifications. A shared page writer chooses the fast
  INFO path or the ordinary image decoder. A single page goes directly
  to lookup without computing an exclusive upper bound of `page + 1`.
* [Document components](../../tests/master2/lizard-documents.cpp) checks
  repeated INCL references, first occurrence order, a missing navigation
  directory and a snapshot retained across unlinking. Include traversal
  uses the existing lock or a snapshot. Waiting and synchronous stopping
  retain a reference to the selected decoder after releasing the list
  lock. File and document URL construction uses the existing UTF-8
  overloads directly where the input is already a `GUTF8String`.
* [Editor tests](../../tests/master2/field-groups.cpp) import one valid
  book between two failures. Both errors must reach the caller and the
  valid pages must remain. The component cache uses the original ID
  through renames. Alias lookup reuses the map position. Thumbnail
  lookup follows page IDs and does not create missing entries.
* [Palette tests](../../tests/master2/codec-roundtrip.cpp) clear a
  reduced histogram and add normalized channel sums. The next palette
  must start with a fresh mask. The private color map now owns bin
  traversal and swaps in a reduced map only after a successful merge.
  The legacy color comparison and encoded representation are unchanged.
* [XML and catalogues](../../tests/master2/lizard-text.cpp) checks
  access by name and position, a borrowed list versus an independent
  copy, and missing keys with bounds checking enabled. A read-only
  child index shares the existing map. The message loader uses one
  FIFO. After an XML parse error the failing stream and its successor
  stay queued. Retrying the repaired stream loads both in order and
  preserves line breaks.

### Compatibility checks against f6f71c3

The original test suite printed 76 PASS lines in the full Linux build
and 69 in the minimal build. The updated suite printed 78 and 71.
Both revisions passed 20 and 16 installed smoke groups respectively.
The minimal static build omits JPEG, TIFF and XML tools. The CLI
suite skips its two codec cases there.

Compile the six updated programs once with the starting revision's
headers and shared library. Run each binary with both libraries.
`page-operations` and `field-groups` take `doc/lizard2002.djvu` as
their argument. The others take none. On the old library the file
window check failed and a request for page `INT_MAX` returned an empty
XML body instead of raising the usual out-of-range exception. All
six prelinked programs passed with the replacement.

An intermediate GCC build inlined the last call that emitted the weak
`GSetImpl<GUTF8String>::get` definition in the shared library.
[LegacyExports.cpp](../../libdjvu/LegacyExports.cpp) now explicitly
instantiates the same implementation for GCC on ELF. There is no
replacement entry point or change to the installed headers.

* Linux x86-64 on GCC 14.2 retained the SONAME, both installed headers,
  all 2,865 dynamic definitions and 2,868 distinct static definitions.
  The name and symbol type sets match exactly. C++11 and C++17 kept
  76 vtables, 285 original layouts and 16 storage layouts. Comparing
  with f6f71c3 directly, every one of the 303 previously observed
  class layouts matched. The one additional entry is the temporary
  `xml_tags_detail::ChildIndex` view. The [ABI test](../../tests/master2/abi-check.py)
  now compiles a standalone XML index client and requires the new
  view to have the size and alignment of a pointer. All 231 fields
  across 23 types, 68 protected paths and 38 header probes passed.
* The [upstream comparison](cxx11.md#moving-an-application-from-upstream)
  against 3.5.30.1 passed for 16 C layouts, 152 C definitions, 25 C++
  MiniExp definitions and prelinked C11 and C++98 clients. The same 90
  other definitions differ from upstream in both revisions. Private
  C++ clients still need matching headers when migrating from upstream.
* All six documents retained their input hashes, extracted text,
  128 × 128 PGM output and byte-identical XML across 219 pages.
  CLI, document, annotation and XML regressions passed. Local comparisons
  also matched 128 editor deletion batches and 138 palette runs with
  512 indices each. A local experiment replacing the green-channel
  assignment in `lcomp` with subtraction changed four encoded results.
  That change is outside this refactoring.
* A local range check used a 32-byte file, 35 starting positions and
  ten lengths, including a negative length and zero. For each nested
  offset it tested zero, half the remaining length and all remaining
  bytes. All 11,445 checks passed both before and after detaching.
  Each checked the outer and inner lengths, available bytes and payload.
* The [allocation benchmark](#measuring-the-cost-of-each-operation)
  matched the result, allocation count and requested bytes for each
  of 14 operations. It measures wrapped C++ allocations only. It
  does not measure peak memory. On one CPU, the palette case took
  56.3 versus 64.4 microseconds and the XML index took 99.0 versus
  99.7 microseconds (medians of three runs of eleven calls). In eleven
  paired exports of `djvulibre-book-ru.djvu`, median XML time went from
  127.5 to 117.2 ms with default options and from 22.1 to 21.6 ms
  without text and annotations. Short local runs vary with load.
* LLVM-MinGW linked the DLL, 17 tools and a C client for x86, x64 and
  ARM64. All 281 distinct imports resolved. Export sets matched with
  3,052, 3,053 and 3,052 definitions respectively. Layout checks matched
  all 231 fields on each target. Native Windows and MSVC were not run.
* Clang-tidy checked 80 production units, the 14 changed C++ units
  including tests, and C++11 and C++17 header clients. ShellCheck
  covered five scripts. Lizard measured 4,432 production functions
  with maximum complexity 15. Automake `distcheck` passed. The gzip,
  bzip2 and xz archives had identical contents, with 491 files each
  including all 468 tracked files.
* ASan and UBSan covered the minimal library and six updated programs.
  Five passed in strict mode. With recovery enabled for `lizard-text`,
  UBSan again reported a signed left shift of -3 in the unchanged
  `miniexp_number` inline function in `miniexp.h`. No ASan error was
  observed. Leak detection was disabled for these runs.

## Ninth pass after 19e08e1

The [baseline](https://github.com/alcovaibe/DjVuLibre/commit/19e08e1a95e5818786c937ac542553bd894645b8)
has 27 findings from the [five quality queries](../../tests/master2/quality.qls).
The reporting threshold is still greater than ten. The queries, input
documents and installed headers are unchanged.

Clean C++11 builds with CodeQL CLI 2.27.7 and the C++ query pack
1.10.2 reported **27 before and 27 after**. They are the same locations
for `cpp/architecture/classes-with-many-dependencies`. Three decreased
and 24 held steady. The sum fell from **560 to 554** (1.1%). No location
crossed the threshold. Neither `JB2Dict` nor its local shape storage
exceeds ten. See [how to run the queries](#reproducing-the-third-pass)
and [how to count dependencies](#counting-the-original-50-locations).

| Class or union | Before | After | In declarations after |
| --- | ---: | ---: | ---: |
| `DjVmDir` | 26 | 23 | 14 |
| `JB2Dict::JB2Codec` | 30 | 28 | 26 |
| `DjVuDocEditor` | 50 | 49 | 29 |

### Design constraints

All four classes at eleven already have eleven dependencies in their
declarations. The [previous breakdown](#what-the-metric-counts) explains
the types. A lower count would need a separate compatibility plan for
the virtual coordinate API and inline arrays of `GMapPoly`, direct blit
access in `JB2Image`, the exported stream methods and child list of
`DjVuTXT::Zone`, or the typed channel pointers and exported initializer
of `IWPixmap::Encode`. The two classes named `Encode` in the IW44 path
serve different purposes. The pixmap encoder owns the channel encoders.
The code keeps their original types, object sizes and ownership.

### Mandatory tests and behavior changes

The following six programs run under `make check` in both Linux build
profiles. To reproduce the before/after comparison, compile the current
test sources with the earlier build's config.h, internal headers and
shared library. Run each executable first with that library and then
with the replacement selected through `LD_LIBRARY_PATH`.

* [Directories](../../tests/master2/stream-structures.cpp) exercise
  DIRM versions 0 and 1, fields split across reads, missing terminators,
  missing IDs, duplicate entries and reuse. The reader keeps a 4 KiB
  window and a reusable string for a field that crosses a refill. A
  single long field can still require proportional memory. IDs and
  names keep their original bytes. Titles use the existing text codec.
  Optional trailing strings can be absent, while a new record still
  needs an ID. Reading consumes trailing padding. Failure clears both
  records and indexes so a retry starts empty. Logical and physical
  positions agree in page-only directories. Mixed directories still
  count intervening components. Deletion searches the local index from
  the end so another directory's numbering of a shared file has no effect.
* [Batch deletion](../../tests/master2/lizard-documents.cpp) resolves
  selected page IDs before editing. A flat graph of pages including
  only leaves needs one reverse reference map per batch. If a page
  is itself included or an include has children, rebuild the map after
  each deletion. Tests cover duplicates, out-of-range and unsorted
  requests, cross-page links, and both policies for removing shared
  annotations when the final parent disappears. A page or shared
  annotation renamed through the editor could trigger a crash on
  removal. Resolve document URLs by load ID first, then by save name
  for a renamed cached file. Unknown components now raise an exception
  when building the reference map. Read each root from the page index
  and mark visits by stable ID. A cached page can take another page's
  ID as its new save name without taking over that page's references.
* [OCR and annotations](../../tests/master2/annotation-io.cpp) check
  the parent links of copied zones after the source goes away. Keep
  the copy constructor, then rebind every link inside the copy made
  by `DjVuTXT::copy()` or `DjVuText::copy()`. Direct C++ value copies
  and assignments still copy the original pointers. A
  trial that constructed the tree from scratch lost the copy constructor
  export on all three LLVM-MinGW targets. Normalization measures the
  text and emits it in two passes, preserving byte offsets, separators
  and the legacy negative length. XML uses bounded tag buffers and
  widens the vertical coordinate calculation before subtraction. An
  800-byte metadata value also exercises first allocation and subsequent
  growth in both the MiniExp reader and printer. UBSan reported two
  null sources for zero-length copies in the old code. Both paths now
  copy only when the old buffer holds data.
* [Polygon tests](../../tests/master2/lizard-text.cpp) check empty and
  incrementally constructed paths, cached bounds and large coordinates.
  Append publishes the point count once both axes have grown. In-place
  compaction preserves rotation at the closing seam. Intersection and
  parallelism tests compare the signs and unsigned 64-bit magnitudes
  of products of 32-bit coordinate differences. The ray test no longer
  constructs a distant endpoint. The exclusive upper bound saturates
  at `INT_MAX`. This does not extend the coordinate range of scaling
  or other transforms.
* [JB2 round trips](../../tests/master2/codec-roundtrip.cpp) cover
  dictionary reuse, inherited shapes and glyph refinement. Reset clears
  local shapes and their cached ink bounds together. A common helper
  emits the shared header sequence for dictionaries and pages. Only
  explicitly shared reference bitmaps need a private copy. Finish that
  copy before locking the target and keep the lock through the last row.
* [IW44 chunks](../../tests/master2/iw44-chunks.cpp) exercise decoder
  reuse across color and grayscale sessions and recovery after a failed
  first chunk. Closing a codec retains the image for rendering. Starting
  a new session retires all previous planes before allocating replacements.
  Temporary owners publish maps and codecs only after decoding the first
  payload. Failure leaves an empty decoder ready for a retry. The old
  image is gone. Later chunks still update the active session in place.

Five updated clients failed on the first baseline run. They exposed partial DIRM
state, stale OCR parents, stale JB2 ink bounds, retained chroma maps and
a wrong parallelism result. Ordinary batch deletion passed on both
versions. Adding the rename cases exposed a sixth failure on the baseline.
The separate [allocation test](../../tests/master2/iw44-retry.cpp)
uses the [static build procedure](#repeating-the-checks). In 100 color
sessions the earlier decoder left 396 allocations outstanding. The new
decoder left zero. Grayscale stayed at zero. The test injects failures
at four grayscale and ten color allocation sites and checks empty state
and successful retries. It also checks each of the three encoder planes.

### Time and allocation measurements

Use this revision's [benchmark](../../tests/master2/architecture-cost.cpp)
for both builds and follow the [linker instructions](#measuring-the-cost-of-each-operation).
Each result is the median of three runs of eleven calls on one Linux
x86-64 CPU, reversing the run order for the middle pair. Setup and the
first warm-up are outside each timed interval. All 14 result values
matched. The counts measure calls to the wrapped C++ allocation operators
and cumulative requested bytes per operation. They exclude other
allocators and do not measure peak resident memory.

| Operation | Before (µs) | After (µs) | Calls before → after | Bytes before → after |
| --- | ---: | ---: | ---: | ---: |
| Look up 3,072 page positions | 24,832.6 | 51.3 | 0 → 0 | 0 → 0 |
| Decode DIRM for 4,096 records | 12,505.5 | 13,606.9 | 41,009 → 40,993 | 6,110,530 → 3,916,082 |
| Write XML for 3,200 words | 53,261.8 | 6,179.2 | 425,121 → 19,601 | 112,347,406 → 1,260,868 |
| Normalize 3,200 words | 4,174.2 | 61.8 | 25,918 → 2 | 21,328,894 → 6,505 |
| Simplify a 4,100-point path | 18,058.2 | 23.7 | 0 → 0 | 0 → 0 |

The DIRM case with 80-byte titles requested 36% fewer bytes but ran
8.8% slower in this sample. GNU `size` reported a text section increase
from 1,719,238 to 1,734,037 bytes for the Linux shared library. These
short synthetic runs do not establish whole-document throughput.

### Compatibility and verification after 19e08e1

* GCC 14.2 on Linux x86-64 produced 76 full and 69 minimal PASS lines
  on both revisions. Installed smoke tests passed 20 and 16 groups.
  The minimal static build omits JPEG, TIFF and XML tools. The CLI
  suite skipped two codec cases there. The document, annotation and
  XML regressions passed. The six programs compiled with the earlier
  headers and linked to the earlier library passed with the replacement.
* Six sample documents covering 219 pages matched in extracted text,
  PGM output at 128 × 128 and XML. Input checksums stayed unchanged.
  Additional local comparisons checked 700 progressive IW44 streams
  and 2,800 reconstructions, 256 JB2 pages, 40,000 selections, 2,000
  OCR XML trees, 2,000 normalizations, 195,300 vertex sequences, 20,000
  polygon cases and 128 deletion batches.
* Linux retained the SONAME, both installed headers and every previous
  definition. There were 2,864 dynamic and 2,867 distinct static
  definitions before, and 2,865 and 2,868 afterwards. The only addition
  to each set was the weak template instantiation
  `GMapImpl<GUTF8String, void*>::get_or_create`. C++11 and C++17 probes
  matched 76 virtual tables, 285 original class layouts and 16 storage
  layouts. The [field check](../../tests/master2/field-layout.py) now
  covers 231 fields in 23 types, including 21 extra fields for OCR and
  IW44. The 68 protected paths and 38 header probes passed.
* The [upstream API 23 comparison](cxx11.md#moving-an-application-from-upstream)
  against 3.5.30.1 passed for 16 C layouts, 152 C and 25 C++ MiniExp
  definitions and prelinked C11 and C++98 clients. The same 90 other
  upstream definitions remain absent or changed in both revisions.
  Private C++ clients still need matching headers and a rebuild.
* LLVM-MinGW linked the DLL, 17 tools and one client per architecture
  with XML tools and without JPEG or TIFF. The 281 distinct imports
  resolved. Export sets matched on x86 (3,052), x64 (3,053) and ARM64
  (3,052). All 231 fields matched on each. Cross-builds still emit
  inline DLL import warnings and the existing MiniExp TLS diagnostic.
  Native Windows execution and MSVC remain unverified.
* Clang-tidy checked 80 production units, 15 changed C++ units including
  tests, and header clients in C++11 and C++17. ShellCheck covered five
  scripts. Lizard measured 4,400 functions with a maximum complexity of
  15. Automake `distcheck` passed. The gzip, bzip2 and xz archives had
  identical payloads containing 491 files including all 468 tracked files.
* ASan and UBSan covered the entire minimal library and six clients.
  Five passed in strict mode. The sixth, `lizard-text`, still reports
  a signed left shift of -3 in the installed `miniexp_number` inline
  function. A standalone C++11 UBSan check reproduced the same diagnostic
  with both headers. The installed headers remain byte-identical.
  With UBSan recovery enabled all six completed with that single report
  and no ASan errors. LeakSanitizer could not suspend threads on this
  host. The IW44 allocation test covers only its own sessions.

## Eighth pass after 2812364

The [starting point](https://github.com/alcovaibe/DjVuLibre/commit/2812364a1b398bdf6ca60cd073802fa0e2dbdce3)
has **27** findings. The [same five queries](../../tests/master2/quality.qls)
still report those **27** locations, all for `cpp/architecture/classes-with-many-dependencies`.
Eleven counts decreased, sixteen stayed the same and none increased.
The sum over these 27 locations fell from **585 to 560** (4.3%). The
previous total of 613 also included three classes already below the
reporting threshold. The threshold remains greater than ten, with no
exclusions or suppressions.

### What the metric counts

| Class or union | Before | After | In declarations after |
| --- | ---: | ---: | ---: |
| `JB2Image` | 12 | 11 | 11 |
| `lt_XMLParser` | 13 | 12 | 11 |
| `DjVuANT` | 14 | 13 | 12 |
| `IW44Image` | 17 | 16 | 14 |
| `DjVuMessageLite` | 18 | 17 | 15 |
| `DjVuPalette` | 20 | 18 | 13 |
| `lt_XMLTags` | 27 | 22 | 20 |
| `DjVmDoc` | 26 | 23 | 21 |
| `DataPool` | 29 | 28 | 20 |
| `JB2Dict::JB2Codec` | 31 | 30 | 26 |
| `DjVuDocument` | 59 | 51 | 39 |
| `DjVuTXT::Zone` | 11 | 11 | 11 |
| `GMapPoly` | 11 | 11 | 11 |
| `IWPixmap::Encode` | 11 | 11 | 11 |
| `GIFFManager` | 12 | 12 | 12 |
| `GUTF8String` | 12 | 12 | 11 |
| `ddjvu_message_s` | 12 | 12 | 12 |
| `DjVuErrorList` | 13 | 13 | 13 |
| `DjVuTXT` | 13 | 13 | 12 |
| `DjVuPort` | 14 | 14 | 14 |
| `DjVuToPS` | 17 | 17 | 17 |
| `GBitmap` | 17 | 17 | 15 |
| `DjVuPortcaster` | 18 | 18 | 17 |
| `DjVmDir` | 26 | 26 | 14 |
| `DjVuImage` | 28 | 28 | 28 |
| `DjVuDocEditor` | 50 | 50 | 29 |
| `DjVuFile` | 54 | 54 | 37 |

Every remaining class already has more than ten dependencies in its
declaration. The four at eleven illustrate different constraints.

* `DjVuTXT::Zone` exposes its child list and selection types. The
  private stream functions still have exported symbols.
* `GMapPoly` has a virtual coordinate enumerator, public factories and
  two in-place arrays. Replacing the arrays with pointers changes the
  object layout.
* `IWPixmap::Encode` uses a different type, `IW44Image::Codec::Encode`,
  for each channel encoder. Its mask initialization symbol is also
  present in the shared library.
* `JB2Image` exposes both full and regional rendering and direct blit
  access. Its blit list occupies the original storage.

The [declaration breakdown](#counting-the-original-50-locations) also
counts template specializations. When both complete and incomplete
types appear across translation units, the extractor can report two
entries for one spelling. Fourteen of the 25 reductions came from
resolving such entries. In particular `lt_XMLParser` benefits from the
available image definition without a change to its parser implementation.
The other eleven came from method bodies. These numbers measure source
coupling. They do not predict memory use or runtime.

### Implementation and regressions

* [Standalone includes](../../tests/master2/abi-check.py) exercise
  bitmap handles in JB2 and IW44, stream access in data pools and
  message loading, map areas in annotations, and the directory,
  navigation, image and stream types used by the document interfaces.
  All seven examples failed on the old headers. Compile each with just
  its entry header in C++11 and C++17 using `abi-check.py --layout`.
  The additional includes can increase compile-time work. The installed
  C headers, public signatures, class fields and virtual slots stay intact.
* [Document requests](../../tests/master2/lizard-documents.cpp) use
  one queue lookup under the original lock, including the second check
  when inserting after a source lookup. Stored TH44 extraction, image
  decoding and queue removal have separate responsibilities. Keep a
  reference to the image until the lock on its flags has been released.
  The test queues a duplicate and two consecutive completions behind a
  pending request, checks pool identity and bytes, and then drains the queue.
* [Directory tests](../../tests/master2/stream-structures.cpp) cover
  interleaved pages and dictionaries, insertion in the middle, appending
  beyond the end, deletion and a DIRM round trip. A normal append takes
  its page number from the existing page index, avoiding a walk over
  all previous components. A positional insert still counts preceding
  pages. Rebuilding the indexes preserves the order of duplicate errors.
* [Text selection](../../tests/master2/annotation-io.cpp) visits nodes
  directly. The tree owns each child by value, so only entries supplied
  before the call need a duplicate check. An initially empty list takes
  linear time. A nonempty list still costs up to one scan of its original
  entries per match. Ties, existing duplicates, padding and the reversed
  final line of a multiline selection retain their previous semantics.
* [Geometry and XML](../../tests/master2/lizard-text.cpp) check signed
  coordinates, growth across many vertices, a subclass with a custom
  coordinate list, mixed content, processing instructions, snapshot
  ownership and repeated keys. ANTa and XML share a growing decimal
  buffer. XML still calls the virtual enumerator once. Tag parsing borrows
  the current token only while it is alive. Internal lookup borrows
  child lists and converts both search keys once per traversal.
* [Palette tests](../../tests/master2/codec-roundtrip.cpp) cover ties,
  duplicate colors and failure during replacement. The histogram allocates
  exactly one sample per bin. Nearest-color search stops at the first
  exact match. Decode validates both replacement arrays before committing.
* [IW44 tests](../../tests/master2/iw44-chunks.cpp) include empty color
  images and ten baseline signatures across a 32-pixel block boundary,
  with and without a mask. Gray and color samples go directly into the
  padded transform buffer. An empty plane skips the filters and a padded
  plane must fit their signed offsets. Shared four-tap interpolation and
  lifting helpers multiply signed sums by nine. The old left shifts on
  negative values were undefined under C++11. Color reconstruction also
  uses multiplication. The transform scale and rounding constants stay
  the same.

All six C++ regression programs above run in `make check` for both
native profiles. The seven independent header clients run separately
as part of the ABI comparison.

### Measuring the cost of each operation

Build the [optional benchmark](../../tests/master2/architecture-cost.cpp)
with each minimal static library on Linux x86-64. Set `client` to this
revision's benchmark source for **both** builds. Set `src` to that build's
source tree, `build` to its configured directory and `prefix` to its
installation. GNU ld wraps the scalar and array forms of `operator new`
in the linked objects. No additional library is required.

```sh
g++ -DHAVE_CONFIG_H -I"$build" -I"$src/libdjvu" -std=c++11 -O3 -DNDEBUG \
  "$client" "$prefix/lib/libdjvulibre.a" -Wl,--wrap=_Znwm -Wl,--wrap=_Znam \
  -lm -pthread -o "$build/architecture-cost"
"$build/architecture-cost"
```

One untimed warm-up precedes eleven timed calls. The program checks
result stability and reports median elapsed microseconds and mean
allocation counts and requested bytes per call. The byte counts include
repeated allocations and exclude other allocation mechanisms. They
cannot be used as peak RSS. Timings depend on the host. There is no
timing threshold in the test suite.

The Linux x86-64 comparison used one CPU core after the builds finished.
The table reports the median of three runs per binary, reversing their
execution order between pairs. Allocation counts were stable across
all runs. Times are indicative for these synthetic inputs only.

| Operation | Before (µs) | After (µs) | Calls before → after | Bytes before → after |
| --- | ---: | ---: | ---: | ---: |
| Append 4,096 components (3,072 pages) | 50,376.7 | 2,165.2 | 12,320 → 12,320 | 884,944 → 884,944 |
| Collect 3,200 words | 15,913.6 | 55.4 | 3,200 → 3,200 | 76,800 → 76,800 |
| Select words on 80 lines | 184.9 | 58.4 | 6,521 → 3,161 | 156,504 → 75,864 |
| Select rectangles on 80 lines | 77.9 | 71.2 | 3,282 → 3,163 | 107,194 → 104,338 |
| ANTa for 4,096 vertices | 5,884.5 | 94.3 | 20,547 → 81 | 189,307,299 → 268,945 |
| XML for 4,096 vertices | 15,554.0 | 419.7 | 65,560 → 8,233 | 412,662,860 → 801,613 |
| Reduce 16,384 bins to one color | 210.4 | 57.4 | 15 → 3 | 262,228 → 131,124 |
| Index 2,000 children in 100 groups | 538.5 | 174.1 | 4,322 → 126 | 60,820 → 3,976 |
| IW44 full chroma, 2,048 × 1,536 | 76,616.5 | 72,735.6 | 2,963 → 2,962 | 46,427,200 → 43,281,472 |

The IW44 allocation difference is exactly one byte per source pixel
(3 MiB here). The encoder still needs the transform and coefficient
storage. There is a code size trade-off. GNU `size` reported a text
increase from 1,709,794 to 1,719,334 bytes for the Linux shared library.

These results do not establish an overall speedup. In particular,
the first benchmark during parallel builds gave unstable IW44 times
(105 to 268 ms for the candidate). The single-core repeat above gave
72 to 73 ms. In a separate end-to-end export of `djvulibre-book-ru.djvu`,
five pairs gave medians of 414 and 484 ms, while 21 alternating pairs
gave 432 and 418 ms. The XML was identical. Treat the whole-book timing
difference as inconclusive.

### Verification scope

The [quality run](#counting-the-original-50-locations) used clean full
builds, GCC 14.2, C++11, system JPEG 2.1.5 and TIFF 4.7.0, CodeQL CLI
2.27.7 and C++ queries 1.10.2. The minimal profile disables shared
libraries, JPEG, TIFF and XML tools. The quality suite is independent
of a security audit.

* Linux x86-64 produced 76 full and 69 minimal PASS lines in each
  revision. The installed smoke suites passed 20 and 16 groups. All six
  changed test clients passed with the baseline headers and library
  and with the candidate. Binaries linked against 2812364 also ran with
  the new shared library. CLI, document, annotation and XML regressions
  passed, with two codec-dependent CLI skips in the minimal build.
* All 219 pages in six sample documents matched in the strict pixel
  and text comparison (PGM at 128 × 128) and in XML. Input checksums
  remained unchanged. Additional local comparisons covered 40,000
  selections, 138 palette runs and 700 progressive IW44 streams. The
  RGB channel converters agreed for all 16,777,216 input colors.
* On the original IW44 translation units the new chunk test reproduced
  17 negative left shifts and two invalid pointer computations under
  UBSan. The six regression programs passed with AddressSanitizer and
  UBSan on the eight edited implementation units and test clients,
  linked with the remaining uninstrumented minimal objects. LeakSanitizer
  could not suspend threads on this host. Leak detection was disabled
  for these runs and remains unverified.
* Both installed headers, SONAME, 2,864 dynamic and 2,867 distinct
  static definitions are identical to the baseline on Linux. GCC matched
  76 virtual tables and 285 original class layouts against the C++98
  snapshot. C++11 and C++17 agree on the 16 added storage records.
  Including the navigation header on both sides accounts for the two
  additional virtual tables. Field probes checked 210 fields in 18 types
  and 68 protected paths. The public header matrix passed 38 probes.
* In the separate [API 23 comparison](cxx11.md#moving-an-application-from-upstream)
  against upstream 3.5.30.1, the 16 installed C layouts, 152 C and 25
  C++ MiniExp definitions matched. Both revisions ran the upstream C11
  and C++98 clients without relinking. The 90 other upstream definitions
  absent or changed in 2812364 remain the same. Applications using private
  C++ internals should continue to rebuild against matching headers.
* LLVM-MinGW builds linked a DLL, 17 tools and one C client per target.
  Export names matched on x86 (3,052), x64 (3,053) and ARM64 (3,052),
  with 281 distinct imports resolved on each. Layout probes agreed on
  all 210 fields. These builds used XML tools without JPEG or TIFF.
  The larger include set repeats existing Clang diagnostics for
  inline DLL imports. Each cross-build emitted 5,209 ignored-attribute
  diagnostics, up from 5,104, covering the same 167 method names.
  Native Windows execution and MSVC remain unverified.
* Clang-tidy covered 80 production units, the changed C++ sources
  including tests, and C++11 and C++17 header checks. ShellCheck
  covered five scripts. Lizard reported no production function above 15.
* Automake `distcheck` passed. The gzip, bzip2 and xz archives had
  identical payloads, with all 468 tracked files among the 491 entries.

## Seventh pass after 3f9930c

On 31 December 2026, the [baseline build](https://github.com/alcovaibe/DjVuLibre/commit/3f9930c65b7f13f6e72c439386487e3557ec2ca2)
reported **30** locations. The same [five quality queries](../../tests/master2/quality.qls)
now report **27**. All results came from
`cpp/architecture/classes-with-many-dependencies`. Three classes reached
the limit of ten, another 17 improved and ten stayed at their original
counts. No location entered the report. The sum over the original
30 locations fell from **713 to 613** (14.0%). This counts a dependency
once per referring class. These local runs use the same production
source set, threshold and query suite without suppressions.

### Counts for the 30 original locations

| Class or union | Before | After | In declarations after |
| --- | ---: | ---: | ---: |
| `DjVuMemoryPort` | 13 | **8** | 8 |
| `DjVuDocument::UnnamedFile` | 12 | **10** | 10 |
| `GStringRep` | 14 | **10** | 10 |
| `GUTF8String` | 13 | 12 | 11 |
| `DjVuErrorList` | 14 | 13 | 13 |
| `DjVuANT` | 21 | 14 | 13 |
| `DjVuPort` | 19 | 14 | 14 |
| `IW44Image` | 20 | 17 | 15 |
| `DjVuMessageLite` | 21 | 18 | 16 |
| `DjVuPortcaster` | 34 | 18 | 17 |
| `DjVuPalette` | 22 | 20 | 13 |
| `DjVmDir` | 29 | 26 | 14 |
| `DjVmDoc` | 37 | 26 | 24 |
| `lt_XMLTags` | 29 | 27 | 20 |
| `DjVuImage` | 29 | 28 | 28 |
| `DataPool` | 42 | 29 | 21 |
| `JB2Dict::JB2Codec` | 33 | 31 | 27 |
| `DjVuDocEditor` | 56 | 50 | 29 |
| `DjVuFile` | 61 | 54 | 37 |
| `DjVuDocument` | 65 | 59 | 43 |
| `DjVuTXT::Zone` | 11 | 11 | 11 |
| `GMapPoly` | 11 | 11 | 11 |
| `IWPixmap::Encode` | 11 | 11 | 11 |
| `GIFFManager` | 12 | 12 | 12 |
| `JB2Image` | 12 | 12 | 12 |
| `ddjvu_message_s` | 12 | 12 | 12 |
| `DjVuTXT` | 13 | 13 | 12 |
| `lt_XMLParser` | 13 | 13 | 12 |
| `DjVuToPS` | 17 | 17 | 17 |
| `GBitmap` | 17 | 17 | 15 |

The last column counts dependencies already present in the declaration
using the [same metric rules](#counting-the-original-50-locations).
Complete definitions can also affect how the extractor identifies
template specializations. For example, `UnnamedFile` still has all its
fields. A client including just `DjVuDocument.h` can now assign both
smart pointers. The two missing complete types no longer produce
duplicate dependency entries in this build.

For all 27 remaining locations the declaration count exceeds ten.
Further movement of method bodies alone cannot clear these results.
The count is specific to the current declarations, not a proof that
further compatible changes are impossible.

* `DjVuTXT::Zone`, `GMapPoly` and `IWPixmap::Encode` are closest at
  eleven. The zone's stream methods and the encoder's color and mask
  initialization signature appear in the shared library. Polygon
  coordinate enumeration participates in virtual dispatch.
* `GIFFManager`, `JB2Image` and `DjVuToPS` also reach their full counts
  through their declarations. Review exported methods, inheritance and
  private storage together before changing any of them.
* `ddjvu_message_s` is an installed C union with eleven named message
  types. Keep direct field access, size, alignment and member offsets
  intact. Changing those fields requires a separate API decision.
* `DjVuTXT`, `lt_XMLParser` and `GBitmap` retain dependencies for string
  operations, the concrete parser and locking or error handling. Their
  declarations alone account for 12, 12 and 15 respectively.

### Implementation and mandatory regressions

The following checks run through `make check` in both native profiles.
The test cases use temporary data and leave the sample documents intact.

* **Routing and readers.** [Port tests](../../tests/master2/cache-port.cpp)
  reproduce the [incoming route copy failure](#separate-route-copy-issue)
  and the incorrect ordering after a shortcut. The registry snapshots
  both directions before changing routes, traverses them breadth first
  and pins live destinations before callbacks. A memory port locks its
  URL map through acquisition of a pool reference. The reader and trigger
  queues in `DataPool` now own their respective locks.
  [Stream tests](../../tests/master2/stream-structures.cpp) cover
  activation, cancellation and waking blocked readers. [Image events](../../tests/master2/page-operations.cpp)
  exercise a real file, its image listener and a disconnected destination.
* **Directory and bundle.** [Directory tests](../../tests/master2/field-groups.cpp)
  check page order, rename, delete and rejection of a second shared
  annotation. Validate constraints before publishing any index entry.
  `DjVmDoc` registers a component with the directory before publishing
  its pool. It shares header generation between bundles and indirect
  indexes and reads the directory once. [IFF tests](../../tests/master2/iff-manager.cpp)
  reuse a rejected ID and distinguish `save_file` from `save_page`.
  On UNIX the latter test follows nested and cyclic `INCL` references,
  verifies the bytes of saved references, respects already saved IDs and
  rejects a second component targeting the same output basename. An
  error during extraction can leave previously written files in place.
* **Document and editor.** The pending-file resolver takes references to
  initialized requests and releases the list lock before URL resolution,
  connection and callbacks. The [document tests](../../tests/master2/lizard-documents.cpp)
  hold back the index, request a page by number and a component by ID,
  then request a third component during notification. They also cover
  blank and multiple includes, shared annotations, thumbnail groups and
  negative page indices, including the default append argument.
  File operations share include editing and component emission.
* **Strings and XML.** [String tests](../../tests/master2/string-conversion.cpp)
  cover independent writable buffers, UTF-16 boundaries, an unterminated
  UTF-32 range and native conversion. The old UTF-32 loop consumed a
  following character past the explicit end. String transformations now
  share temporary storage and only publish completed results.
  [XML tests](../../tests/master2/lizard-text.cpp) check catalogue order,
  duplicate keys, missing children and mixed text after successive siblings.
  [Annotation tests](../../tests/master2/annotation-io.cpp) exercise copied
  hyperlinks, metadata quoting and display-mode serialization.
* **Codecs.** [Palette and JB2 tests](../../tests/master2/codec-roundtrip.cpp)
  cover stale lookup results after replacing colors, gamma changes and
  assignment, failed input, histogram coarsening, inherited shapes and
  repeated local shapes. JB2 comment coding now transfers unsigned bytes
  so UTF-8 comments round-trip in both images and dictionaries.
  [IW44 tests](../../tests/master2/iw44-chunks.cpp) exercise both
  gray and color factories, encoder initialization and decoder-only objects.

### Validation against 3f9930c

Use the [clean database procedure](#reproducing-the-third-pass) separately
on each snapshot. Use GCC on Linux x86-64, C++11, system libjpeg-turbo
2.1.5, TIFF 4.7.0, CodeQL CLI 2.27.7 and `codeql/cpp-queries` 1.10.2.
Run the five quality queries on each full build. The minimal static
profile disables JPEG, TIFF, shared libraries and XML tools. This run
used system codecs, separately from the pinned codec matrix.

| Check | Before | After |
| --- | ---: | ---: |
| Full native `make check` PASS lines | 74 | 76 |
| Minimal native `make check` PASS lines | 67 | 69 |
| Installed smoke groups, full / minimal | 20 / 16 | 20 / 16 |
| Linux dynamic / distinct static definitions | 2,864 / 2,867 | 2,864 / 2,867 |
| Windows exports, x86 / x64 / ARM64 | 3,052 / 3,053 / 3,052 | 3,052 / 3,053 / 3,052 |

The [ABI check](../../tests/master2/abi-check.py) verified the installed
headers, SONAME, symbol names and types and ran existing C11 and C++98
clients with both builds. Eleven updated C++ test programs were also
compiled and linked against 3f9930c and run with the candidate shared
library. GCC matched 74 virtual tables and 281 original class layouts
against the C++98 snapshot in C++11 and C++17 modes. The checks compare
15 new storage layouts across both standards. The [field probes](field-groups.md#source-and-binary-compatibility)
cover 210 members, 18 types and all 68 protected paths. This preserves
the interface of 3f9930c. Earlier differences from upstream remain
documented in the [migration guide](cxx11.md#moving-an-application-from-upstream).

[Pixel and text comparisons](../../tests/master2/compare.sh) used the
strict default mode on all six sample documents. Rendered PGM output at
128 × 128, text and XML matched byte for byte across 219 pages.
The CLI, document, annotation and XML regression suites passed with two
codec-dependent CLI skips in the minimal build. Clang-tidy checked
80 compilation units, the changed C++ files and the header matrix.
Lizard reported no production function above 15. ShellCheck checked five scripts.

LLVM-MinGW cross-builds used XML tools without JPEG and TIFF. The DLL
export sets match and all 281 distinct library imports resolve for
17 tools and one C client per architecture. Cross-compiled layout probes
also matched the 210 fields on all three targets. Native Windows execution,
MSVC and a separate security audit were outside these checks.

## Sixth pass after 1db94a1

The [before build](https://github.com/alcovaibe/DjVuLibre/commit/1db94a1241217d107e8b663c027bb20839cb26d9)
had 34 results in the [same five quality queries](../../tests/master2/quality.qls).
The candidate has **30**, all from `cpp/architecture/classes-with-many-dependencies`.
Four declarations left the report. None entered it. No query, exclusion
or threshold changed. These local runs measure architecture and
maintainability. They do not measure vulnerabilities.

The selection is the first 13 entries in the previous table of 23
partial reductions, ordered by proximity to ten. `DjVuToPS` and
`DjVuPort` tied at 19, so the existing order broke the tie. As in the
previous pass, take the highest measurement per template location.
The sum for these 13 locations fell from **199 to 158** (20.6%).

| Class | Before | After | In declarations after |
| --- | ---: | ---: | ---: |
| `IWPixmap::Encode` | 11 | 11 | 11 |
| `DataPool::OpenFiles` | 11 | **10** | 10 |
| `GMapTemplate` | 12 | **10** | 6 |
| `GIFFManager` | 13 | 12 | 12 |
| `DjVuTXT` | 14 | 13 | 12 |
| `DjVuTXT::Zone` | 15 | 11 | 11 |
| `GMapPoly` | 15 | 11 | 11 |
| `JB2Image` | 17 | 12 | 12 |
| `DjVuErrorList` | 18 | 14 | 13 |
| `JB2Dict` | 18 | **10** | 10 |
| `GBitmap` | 18 | 17 | 15 |
| `MMRDecoder` | 18 | **10** | 10 |
| `DjVuToPS` | 19 | 17 | 17 |

Four reached the threshold. Eight others improved. All nine remaining
locations already exceed ten in declarations alone. The code still
exposes the original method signatures, including the mask, pixmap,
stream and encoder parameters of `IWPixmap::Encode`. Reducing the
count further requires a separate study of interfaces, inheritance
and storage. The complete header probes also remove duplicate smart
pointer dependencies elsewhere in this extraction. `DjVuDocument`
went from 66 to 65, `DjVuImage` from 30 to 29 and `JB2Dict::JB2Codec`
from 34 to 33. Those three results are outside the 13 above.

### Responsibilities and regression coverage

* The open-file registry owns the service object, list and lock in
  one process-lifetime allocation. C++11 local initialization guards
  the first use of both registries reached by `DataPool::close_all`.
  [Cache tests](../../tests/master2/cache-port.cpp) exercise concurrent
  close, sharing, eviction, reopening, port routing and the independent
  error and status queues. The simple port handles local file requests.
* Map storage handles key iteration, count, deletion and copying.
  [Container and bitmap tests](../../tests/master2/lizard-codecs.cpp)
  cover collisions, copies, data donation, RLE and cropping. The
  bitmap ownership helpers accept byte buffers only.
  [IFF tests](../../tests/master2/iff-manager.cpp) cover nested and
  empty chunks. The parent attaches a child after reading it.
* [Text conversion](encoding.md) shares zone traversal and preserves
  original byte offsets until the entire tree is available. Polygon
  axes now own their coordinate arrays and transformations.
  [Annotation tests](../../tests/master2/annotation-io.cpp) exercise
  copies, bounds, translation, scaling and the C annotation reader.
* JB2 groups local shapes with their bounding boxes and gives blits
  their own list. MMR separates run buffers from bit input and decoding
  tables. [Codec checks](../../tests/master2/codec-roundtrip.cpp)
  include inherited shapes, shared dictionaries, striped input and
  malformed headers. Clients can include `JB2Image.h` or `DjVuImage.h`
  directly and use their stream or layer types. The ABI test compiles
  both clients separately.
* PostScript planning separates page order, booklet sides and offsets
  from rendering. [Print tests](../../tests/master2/print-options.c)
  cover reversed pages, EPS and booklets. A local comparison of 80
  invocation pairs matched all 66 successful outputs after removing
  only `%%CreationDate`. The 14 rejected invocations matched in status
  and message. Four included different source paths and line numbers.
* A failed first IW44 color chunk could leave the luma encoder live
  without both chroma planes. A retry in the allocation test produced
  12 bytes instead of 18. Temporary owners now release the planes to
  the session only when construction succeeds. [Progressive forms](../../tests/master2/iw44-chunks.cpp)
  checks a second session against the complete first form. All three
  allocation failures now allow a retry identical to a clean encoder.

### Repeating the checks

Use the [clean database procedure](#reproducing-the-third-pass) and
the [metric rules](#counting-the-original-50-locations) on both trees.
The two full builds used GCC on Linux x86-64, CodeQL CLI 2.27.7,
`codeql/cpp-queries` 1.10.2, C++11, system libjpeg-turbo 2.1.5
and TIFF 4.7.0. The minimal builds disabled JPEG, TIFF, XML tools
and shared libraries. These are separate from the pinned codec matrix.

Run `make check` on both native profiles and the installed `smoke.sh`
tests. The latter passed 20 full and 16 minimal groups. See the
[UTF-8 comparison](encoding.md#regression-checks) for the exact
historical OCR difference and the full XML validation.

To inject failures without replacing the allocator of any application
or shared library, use a separate executable and a minimal GCC static
build. Set `build` to the configured build directory and `prefix` to its
install prefix. Run from the matching source tree. The class dump
supplies the plane allocation size for this configuration.

```sh
work=$(mktemp -d)
g++ -std=c++11 -DHAVE_CONFIG_H -I"$build" -Ilibdjvu -DNDEBUG \
    -fdump-lang-class="$work/classes" -fsyntax-only libdjvu/IW44EncodeCodec.cpp
size=$(awk '/^Class .*IW44Image::Codec::Encode$/ {getline; sub("size=", "", $1); print $1; exit}' "$work/classes")
g++ -std=c++11 -DHAVE_CONFIG_H -I"$build" -Ilibdjvu -DNDEBUG \
    tests/master2/iw44-retry.cpp "$prefix/lib/libdjvulibre.a" \
    -lm -pthread -o "$work/retry"
"$work/retry" "$size"
```

### Compatibility checks

* Relative to 1db94a1 the installed headers, SONAME, 2,864 dynamic and
  2,867 distinct static definitions match. The same C11 and C++98
  clients ran with each shared library. The C++11 and C++17 probes
  matched 74 virtual tables and 281 original class layouts against the
  C++98 snapshot and compared nine new storage layouts. The
  [field checks](field-groups.md#source-and-binary-compatibility)
  verified 194 offsets and sizes plus 68 protected paths.
* Private C++ headers in the source distribution have new storage
  groups. Programs reaching private fields directly need to adapt.
  The changes do not address the older differences from upstream
  documented in the fifth pass.
* LLVM-MinGW cross-builds used XML tools without JPEG or TIFF on all
  three targets. DLL exports matched 3,052 on x86, 3,053 on x64 and
  3,052 on ARM64. Imports resolved for 17 tools and one C client on
  each target. The fifth pass used extra ARM64 codecs. Native Windows
  execution and MSVC were not tested.

## Fifth pass after aeb6b0d

The [starting revision](https://github.com/alcovaibe/DjVuLibre/commit/aeb6b0d4dec53f7fe87f6b526de290d7cf6e3df6)
had **50** findings across the [five maintainability queries](../../tests/master2/quality.qls).
The same suite now reports **34**, all from
`cpp/architecture/classes-with-many-dependencies`. Sixteen locations
left the report (32%). Another 23 improved but still exceed ten.
Eleven stayed at the same count. No new location appeared. The suite,
the threshold and the set of production sources checked are unchanged.

### Counting the original 50 locations

Use the [clean database commands](#reproducing-the-third-pass) on both
trees with pinned JPEG and TIFF, GCC on Linux x86-64, CodeQL CLI 2.27.7,
`codeql/cpp-queries` 1.10.2 and `CXXFLAGS="-std=c++11 -O2 -Wall -DNDEBUG"`.
Keep the build and output directories separate. Match each SARIF result
to its declaration by file and line within the revision, then by file
and declaration text between revisions.

For the tables, run the [direct metric](#first-pass-measurements) on all
source classes with the [friend and typedef cases](#remaining-work).
Keep the file name and start line as well as the class name in the query
output. A single template location can have several instantiations and
SARIF may show only one. Take the **largest** total at each location,
then the smallest declaration count among instantiations with that total.
For example, `GMapImpl` had a maximum of 16 even though one reported
instantiation had 12. Counts include dependencies below the reporting
threshold. Summing the 50 individual totals gives 1,203 before and 945
after. Two classes using the same type count it separately.

### Sixteen classes now at ten or below

| Class | Before | After | In declarations after |
| --- | ---: | ---: | ---: |
| `NormTraits` | 11 | 4 | 2 |
| `GPList` | 11 | 8 | 4 |
| `CRLEImage` | 25 | 8 | 6 |
| `GListImpl` | 11 | 9 | 8 |
| `DjVmNav` | 20 | 9 | 9 |
| `Comments` | 38 | 9 | 9 |
| `GIFFChunk` | 11 | 10 | 10 |
| `GSetImpl` | 12 | 10 | 7 |
| `GListTemplate` | 13 | 10 | 8 |
| `GMapImpl` | 16 | 10 | 8 |
| `DataPool::OpenFiles_File` | 17 | 10 | 10 |
| `IWBitmap::Encode` | 17 | 10 | 10 |
| `DjVmDir0` | 19 | 10 | 9 |
| `DjVuNavDir` | 26 | 10 | 10 |
| `GURL` | 27 | 10 | 8 |
| `ddjvu_document_s` | 35 | 10 | 10 |

### Twenty-three reductions still above ten

| Class | Before | After | In declarations after |
| --- | ---: | ---: | ---: |
| `IWPixmap::Encode` | 18 | 11 | 11 |
| `DataPool::OpenFiles` | 19 | 11 | 11 |
| `GMapTemplate` | 17 | 12 | 8 |
| `GIFFManager` | 14 | 13 | 12 |
| `DjVuTXT` | 18 | 14 | 12 |
| `DjVuTXT::Zone` | 17 | 15 | 11 |
| `GMapPoly` | 18 | 15 | 12 |
| `JB2Image` | 19 | 17 | 14 |
| `DjVuErrorList` | 21 | 18 | 13 |
| `JB2Dict` | 21 | 18 | 15 |
| `GBitmap` | 23 | 18 | 15 |
| `MMRDecoder` | 26 | 18 | 16 |
| `DjVuToPS` | 22 | 19 | 17 |
| `DjVuPort` | 23 | 19 | 17 |
| `DjVuANT` | 27 | 21 | 13 |
| `DjVuMessageLite` | 33 | 21 | 16 |
| `DjVuPalette` | 31 | 23 | 15 |
| `lt_XMLTags` | 31 | 29 | 19 |
| `DjVmDir` | 34 | 29 | 17 |
| `JB2Dict::JB2Codec` | 35 | 34 | 27 |
| `DjVmDoc` | 38 | 37 | 24 |
| `DataPool` | 44 | 42 | 25 |
| `DjVuDocEditor` | 57 | 56 | 31 |

### Eleven unchanged totals

| Class | Before | After | In declarations after |
| --- | ---: | ---: | ---: |
| `DjVuDocument::UnnamedFile` | 12 | 12 | 12 |
| `ddjvu_message_s` | 12 | 12 | 12 |
| `GUTF8String` | 13 | 13 | 11 |
| `DjVuMemoryPort` | 13 | 13 | 12 |
| `lt_XMLParser` | 13 | 13 | 12 |
| `GStringRep` | 14 | 14 | 12 |
| `IW44Image` | 20 | 20 | 15 |
| `DjVuImage` | 30 | 30 | 29 |
| `DjVuPortcaster` | 34 | 34 | 21 |
| `DjVuFile` | 61 | 61 | 43 |
| `DjVuDocument` | 66 | 66 | 47 |

### Responsibilities and mandatory tests

* [Containers](../../libdjvu/GContainer.h) share operations on ranges
  and typed list, set and map nodes. Position checks stay with the
  owning container. [Container regressions](../../tests/master2/lizard-codecs.cpp)
  cover nested copies, colliding keys and smart pointer ownership.
* The open file registry owns its lock and eviction list. Each stream
  groups its pool clients with their lock. [Cache and port tests](../../tests/master2/cache-port.cpp)
  exercise shared streams, reopening after eviction, error and status
  queues, routing and disconnects. [URL tests](../../tests/master2/stream-structures.cpp)
  cover arguments, escaping, fragments and local directories. The
  [IFF tests](../../tests/master2/iff-manager.cpp) check form and list
  selectors, short IDs and indexed paths as the manager shares root and
  path resolution.
* Bookmark storage, page lookup and legacy file indexes now group
  related fields in place. The directory and editor share component
  naming and bundle processing. The [editor test](../../tests/master2/field-groups.cpp)
  inserts a two-page book twice, saves it, then checks four pages,
  unique IDs and matching text. The [C client](../../tests/master2/print-options.c)
  responds to `DDJVU_NEWSTREAM` with real document data in 1,024-byte
  blocks. The opaque handle keeps stream state separate from event
  dispatch. No installed header changed.
* [Codec tests](../../tests/master2/codec-roundtrip.cpp) cover binary
  and text raster output, color order, tile crops, rotation, inherited
  JB2 shapes and progressive IW44. Bitmap and pixmap encoders share
  wavelet framing. Dictionary and image operations share bitmap walks
  and codec setup.
* XML parsing, catalogue lookup, text substitution and annotation
  settings have separate helpers. OCR selection shares zone traversal
  and preserves line padding. [Text tests](../../tests/master2/lizard-text.cpp)
  cover duplicate names, entities and settings.
  [Annotation tests](../../tests/master2/annotation-io.cpp) exercise
  geometry and serialization.
* `csepdjvu` separates color runs from connected components and reuses
  the component bitmap routine. OCR, links and outlines have distinct
  parsers and output routines. The [build check](../../tests/master2/build-check.sh)
  compares R4 and R6 masks and checks line and word text, title, outline
  and link coordinates.

### Fifth pass verification

The original `make check` emitted 68 PASS lines in the full build and
60 in the minimal build. Running the expanded tests against the original
production sources gave 72 and 64. Both counts were identical on the
refactored sources. Installed smoke checks passed 20 and 16 groups
respectively. These are counts of log lines and smoke groups, not counts
of individual assertions.

Additional comparisons between the two installations covered six
documents (219 pages), 657 PDF page comparisons, 40 XML serializations
and 55 PostScript or EPS cases. Pixels and text matched. The PostScript
comparison removed only `%%CreationDate` and compared stderr too.
Each profile produced 87 byte-identical DjVu pairs in the JB2 tests
and passed 30 palette cases. A separate local comparison matched
1,260 URL and 1,540 IFF results. These differential runs are separate
from the mandatory build checks.

* On Linux x86-64 the SONAME, installed headers, 2,864 dynamic and
  2,867 distinct static definitions matched the starting revision
  with no additions. [LegacyExports.cpp](../../libdjvu/LegacyExports.cpp)
  retains GCC's `DArray<char>` virtual table and type information, and
  the LLVM-MinGW checked `GURL` lookup after inlining.
* [ABI checks](../../tests/master2/abi-check.py) compare all 72 virtual
  tables and 262 original class layouts against the C++98 reference.
  Four additional private storage types must be present and agree
  across C++11 and C++17. [Member probes](field-groups.md#source-and-binary-compatibility)
  compare 167 offsets and member sizes and check 68 protected paths.
  Clang record dumps for the three navigation classes, both open file
  types and `ddjvu_document_s` also matched on Linux and the three PE
  targets, including the offsets inside the new groups.
* [Upstream client checks](cxx11.md#moving-an-application-from-upstream)
  for 3.5.28, 3.5.29 and 3.5.30.1 passed for 16 C layouts, 152 C and
  25 C++ MiniExp definitions, and C11 and C++98 executables using the
  new library. The separate comparison still reports 90 other upstream
  definitions absent or changed. Private C++ users should rebuild.
* LLVM-MinGW matched all 3,052 x86, 3,053 x64 and 3,055 ARM64 DLL exports
  with no additions. Imports resolved for 17 tools and a C client on
  each target. x86 and x64 used minimal builds and ARM64 used JPEG and
  TIFF. Native Windows execution and MSVC remain unverified.
* The 38 header probes passed. The configured clang-tidy checks reported
  no diagnostics in 80 translation units and the C++11 and C++17 header
  checks. ShellCheck passed five scripts. Lizard 1.26.2 measured 4,164
  functions, a maximum complexity of 15 and none above 15.

### Boundaries for the next pass

At 33 of the remaining 34 locations, declarations alone account for
more than ten dependencies in at least one instantiation. Moving method
bodies alone cannot bring these declarations below the threshold.
Some are private and can still be redesigned. Consider method signatures
and layout separately, then repeat symbol, member offset and client
checks for each change.

* `DataPool::OpenFiles` and `IWPixmap::Encode` each retain eleven
  dependencies in declarations. Check which clients use the exported
  stream and codec methods before changing their signatures.
* `GMapTemplate` is the exception. Its most coupled instantiations
  have eight dependencies in declarations and twelve in total. Keep
  compatibility for callers taking pointers to members when reviewing
  operations inherited through the set and map layers.
* The installed `ddjvu_message_t` union exposes eleven different message
  types directly. Removing or nesting those fields would break existing
  expressions in C and C++. Preserve the current union when designing
  any future versioned interface. It will continue to be reported.
* `DjVuDocument`, `DjVuFile` and `DjVuDocEditor` retain 47, 43 and 31
  dependencies respectively in their declarations. Identify consumers
  of their protected fields and object layouts before moving storage.

### Separate route copy issue

On both revisions, create four live `GP<DjVuMemoryPort>` objects named
`upstream`, `relay`, `mirror` and `downstream`. With the shared
`DjVuPortcaster`, call `add_route(upstream, relay)`, then
`add_route(relay, downstream)`, then `copy_routes(mirror, relay)`.
The incoming route walk passes a list position to `route_map.key`,
which throws `GContainer.bad_pos_cont`. This pass preserves that method.
A separate fix should check both directions and ensure the original
connections survive copying.

The [seventh pass](#seventh-pass-after-3f9930c) fixes this case and adds both checks.

## Fourth pass after 75c0d6a

A fresh full build of [75c0d6a](https://github.com/alcovaibe/DjVuLibre/commit/75c0d6ab69fa99f08fe65ebf28b4c1225e4a3e7a)
produced **65** findings. Repeating the same [five queries](../../tests/master2/quality.qls)
on the new production sources gave **50**. All were
`cpp/architecture/classes-with-many-dependencies`. Fifteen classes left the
report, nine improved above the threshold and no new finding appeared.
The threshold remains greater than ten. The four other queries returned
zero on both revisions. This measurement covers maintainability only.

### Classes that reached the threshold

| Class | Before | After |
| --- | ---: | ---: |
| `FCPools` | 19 | 7 |
| `DjVmDir::File` | 14 | 8 |
| `ByteStream` | 20 | 10 |
| `DjVuMessage` | 20 | 10 |
| `DjVuFileCache` | 19 | 10 |
| `DjVuAnno` | 13 | 9 |
| `DjVuText` | 14 | 9 |
| `GLObject` | 14 | 10 |
| `GLParser` | 15 | 9 |
| `GMapArea` | 13 | 10 |
| `GPixmap` | 19 | 10 |
| `IWBitmap` | 20 | 10 |
| `IWPixmap` | 22 | 10 |
| `CCImage` in cjb2 | 23 | 9 |
| `CCImage` in cpaldjvu | 18 | 9 |

### Classes with fewer dependencies still above ten

| Class | Before | After |
| --- | ---: | ---: |
| `GIFFChunk` | 21 | 11 |
| `GIFFManager` | 18 | 14 |
| `DjVuMemoryPort` | 18 | 13 |
| `DjVuPortcaster` | 39 | 34 |
| `GMapPoly` | 19 | 18 |
| `GStringRep` | 16 | 14 |
| `GUTF8String` | 16 | 13 |
| `IWBitmap::Encode` | 21 | 17 |
| `IWPixmap::Encode` | 23 | 18 |

### Code and mandatory coverage

* [The stream tests](../../tests/master2/stream-structures.cpp) distinguish
  copied from borrowed buffers, preserve positions across snapshots and
  check bounded copies, encoding selection, descriptors and pipes.
  File opening now shares stdio initialization and mapping fallback.
  Directory entries separate URL interpretation from native name escaping.
  Message catalog discovery builds the locale search order once. Tests
  resolve a German message and the English fallback with substitutions.
* [File pools](../../libdjvu/DataPool.cpp) retain the selected range across
  cleanup and take a snapshot before detaching local pools. A callback can
  unregister a pool during the traversal. [Range tests](../../tests/master2/field-groups.cpp)
  cover matching and distinct slices. [Cache and port tests](../../tests/master2/cache-port.cpp)
  exercise both eviction paths, callback order, alias replacement and
  routing through cycles. The recursive lock still covers callbacks.
* [Page chunks](../../libdjvu/DjVuPageChunks.h) share IFF traversal and
  BZZ framing. The reader checks duplicate text before opening the
  compressed stream. The writer flushes the encoder before closing the
  chunk. [Annotation tests](../../tests/master2/annotation-io.cpp) cover
  mixed compressed and plain chunks, nested lists, empty stream access
  and duplicate text. [Map tests](../../tests/master2/header-dispatch.cpp)
  check exact link text and ordered coordinates. [IFF tests](../../tests/master2/iff-manager.cpp)
  check indexed siblings, property order, binary payloads and paths.
* [String tests](../../tests/master2/string-conversion.cpp) cover named and
  numeric XML entities, custom substitutions, negative search offsets
  and formatting in both encodings.
* [Pixmap tests](../../tests/master2/codec-roundtrip.cpp) cover raster
  conversion, rotations and PPM bytes. The two IW44 image types share
  header checks, progressive slice handling, IFF framing and plane
  reconstruction. Full and regional transforms have different edge
  conditions. [IW44 tests](../../tests/master2/iw44-chunks.cpp) use
  separate reference samples for those paths and check serial errors,
  grayscale expansion and color decoding.
* [JB2 component operations](../../tools/jb2-components.h) group runs,
  compute bounds, split large components and build bitmap masks for both
  encoders. Palette grouping preserves color. Grid splitting copies the
  original run before expanding its array. [Reading order](../../tests/master2/reading-order.py)
  adds two cleanup cases including an empty result. [Palette tests](../../tests/master2/palette-regression.py)
  check the blit counts for a bridge and diagonally touching colors.

Five new C++ executables run under native `make check`. Four existing
executables gained coverage. The two Python comparisons run separately
against installed prefixes. Run the [same CodeQL commands](#reproducing-the-third-pass)
in separate build directories with CodeQL CLI 2.27.7 and cpp-queries
1.10.2. The tests commit precedes the implementation changes, so it
also provides a baseline for the expanded checks.

```sh
python3 tests/master2/reading-order.py "$before" "$after"
python3 tests/master2/palette-regression.py "$after" "$PWD"
python3 tests/master2/abi-check.py "$before" "$after" --layout "$old_source" "$build"
python3 tests/master2/abi-check.py --static "$before_small" "$after_small"
python3 tests/master2/abi-check.py --from-api-23 "$upstream" "$after"
```

Here `old_source` is the C++98 layout reference described in the
[compatibility guide](cxx11.md). Repeat the first two commands for the
minimal prefixes and the last command for each original installation.

### Compatibility and measured output

* The Linux x86-64 full and minimal checks emitted 49 and 44 PASS lines
  before, then 57 and 52 after. Installed smoke tests passed 20 and 16
  groups in both revisions. All nine affected C++ test programs passed
  with the earlier library and with the candidate. The original full
  test binaries ran against the candidate without relinking.
* All six documents matched in pixels and text. PDF comparison covered
  657 pages. Per profile, 87 JB2 pairs, two cleanup pairs, 30 palette
  outputs, 20 c44 files and 15 direct IW44 encodes matched byte for byte.
  Pixmap comparisons covered 300 PNM files per profile and 20 JPEGs
  in the full profile. The four clang-tidy rules reported zero diagnostics
  across 80 translation units and the header checks. ShellCheck passed
  all five scripts.
* Against 75c0d6a, all 2,864 dynamic and 2,867 distinct static Linux
  symbol name/type pairs matched. The installed headers stayed byte
  identical. The 38 header probes passed. C++11 and C++17 matched
  72 virtual tables and 262 class sizes and alignments against the C++98
  layout reference.
* For upstream 3.5.28, 3.5.29 and 3.5.30.1, the public tests matched
  152 C and 25 C++ MiniExp definitions and 16 C layouts. The same
  C11 and C++98 application binaries ran with each original library
  and with the fork. The sets of 90 other upstream definitions absent
  or changed in each Linux comparison stayed identical to 75c0d6a.
  See [private C++ migration](cxx11.md#private-cache-clients) before
  switching a client that includes headers from the source tree.
* An intermediate LLVM-MinGW build dropped the out-of-line copy of
  `GIFFManager::set_name`. Loading a FORM through the original setter
  restored it. All 3,052 x86, 3,053 x64 and 3,055 ARM64 DLL exports
  matched 75c0d6a. Imports resolved for 17 tools per target and clients
  built with the three original header sets. The original 3.5.30.1 x64
  client resolved all 19 imports. These are PE checks. Native Windows
  and MSVC execution remain unverified.

### Remaining work

For 40 of the 50 reported locations, more than ten dependencies already
occur in declarations. Count these with the [direct metric](#first-pass-measurements)
over all source classes, adding the following two cases to `declared`.
Match each SARIF location by file, line and reported total. Where multiple
specializations match, take the smallest declaration count. This is a
lower bound for these declarations in this build. It does not imply
that all 40 interfaces are public or require an ABI break.

```ql
  or exists(FriendDecl fd | c.getAFriendDecl() = fd and fd.getFriend() = d)
  or exists(NestedTypedefType td |
    td.getDeclaringType() = c and td.getBaseType().refersTo(d))
```

Seven of the other ten locations are templates in `GContainer.h`.
The remaining three are `GIFFChunk`, `GURL` and `IWBitmap::Encode`.
The inline container check in `GIFFChunk` still calls a base string
method. The OS-specific file operations in `GURL` are a candidate for
separate testing on native platforms. Counts for template instantiations
can vary between builds. Compare reported locations as well as totals.

Two GIFF errors reproduced both before and after the fourth pass.
The [follow-up fixes](#giffchunk-child-deletion-and-short-ids) address
them separately from the dependency count.

## GIFFChunk child deletion and short IDs

On [986556d](https://github.com/alcovaibe/DjVuLibre/commit/986556d3a3d6cf7f8bd5cd2638828e3e7f0ec447),
the full and minimal builds reproduced both failures.

* Removing the only `DATA` child of `FORM:TEST` left zero children but
  threw `GIFFManager.no_chunk`. The list invalidates its position on
  deletion. `remove_child` now checks the search result before deleting.
  A missing occurrence still raises the same error and leaves the list
  intact. In `DATA[1]`, the index counts only matching siblings.
* Looking up `"X"` threw `GString.bad_subscript` even though `"X   "`
  matched. The decoder used indexed writes to extend a string.
  After parsing the optional prefix and occurrence, it now appends
  spaces to short child IDs to match the four bytes stored on creation.
  Lookup, counting and deletion share this rule. Longer selectors
  remain untruncated.

The mandatory [IFF test](../../tests/master2/iff-manager.cpp) covers
single and repeated children, deletion around an unrelated sibling,
missing occurrences and one-, two- and three-byte IDs. It saves and
reloads nested forms before checking indexed lookup and deletion.
From a configured native build directory, run the focused program or
the entire suite.

```sh
make tests/master2/iff-manager
./tests/master2/iff-manager
make check
```

The two cases failed independently on 986556d and passed with the fixes
in both Linux profiles. The same dynamically linked test binaries passed
after replacing the library without recompilation. The full and minimal
installed smoke tests passed 20 and 16 groups respectively. Loading and
resaving the six bundled documents with `GIFFManager` produced identical
bytes before and after the fixes.

The IFF tests also passed against the new Linux library when built with
the original 3.5.28, 3.5.29 and 3.5.30.1 headers and linked to those
original libraries. This checks the IFF operations exercised here.
The [private cache compatibility limits](cxx11.md#private-cache-clients)
still apply. No header or file format changed.

## Third pass after 1479d7a

Rebuilding [1479d7a](https://github.com/alcovaibe/DjVuLibre/commit/1479d7ab63bdae13bd144bb60c0f54e4f5db2aeb)
gave **76** findings. The last report of 74 predates the changes to
`ImageRecord` and `IFFByteStream`. The third pass ended with **65**, all in
`cpp/architecture/classes-with-many-dependencies`. Eleven findings
disappeared and no new class crossed the threshold. The other four
queries returned zero on each build.

| Class | Before | After |
| --- | ---: | ---: |
| `ddjvu_job_s` | 11 | 10 |
| `ddjvu_runnablejob_s` | 15 | 9 |
| `ddjvu_printjob_s` | 16 | 10 |
| `ddjvu_page_s` | 18 | 10 |
| `ddjvu_thumbnail_p` | 18 | 9 |
| `BSByteStream::Encode` | 11 | 9 |
| `JPEGDecoder` | 12 | 7 |
| `ImageRecord` | 18 | 9 |
| `IFFByteStream` | 11 | 10 |
| `DJVUMAKEGlobal` | 11 | 8 |
| `DJVUSEDGlobal` | 12 | 10 |

The new JPEG reader has nine dependencies and the foreground palette
has seven. The score for the existing `GMapImpl` changed from 16 to 12
with the different template instantiations and remains above ten.

### Responsibilities and regression tests

* [Job and page events](../../libdjvu/ddjvuapi.cpp) share message
  construction. Page callbacks keep the monitor while scheduling the
  first layout, and the thumbnail callback keeps a reference to the pool
  while consuming its data. The [C client](../../tests/master2/print-options.c)
  checks message ownership, progress from zero to completion, page
  information before display, and thumbnail rendering.
* [BZZ](../../libdjvu/BSEncodeByteStream.cpp) validates the requested
  block size in KiB before conversion. [JPEG](../../libdjvu/JPEGDecoder.cpp)
  keeps the decompressor and error target together. The output stream
  owner stays outside the libjpeg jump frame. Tests cover BZZ boundaries
  and channel values in gray and RGB JPEGs, both sequential and progressive.
* [JB2](../../libdjvu/JB2Image.cpp) separates dictionary index updates
  and matched-copy placement from record classification. The
  [round trip](../../tests/master2/codec-roundtrip.cpp) includes an inset
  shape whose ink bounds differ from its bitmap dimensions.
* [IFF comparison](../../libdjvu/IFFByteStream.cpp) pairs the headers
  before comparing buffered payloads. The original self-comparison
  looked up the wrapped byte stream through an overloaded address
  operator and attempted to open a second chunk. The new
  [identity test](../../tests/master2/stream-structures.cpp) reproduced
  `IFFByteStream.not_ready` at 1479d7a. Using `std::addressof` returns
  the wrapper's address. Tests also vary IDs, sizes and the last byte
  beyond a 4096-byte block.
* [djvumake](../../tools/djvumake.cpp) keeps foreground colors and
  delayed emission with the page being written. [djvused](../../tools/djvused.cpp)
  keeps the file name, command input and save request local to the
  invocation. The command tests compare implicit and explicit black
  palettes and the same script supplied inline, by file and on stdin.

### Reproducing the third pass

Use a fresh full build for each revision with the pinned codecs and
`CXXFLAGS=-std=c++11`. Set `src` to an absolute, bootstrapped source path,
`build` to its freshly configured build directory and `out` to a separate
empty directory. CodeQL CLI 2.27.7 used `codeql/cpp-queries` 1.10.2.
Only the [five maintainability queries](../../tests/master2/quality.qls)
were run. The threshold is still greater than ten. Use the
[direct metric](#first-pass-measurements) with the names above to
include entries at or below ten.

```sh
codeql database create "$out/db" --language=cpp --source-root="$src" \
  --command="make -C $build -j4"
codeql database analyze "$out/db" "$src/tests/master2/quality.qls" \
  --format=sarifv2.1.0 --output="$out/results.sarif"
make -C "$build" check
```

On Linux x86-64, the full and minimal checks emitted 45 and 40 PASS
lines before and 49 and 44 after the added coverage. The installed
smoke suites passed 20 and 16 groups in each revision. All six
documents matched in pixels and text, as did 657 PDF page comparisons.
Each profile produced 87 byte-identical JB2 file pairs. The four
configured clang-tidy rules reported no diagnostics in 80 translation
units and the header checks. ShellCheck passed five scripts.

Against 1479d7a, all 2,864 dynamic and 2,867 distinct static Linux
definitions matched, with no additions. The C++11 and C++17 probes
matched 72 virtual tables and 262 class sizes and alignments against
the pre-migration reference. The three LLVM-MinGW export sets matched
1479d7a exactly, with 3,052 names on x86, 3,053 on x64 and 3,055 on
ARM64. See the [upstream migration tests](cxx11.md#moving-an-application-from-upstream)
for a separate comparison against the original public API.

## Second pass after 5e861f0

The full Linux x86-64 build at
[5e861f0](https://github.com/alcovaibe/DjVuLibre/commit/5e861f07796ae4d62c969fe3d0f5c2f1a362df21)
had 76 findings in the [five-query suite](../../tests/master2/quality.qls).
After the second pass there are **74**. All are from
`cpp/architecture/classes-with-many-dependencies`. The query reports
a class above ten distinct source types. Two classes reached ten and
no class crossed the threshold in the other direction. The comparison
uses CodeQL CLI 2.27.7 and `codeql/cpp-queries` 1.10.2 throughout.

| Class | At 5e861f0 | Now | Of which in declarations | Above 10 |
| --- | ---: | ---: | ---: | --- |
| DjVuDocument | 72 | 65 | 46 | Yes |
| DjVuDocEditor | 66 | 57 | 30 | Yes |
| DjVuFile | 63 | 60 | 43 | Yes |
| DjVuImage | 34 | 30 | 28 | Yes |
| lt_XMLParser::Impl | 32 | 10 | 8 | No |
| DjVuToPS | 26 | 22 | 17 | Yes |
| DjVuImageNotifier | 11 | 10 | 9 | No |
| ddjvu_savejob_s | 10 | 10 | 7 | No |

The first six rows total 293 before and 244 after. The image notifier
was an additional finding in the same source file. The save job had
already reached ten. A type shared by several classes counts once
per class. The metric includes template specializations and uses in
method bodies. Moving an operation can lower the count for a class
without eliminating a library dependency or a source file include.
Use the [query below](#first-pass-measurements) on a full build to
include classes at or below ten. A partial build can instantiate fewer
templates and give different counts.

### Implementation boundaries

* **Document.** The IFF cursor stays open across initialization events.
  The header reader publishes DIRM before reading the optional NAVM.
  DIR0 has a separate step for discovering the first page. URL lookup,
  TH44 indexing and output traversal use the same directory rules for
  both the reader and editor. Converting to DJVM still calls the
  editor's virtual URL lookup. Adding a file to the cache no longer
  traverses a newly constructed empty list.
* **Editor.** Batch operations keep the IDs of selected pages while
  positions change. A reverse include map owns its parent sets until
  removal finishes, including exception exits. Selection, standalone,
  bundled and compressed output have separate writers. A successful
  write updates the active file cache under the existing lock.
* **File.** The shared chunk scanner distinguishes headers read from
  chunks fully consumed. A successful early lookup leaves an unknown
  count unknown. INCL decoding and both unlink paths trim line breaks
  identically. Traversal distinguishes the root from included files and
  repeated visits. An ignored annotation source still visits its children.
* **Image.** Layer readers rewind nonempty results. Chunk classification
  gives the initial layout event priority over redisplay. The legacy
  single-page reader and URL lookup share a source policy. A foreign
  URL still raises `DjVuImage.not_decode`. Mask blending and coordinate
  transforms run separately from layer selection.
* **XML.** The parser owns an import session with a document/file cache,
  codebase and lock. Each object applies information, annotation map,
  metadata, hidden text and finally OCR. Empty OCR output preserves the
  explicit text. Failed saves retain the cache for retry.
* **PostScript.** The page sequence owns its cursor and resets it after
  booklet reordering. The decoder uses references to the registered
  callbacks. Page zero denotes a blank and has no image from which to
  read hidden text. A text-enabled print now skips that lookup and still
  emits the blank page.

### Compatibility and tests

The public C and C++ headers, virtual interfaces and shared library
SONAME `libdjvulibre.so.21` are unchanged. Nine nonvirtual methods
declared only in `XMLParser.cpp` became file-local operations. Linux
previously exported those implementation symbols even though the
header contained only a forward declaration of `Impl`. Consumers
binding to those private names directly must migrate to the parser
interface. The removed methods are `get_file`, `parse_anno`,
`parse_meta`, `parse_text`, `ChangeInfo`, `ChangeAnno`, `ChangeMeta`,
`ChangeText` and `ChangeTextOCR`.

| GNU nm measurement | At 5e861f0 | Now |
| --- | ---: | ---: |
| Defined dynamic name/type pairs | 2,857 | 2,848 |
| Distinct global archive name/type pairs | 2,862 | 2,853 |
| Global archive definitions including duplicates | 3,919 | 3,908 |

Both sets lost exactly the nine symbols above. The archive also lost
two duplicate weak definitions of the GUTF8String copy constructor.
Both names remain available. On this build `Impl` still occupies 384
bytes and the file map, document map, codebase and lock start at
offsets 16, 64, 112 and 280. The 68 protected member paths compile
with C++98. Clients with old and current headers were run against both
shared libraries over six documents, 219 pages in total. The C client
linked to the previous version also ran against the updated library.
Windows checks covered project metadata only.

Run these commands from the source root with matching out-of-tree
build and install directories. The XML driver uses the full build.

```sh
make -C "$BUILD" check
python3 tests/master2/xml-regression.py "$PREFIX" "$PWD" --build "$BUILD"
bash tests/master2/compare.sh "$BEFORE" "$PREFIX" "$PWD"
```

Native `make check` now runs the editor round trip and the
[page tests](../../tests/master2/page-operations.cpp) on the bundled
two-page fixture. The [XML session client](../../tests/master2/xml-session.cpp)
uses three disposable pages to exercise both parse overloads, discard,
repeated save and OCR replacement. The full and minimal smoke tests
passed 20 and 16 groups respectively. Additional before/after checks
matched 55 PS/EPS outputs (ignoring the creation timestamp), 25 XML
cases, 14 JPEG renders and 14 document writes covering all five
document types.

### Remaining design decisions

The five remaining classes each have more than ten dependencies in
their declarations alone. The declaration count includes protected
and private types. Removing private data members can change the size
of an object allocated by an existing client. Changing protected
functions can affect subclasses even when no data moves.

For the next pass, separate pending file and thumbnail queues from
document initialization, and distinguish the editor's active file cache
from page selection. For DjVuFile keep source lifetime, decoder
ownership and wait conditions together when changing include traversal.
For DjVuImage and DjVuToPS most remaining types already occur in method
signatures. A smaller public interface there would require a migration
plan for existing C++ callers. Keep the current headers and exercise
old binaries against the new library before any such transition.

## First pass from b25aab9 to 5e861f0

The original baseline had 77 class dependency results. The first
pass covered the seven highest counts, including both classes at 48.
The notes and measurements below describe that revision.

## DjVuDocument

Directory lookup now has separate paths for legacy and current formats.
The two page lookup overloads share the same decoder setup. The document
still owns the initialization thread, pending requests and cache routes.
A private [thumbnail encoder](../../libdjvu/DjVuThumbnail.h) handles
pixmap, mask and blank-page fallbacks. The caller chooses the aspect
ratio and controls when to rewind the result. TH44 extraction from a
stored thumbnail remains separate from rendering a new one.

Use a metadata-only XML read and a full decode when comparing output.
The optimized XML writer still calls a private DjVuImage method through
the existing friendship. No new public accessor is needed.

## DjVuDocEditor

The editor collects page IDs before changing positions and builds the
reverse include graph independently of the editor cache. When retiring
thumbnails it clears requests under the queue lock, then releases the
lock before touching the directory. Thumbnail generation reuses the
document encoder. Writing the indirect DIRM and optional NAVM is
separate from saving individual files.

The optional two-page [regression](../../tests/master2/field-groups.cpp)
generates both thumbnails, moves page zero, writes a bundled document
in memory and compares every stored TH44 byte with the thumbnail for
the original page ID. It also checks the remaining ID after deletion.

```sh
"$BUILD/tests/master2/field-groups" "$PWD/doc/lizard2002.djvu"
```

## DjVuFile

Navigation, annotation merging, relocation and serialization record
visited URLs before following INCL references. The layer readers handle
mask, JPEG and palette decoding. Text, annotation and metadata operations
share chunk selection, buffering, presence checks and removal code.
Merged annotations retain their separate framing rules for FORM:ANNO
and ANTz. The reader processes included files first, so local
annotations still take precedence. The trigger callback uses a scoped
lock while copying the include list.

Run `annotation-regression.py` and `palette-regression.py` with the
installed prefix and source root. Run `switch-mmr.py` with the prefix.

## DjVuImage

A typed layer lookup replaces repeated traversal of included files.
The first matching layer keeps priority. Separate routines handle
IW44 and raw backgrounds, the JB2 mask, palette stenciling, foreground
scaling and link rotation. XML text and metadata output use their
own writers. The legacy sequential reader completes a data pool before
passing it to the notifier through a small source setter. The notifier
no longer needs a friend declaration. Public methods retain page state and choose the rendering
path.

Use `reduction.py` with the installed prefix and source root to check
rotations, tiles and scale factors. Compare full-page pixel and text
hashes with `compare.sh`.

## lt_XMLParser::Impl

The parser keeps its caches, lock and update order. Local routines
read OBJECT and PARAM attributes, resolve page IDs, look up maps,
convert AREA coordinates and construct styled regions. Text and OCR
conversion have separate entry points. File changes still apply in
the order of page information, annotations, metadata, text and OCR.

Use `xml-regression.py` with the full prefix and source root. Include
rectangles, circles, ovals, polygons and default regions at different
scales when comparing the serialized annotations.

## DjVuToPS

Band output shares run-length and ASCII85 encoding across color and
gray channels. Glyph selection, palette output and brush sampling
are independent operations. The page wait loop keeps asynchronous
decoding and checks for refresh and progress callbacks on each pass.
It holds references to the registered callback slots so a callback
can replace itself.

Compare PS levels 1–3, color and gray output, foreground, background,
black-and-white, EPS and booklet output. Normalize only the generated
`%%CreationDate` line.

## ddjvu_savejob_s

Each job owns a request and a component table. The worker keeps a
separate page selection for outline remapping. Component indices can
differ from page numbers when a document includes shared dictionaries.
A component moves from skipped to wanted, requested and available.
Scanning INCL chunks can add more work. The worker allows at most two
outstanding requests and rechecks file readiness under the monitor
that receives notifications.

The [save test](../../tests/master2/save-job.c) runs two jobs on a
single document. The first writes the complete bundle. The second
saves pages 2, 3 and 5 to an indirect document with bookmarks. The
[driver](../../tests/master2/document-regression.py) compares page
count, OCR, outline targets and selected page pixels. It also exercises
the legacy selection without bookmarks and an indirect input.

```sh
python3 tests/master2/document-regression.py "$PREFIX" "$PWD"
```

## First pass measurements

CodeQL CLI 2.27.7 and `codeql/cpp-queries` 1.10.2 analyzed a clean
full C++ build on Linux x86-64. The same five queries reported 77
results before and 76 after. All results came from
`cpp/architecture/classes-with-many-dependencies`. No new class crossed
the threshold. No field-count, switch, complex-condition or cyclomatic
complexity finding appeared.

| Class | Before | After | Of which in declarations | Above 10 |
| --- | ---: | ---: | ---: | --- |
| DjVuDocument | 95 | 72 | 46 | Yes |
| DjVuDocEditor | 88 | 66 | 30 | Yes |
| DjVuFile | 73 | 63 | 43 | Yes |
| DjVuImage | 71 | 34 | 28 | Yes |
| lt_XMLParser::Impl | 69 | 32 | 18 | Yes |
| DjVuToPS | 48 | 26 | 17 | Yes |
| ddjvu_savejob_s | 48 | 10 | 7 | No |

The sum across these classes fell from 492 to 303. A type used by two
classes contributes once to each. In the rest of the report the existing
GMapImpl result went from 16 to 12 with the new set of template uses.
DjVuImageNotifier stayed at 11.

For a count below the reporting threshold use the same CodeQL metric
directly. The last column of the query below counts only dependencies
also found in base or enclosing types, fields or method signatures.
These include internal types and template specializations. The exact
set can depend on the configuration and extractor.

```ql
import cpp

private predicate declared(Class c, Class d) {
  c.derivesFrom(d) or c.getDeclaringType() = d
  or exists(MemberVariable v | v.getDeclaringType() = c and v.getType().refersTo(d))
  or exists(MemberFunction f |
    f.getDeclaringType() = c and
    (f.getType().refersTo(d) or f.getAParameter().getType().refersTo(d))
  )
}

from Class c
where c.fromSource() and
  (c.getName() in ["DjVuDocument", "DjVuDocEditor", "DjVuFile", "DjVuImage",
                   "DjVuToPS", "DjVuImageNotifier", "ddjvu_savejob_s"]
   or c.getName() = "Impl" and c.getFile().getBaseName() = "XMLParser.cpp")
select c, c.getMetrics().getEfferentSourceCoupling(),
  count(Class d | d.fromSource() and c.getMetrics().getAClassDependency() = d
                  and declared(c, d))
```

At 5e861f0 six classes exceeded ten even when considering only those
declarations. Further work needs a design for which state and
interfaces can move behind a smaller boundary. For example, changing
the layout of DjVuDocument also affects subclasses compiled with the
current headers. An ABI migration needs its own review. The changes
here retain those declarations.

## First pass compatibility checks

Both full and small builds run `make check`, the installed smoke tests
and the document regressions. Use the [field layout command](field-groups.md#source-and-binary-compatibility)
for offsets and protected access. To compare installed builds run

```sh
bash tests/master2/compare.sh "$BEFORE" "$PREFIX" "$PWD"
```

At 5e861f0 the two installed C headers, shared library SONAME
`libdjvulibre.so.21` and 2,857 dynamic symbol names and types match
the baseline. The static archives have the same 2,862 distinct name
and type pairs. There are 3,919 definitions instead of 3,920. One
duplicate weak definition of `GMapImpl<GURL, void *>::get_or_create`
disappeared from DjVuFile.o and is still present in DjVuDocument.o.
Old and new header/library combinations were checked on six bundled
documents with 219 pages. Windows coverage is limited to project
metadata. These runs do not establish native binary compatibility on
other platforms.
