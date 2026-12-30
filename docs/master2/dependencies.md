# Reducing class dependencies on master2

[Build and test guide](README.md) · [Baseline b25aab9](https://github.com/alcovaibe/DjVuLibre/commit/b25aab9ed968e8ac9dccfdf8668325ef21552a7c)

The baseline has 77 class dependency results. This review starts with
the seven highest counts from the full Linux build, including both
classes at 48. CodeQL counts distinct source types per class, including
base classes, field types, function signatures, template types and
uses in method bodies. A result stays open above ten dependencies.
A lower count can still leave a result open.

Keep the public API, binary layout and existing exported C++ methods.
Separate the work done inside those methods without lowering the
threshold or excluding files. The [quality suite](../../tests/master2/quality.qls)
covers five maintainability checks. The counts here describe coupling
at class level. Moving an operation out of one class need not remove a
library dependency or a source file include.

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

## Measurements and remaining work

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
                   "DjVuToPS", "ddjvu_savejob_s"]
   or c.getName() = "Impl" and c.getFile().getBaseName() = "XMLParser.cpp")
select c, c.getMetrics().getEfferentSourceCoupling(),
  count(Class d | d.fromSource() and c.getMetrics().getAClassDependency() = d
                  and declared(c, d))
```

Six classes still exceed ten even when considering only those
declarations. Further work needs a design for which state and
interfaces can move behind a smaller boundary. For example, changing
the layout of DjVuDocument also affects subclasses compiled with the
current headers. An ABI migration needs its own review. The changes
here retain those declarations.

## Compatibility checks

Both full and small builds run `make check`, the installed smoke tests
and the document regressions. Use the [field layout command](field-groups.md#source-and-binary-compatibility)
for offsets and protected access. To compare installed builds run

```sh
bash tests/master2/compare.sh "$BEFORE" "$PREFIX" "$PWD"
```

The two installed C headers, shared library SONAME
`libdjvulibre.so.21` and 2,857 dynamic symbol names and types match
the baseline. The static archives have the same 2,862 distinct name
and type pairs. There are 3,919 definitions instead of 3,920. One
duplicate weak definition of `GMapImpl<GURL, void *>::get_or_create`
disappeared from DjVuFile.o and is still present in DjVuDocument.o.
Old and new header/library combinations were checked on six bundled
documents with 219 pages. Windows coverage is limited to project
metadata. These runs do not establish native binary compatibility on
other platforms.
