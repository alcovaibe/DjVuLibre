# Grouping related fields on master2

31 December 2026 · [Build guide](README.md) · [Starting revision ec464d8](https://github.com/alcovaibe/DjVuLibre/commit/ec464d858c42f09eee99ed77cb991b0e635c9014)

CodeQL reported seven types with more than 15 direct fields in the
full Linux build. The recommendations concern how state is organized.
Most of these values are necessary. Group related data in place and
keep the ownership and lifetime of the underlying objects unchanged.

The installed headers are `ddjvuapi.h` and `miniexp.h`. The C++ headers
in this review are internal to the source distribution. When testing
an existing C++ client, compile it against the original headers and run
the same executable with each shared library.

On native builds `make check` runs the in-memory cases in
[field-groups.cpp](../../tests/master2/field-groups.cpp). The examples
below use a configured build directory `BUILD`, an unmodified source
snapshot `BASE` of ec464d8 and the current source root as working directory.

## PostScript booklet options · 17 to 13

`DjVuToPS::Options` stores the booklet mode, sheet limit, alignment,
fold and per-sheet adjustment together. The limit rounds up to four
pages. The adjustment is in thousandths of a point. The test checks
defaults, independent copies, signed alignment, ignored negative
settings and rounding on either side of half a point.

## DataPool · 19 to 15, then 12

`read_state` distinguishes EOF, a request to stop every reader and a
request to stop only blocked readers. `range` records the sequential
append position, start in the backing source and known length. The
group constructors replace two copies of the initialization logic.
The existing reader and trigger locks retain their scopes.

The test overwrites one byte, appends sequentially, counts a range
callback, reads a bounded view after EOF and exercises both stop modes.

## ZPCodec · 17 to 14

The four arrays `p`, `m`, `up` and `dn` are columns of the same
256-state adaptation table. They keep their types and order under
`adaptation`. The optional bit counter adds one direct field. Inline
and out-of-line coding paths use the same table. The test round-trips
8,192 adaptive bits in each compatibility mode.

## JB2Dict::JB2Codec · 45 to 15

`cells` keeps each number-coder pointer next to its owning buffer and
resizes all three buffers together. The count stays before the group
to preserve alignment. `record`, `absolute`, `relative`, `placement`
and `bitmap` separate record state, number contexts, position history
and pixel contexts. The offset bit keeps its original reset behavior.

The native test encodes a repeated glyph on two rows and compares each
rendered row after decoding. Additional comparisons exercised inherited
dictionaries, two number-coder resets and the two ZP compatibility
modes. The encoded bytes matched the original implementation.

## DjVuDocument · 28 to 15

`properties` describes document type, conversion flags and cached URL
names. `services` keeps the borrowed cache and the retained default port
side by side. `legacy` holds old-style directories and the first page name.
The temporary NDIR file is released after reading its directory.
`pending` keeps each queue next to its lock. `worker` retains the
document throughout initialization. The built-in `DjVuDocEditor` uses
the updated protected paths.

The optional two-page example checks flags on a new document and
round trips through URL and ID for both pages. Supply the example
explicitly so a build with reduced decoder limits can still run the
in-memory checks.

```sh
"$BUILD/tests/master2/field-groups" "$PWD/doc/lizard2002.djvu"
```

## DjVuFile · 32 to 15

The fourteen public page components remain members of `DjVuFile`.
`state.source` describes the input, `state.includes` owns the include
list and its lock, and the private `state.decoder` holds the worker,
its data pool and lifetime reference. `state.events` keeps the default
port with the chunk and completion monitors. The optional
two-page test also decodes in reverse order, checks file status and
public dimensions, and toggles the modified flag.

### Source and binary compatibility

External subclasses that reach into the internal protected fields of
`ZPCodec`, `JB2Codec`, `DjVuDocument` or `DjVuFile` must update those
member paths when rebuilding. The [layout probe](../../tests/master2/field-layout.py)
prints the complete migration map. Public method signatures, public
fields and base classes are unchanged.

Run `python3 tests/master2/field-layout.py --paths` from the source
root for all 68 protected paths. Change the receiver's member expression
inside the subclass. Leave unrelated locals and public methods alone.
For example, the expression `this->inc_files_list` becomes
`this->state.includes.files`. Keep using the associated lock, now
`this->state.includes.lock`.

| Subclass of | Moved fields | Examples of the new paths |
| --- | ---: | --- |
| `ZPCodec` | 4 | `adaptation.p`, `adaptation.dn` |
| `JB2Dict::JB2Codec` | 36 | `cells.bitcells`, `record.refinementp`, `absolute.abs_loc_x`, `relative.rel_size_x`, `placement.last_left`, `bitmap.bitdist` |
| `DjVuDocument` | 18 | `properties.type`, `services.cache`, `legacy.directory`, `pending.thumbnails`, `worker.thread` |
| `DjVuFile` | 10 | `state.source.url`, `state.includes.files`, `state.anno_lock`, `state.chunks_number` |

The layout command below first compiles C++11 subclasses against both
sets of headers with access control enabled. Each subclass must reach
every listed member. The separate offset check also covers private
members. The installed C headers require no migration.

Run the following on Linux with GCC for each configured build. The
probe compiles two small executables with the same configuration. It
compares 210 member offsets and sizes and checks the size and alignment
of seventeen types and the derived editor. The [fifth dependency review](dependencies.md#fifth-pass-after-aeb6b0d)
added nine checks to the original 158. They cover the bookmark lock
and list in `DjVmNav`, five fields in `DjVuNavDir` including both page
lookups, and both file indexes in `DjVmDir0`. The
[sixth review](dependencies.md#sixth-pass-after-1db94a1) adds 27 more
checks. They cover the two polygon axes and three scalar fields in
`GMapPoly`, five dictionary fields, four JB2 image fields and the
thirteen MMR fields, including both scanline buffers and the bit input.
The [seventh review](dependencies.md#seventh-pass-after-3f9930c) adds
16 fields in four types. The five reader and trigger fields of `DataPool`
were already covered. The new paths are listed below.

| Type | In-place storage | Members checked in the type |
| --- | --- | ---: |
| `DataPool` | `readers.list`, `readers.lock`, `triggers.list`, `triggers.lock`, `triggers.callback_lock` | 19 |
| `DjVuMemoryPort` | `bindings.lock`, `bindings.map` | 2 |
| `DjVuPortcaster` | `registry.lock`, `registry.routes`, `registry.ports`, `registry.aliases` | 4 |
| `DjVmDir` | `indexes.pages`, `indexes.by_name`, `indexes.by_id`, existing lock and file list | 5 |
| `DjVuPalette` | `hist.entries` and `pmap.entries` plus existing color data, mask and palette | 5 |

These private storage changes leave the 68 protected paths above intact. Private access is
enabled only for the offset probes.

```sh
python3 tests/master2/field-layout.py "$BASE" "$BUILD"
```

## T2P · 83 to 13

The converter embeds eight groups in its existing allocation. They
cover options, input tags, page geometry, color, compression, metadata,
PDF objects and output callbacks. No group has more than 14 fields.
The unused `tiff_referenceblackwhite` array was removed. `T2P` is
private to `tools/tiff2pdf.c` and never crosses the library boundary.

The TIFF test retains the multi-strip JPEG pixel and marker checks.
All 16 conditional combinations of JPEG, old JPEG, Group 4 and ZIP
support compiled. In 66 additional cases, including rotated ICC input,
two-page documents and separate JPEG tables, complete PDFs with a fixed
creation date and converter diagnostics matched ec464d8.

```sh
python3 tests/master2/switch-tiff.py "$BUILD" --baseline "$BASE"
```

## Separate fix for out-of-order DataPool writes

On ec464d8, writing `ab`, placing `ef` at offset 4 and appending `cd`
left just `abcd`. The gap-padding path registered the tail without
writing its bytes. The regression test also failed before filling the
gap when reading offset 4 directly.

Both paths now write the payload under the data lock before registering
its range. The zero padding stays unavailable to readers and callbacks
until real data arrives. The positioned write leaves the sequential
cursor unchanged. The test checks the tail immediately, checks both
callbacks fire once at the expected times and verifies `abcdef` and a
length of six at EOF.

## Integration results on Linux x86-64

CodeQL CLI 2.27.7 and `codeql/cpp-queries` 1.10.2 analyzed fresh
full builds with the same [five quality queries](../../tests/master2/quality.qls).
The count went from 84 to 77. All seven `cpp/class-many-fields`
recommendations disappeared. There were no long switch, complex
condition or cyclomatic complexity results. The suite and its thresholds
are unchanged. This run covers maintainability only.

The same 77 declarations still have high dependency counts. Introducing
the internal groups changed the number of types counted as dependencies
in six existing reports. No new type crossed that threshold.

| Type | ec464d8 | After |
| --- | ---: | ---: |
| FCPools | 18 | 19 |
| DataPool | 42 | 44 |
| DjVuDocEditor | 86 | 88 |
| DjVuDocument | 94 | 95 |
| DjVuFile | 68 | 73 |
| JB2Codec | 30 | 35 |

Both full and small builds passed `make check`, their 20 and 16 smoke
groups respectively and the layout probes. The installed headers and
all 2,857 defined dynamic symbol names and types matched. The SONAME
remains `libdjvulibre.so.21`. The static archive kept every existing
symbol and gained two weak destructor entries for the internal JB2
`NumberCells` group. A client compiled with the previous headers also
ran against the new static archive.

A C++ client built with each header set read the six bundled documents
with each shared library. All four combinations produced matching
dimensions, file sizes and chunk counts across 219 pages. Rendered PGM
and text hashes also matched the baseline. All 38 header probes passed.
The Windows check covered project metadata only. No native Windows
binary test was performed.
