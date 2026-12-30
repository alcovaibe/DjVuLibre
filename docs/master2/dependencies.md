# Reducing class dependencies on master2

[Build and test guide](README.md) · [Baseline b25aab9](https://github.com/alcovaibe/DjVuLibre/commit/b25aab9ed968e8ac9dccfdf8668325ef21552a7c)

## Third pass after 1479d7a

Rebuilding [1479d7a](https://github.com/alcovaibe/DjVuLibre/commit/1479d7ab63bdae13bd144bb60c0f54e4f5db2aeb)
gave **76** findings. The last report of 74 predates the changes to
`ImageRecord` and `IFFByteStream`. The current result is **65**, all in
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
