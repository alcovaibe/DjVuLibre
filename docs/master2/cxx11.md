# C++11 migration and compatibility

The comparison starts at [1a542b9](https://github.com/alcovaibe/DjVuLibre/commit/1a542b977c4169a5a0ce1b0fe50959eaff83f47a).
The library, internal headers, tools and internal C++ tests now require
C++11 or later. A compiler already using a newer dialect keeps that mode.
On GCC 14.2 the old default was GNU C++17. The old source could also
build with an explicit C++98 or C++03 flag. Both older modes now fail
the configure test. MSVC v143 builds the C++11 sources in C++14 mode.

The public contract remains DjVuLibre 3.5.30, DDJVUAPI_VERSION 24,
Libtool 30:0:9 and Linux SONAME `libdjvulibre.so.21`. The C++11 migration preserved
both installed headers byte for byte. The later [MiniExp correction](#miniexp-integer-compatibility)
changes two inline implementations in `miniexp.h` and adds `<limits.h>`.
The installed `ddjvuapi.h` is unchanged.
Applications consuming those headers can continue to use their existing
compiler modes. Rebuilding code that includes private C++ headers needs
C++11. The former private `DjVuOverride.h` shim was removed. Use native
`override` when maintaining downstream subclasses. The change covers
121 implementation declarations and 170 declarations in 30 headers.

## Moving an application from upstream

Choose the migration path by looking at the headers and libraries used
to build the application. The fork at [1479d7a](https://github.com/alcovaibe/DjVuLibre/commit/1479d7ab63bdae13bd144bb60c0f54e4f5db2aeb)
already required C++11 internally. The public function signatures and
calling conventions remain the same.

| Application | Migration |
| --- | --- |
| Dynamically linked through `ddjvuapi.h` and `miniexp.h` | On Linux x86-64, test the existing binary with the new `libdjvulibre.so.21` in a separate prefix. The tested C11 and C++98 clients required no source changes or relinking. |
| Statically linked | Rebuild or relink with the new archive and its codec dependencies. A shared library replacement cannot update code already in the executable. |
| Built from source with the installed headers | Use `pkg-config --cflags --libs ddjvuapi` from the chosen prefix. The application's language mode can stay unchanged for the tested interfaces. |
| Uses internal C++ headers, subclasses or objects | Rebuild all modules together against the matching headers, configuration and C++ runtime, using C++11 or later. Do not mix objects from different private layouts. Review the [68 protected field paths](field-groups.md#source-and-binary-compatibility) if the application accesses them. |

The upstream tags tested were [3.5.28](https://github.com/alcovaibe/DjVuLibre/tree/release.3.5.28),
[3.5.29](https://github.com/alcovaibe/DjVuLibre/tree/release.3.5.29) and
[3.5.30.1](https://github.com/alcovaibe/DjVuLibre/tree/release.3.5.30.1).
They expose API 23. The fork exposes API 24. Code that checks for an
exact API version should check the minimum version it actually requires.
Guard the optional subpixel call with `#ifdef DDJVUAPI_HAS_SUBPIXEL`
when building against both sets of headers. A binary using that new
function also needs a library that exports it.

For a staged Linux check, set `prefix` to the candidate installation,
`old` to an independent installation of one of those tags and `app` to
a trusted client executable. Use the same architecture and runtime ABI.
Do not install over the system copy during this test.

```sh
python3 tests/master2/abi-check.py --from-api-23 "$old" "$prefix"
LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$app"
```

The [comparison](../../tests/master2/abi-check.py) uses the C compiler,
a C++ compiler, GNU binutils and `ldd`. For each original installation
it checks the SONAME, 152 non-mangled C symbols, 25 C++ MiniExp symbols,
and the sizes, alignment and field offsets of 16 C structures and unions.
It compiles the [reader](../../tests/master2/read.c) and a C++98 client
once against the original headers and library. Both run with each shared
library. It then rebuilds the same sources against the new installation.
All 219 page renders at 96 by 128 grayscale pixels matched across the
three combinations for each tag. The C++ client constructs and copies
a MiniExp variable containing an embedded NUL. The print and thumbnail
client is also linked with each old library and run with the fork.
The ordinary two-prefix check compares **all** exported definitions
between revisions of the fork and checks both installed headers as
described below.

### MiniExp integer compatibility

Existing applications can continue to load the shared library. Recompile
translation units that use `miniexp_number` or `miniexp_to_int` to pick up
the new inline code. A shared library replacement alone leaves previously
compiled inline instructions in place. Static users also need to relink
to get the change in `miniexp_double`.

On targets with a 32-bit `int`, integers from −536870912 to 536870911 fit
in a signed 30-bit payload. The two low tag bits are both one. Direct
`miniexp_number` construction still retains the low 30 payload bits for
other inputs. The encoder shifts an unsigned word and explicitly extends
the sign of that word to the width of `size_t`. In particular, the full
tag for −3 is the unsigned representation of −9, including the upper bits
on a 64-bit target. The decoder uses the complemented unsigned word for a
negative payload. It needs neither a signed right shift nor an out-of-range
conversion to `int`. See the [instrumented tests](sanitizers.md#miniexp-numeric-regressions).

The [ABI test](../../tests/master2/abi-check.py) requires identical installed
headers for comparisons within API 24, with one reviewed transition.
Only the exact ordered pair of SHA-256 digests for `miniexp.h` at
`eae819d` and the corrected header is accepted. A one-byte change to
either installed header fails the check. The test compiles the
[numeric client](../../tests/master2/miniexp-numbers.c) in C11 and C++98
with each header set, links against the old library and executes with
both libraries. It verifies the complete pointer value as well as the
number recovered on each side of the library boundary.

### Limits of the upstream comparison

The original Linux libraries each have 90 C++ symbol name and type pairs
absent from both 1479d7a and this revision. These include private codec
classes, the XML implementation, `MMRDecoder::scanrle` and older integer
cache setters. Check code that calls private methods directly. For
example, `scanruns` returns run lengths and cannot replace a call expecting
the old encoded RLE bytes without converting the result. The public C
decoder avoids the dependency on these methods.

As a separate source compatibility check, the same
[field client](../../tests/master2/field-groups.cpp) compiled with each
tag in C++98 and the fork in C++11. The original builds passed seven
groups and failed the last test for a positioned write beyond a gap.
Both fork revisions passed all eight. This example does not guarantee
binary compatibility for private C++ users.

The Windows checks used LLVM-MinGW. Clients using each of the three
original header sets linked with the new import library for x86, x64
and ARM64. A separate x64 executable linked against the 3.5.30.1 import
library had all 19 DjVuLibre imports available in the new DLL. All 141
names with the ddjvu, miniexp, minilisp and minivar C prefixes remained
available. Across the complete x64 export table, 93 names from that
upstream DLL were absent. This comparison checks imports by name only.
Native Windows execution, MSVC and other distribution builds remain
unverified.

### Private cache clients

The [fourth dependency review](dependencies.md#fourth-pass-after-75c0d6a)
tested clients compiled against the internal headers of each upstream
tag as well. On Linux x86-64 the annotation, IFF manager, IW44 and
string clients ran unchanged with their original library and with
the new library. That result applies to the tested operations only.

A subclass of `DjVuFileCache` needs a rebuild. The three original
headers declare `set_max_size(int)` and the class occupies 168 bytes
in the tested builds. Both 75c0d6a and this revision use
`set_max_size(long)` and a 176-byte class. With immediate binding, the
[cache client](../../tests/master2/cache-port.cpp) built against each
original fails to load with either revision of the fork. An alias for
the setter alone would leave the wrong object size.

Recompile every module that allocates, derives from or accesses this
internal class using the same fork headers and configuration. The same
client source passed after recompilation with C++11. Ordinary calls
with integer arguments need no edits. A pointer to the setter must use
the current `long` parameter type. Applications using only the two
installed headers do not depend on this private class.

### C++11 build cleanup after 1479d7a

Autoconf no longer probes built-in bool, typename, member templates,
namespaces or legacy include names separately. The build uses native
C++ exceptions and rejects `-fno-exceptions` at configure time. The
compatibility macros for catching and rethrowing `GException` remain.
Standard headers provide integer types and the new handler. The two
throw-only helpers use `[[noreturn]]` and deallocation uses `noexcept`.
The experimental `NEED_DJVU_MEMORY` configuration requires an external
`DjVu.h` and was not tested.

Keep the historical release and debug namespace choices and the MSVC
container representation. These affect C++ names and layouts. Release
builds passed in C++11, and a C++17 debug build without JPEG or TIFF
passed `make check`. Explicit C++98 and C++03 library configurations
were rejected. The C++98 client test uses GCC's normal `-std=c++98`
mode. Strict `-pedantic-errors` in that mode still rejects the trailing
enumerator commas in the installed header.

## Why some exports need explicit references

Compilers can inline a member completely and omit the external definition.
The old build exported some of those definitions. Comparing only the two
installed headers would miss changes visible to an existing C++ binary.

* [LegacyExports.cpp](../../libdjvu/LegacyExports.cpp) instantiates local
  references to the original member types. On GCC/ELF, eight destructors
  account for 16 weak symbols in the C++98 build. Only the unused reference
  helpers disable optimization. The library still optimizes the members
  and ordinary callers.
* LLVM-MinGW emits a different set of methods and constructors. The
  compatibility unit also covers that set. The [codec refactoring](complexity.md#second-pass-at-90b442b)
  inlined the remaining calls to `ZPCodec::decoder(BitContext &)` on all
  three targets. A typed reference retains that overload in the DLL.
  The two translation-unit-local
  pool types and string factory instantiations stay with their definitions
  in DataPool.cpp and GString.cpp. The helpers do not call into live
  document processing.
* On Windows, DjVuMemoryPort::inherits has an out-of-line definition in
  the DLL. This ensures that an application constructing the port can
  import its virtual table. The page-operations test exercises this link.

These checks are compiler- and configuration-specific. Repeat them when
changing optimization, visibility, link-time optimization, compiler,
standard library or target. Keep the existing C++ runtime ABI setting.

## Reproduce the comparison

Use the [full Linux prerequisites](README.md#stage-1-build-and-packaging-checks)
and GNU binutils. Start in the repository root with a fresh environment.
Use a path without spaces. The old build uses the installed system codecs.

```sh
set -eu
src=$PWD
base=$(mktemp -d)
mkdir "$base/src" "$base/build"
git archive 1a542b977c4169a5a0ce1b0fe50959eaff83f47a | tar -xf - -C "$base/src"
(cd "$base/src" && NOCONFIGURE=1 ./autogen.sh)
(
  cd "$base/build"
  CXXFLAGS=-std=c++98 "$base/src/configure" --prefix="$base/old"
  make -j4 check
  make install
)
bash "$base/src/tests/master2/smoke.sh" "$base/old" "$base/src" full
```

Build the candidate following [the pinned codec instructions](codecs.md#linux)
in the same shell, retaining `$base`, `$work`, `$prefix` and the library
search path. The full-profile `make check` builds an API client that
transfers context ownership, checks the callback type and checks binary
strings with embedded zeroes. It also checks the codec versions and
[TIFF strips](tiff-types.md). The minimal profile runs the API client
without codec dependencies.

```sh
python3 tests/master2/header-matrix.py --check > "$work/headers.json"
python3 tests/master2/abi-check.py "$base/old" "$prefix" --layout "$base/src" "$work/full"
bash tests/master2/compare.sh "$base/old" "$prefix" "$src"
for mode in c++98 c++03; do
  mkdir "$work/reject-$mode"
  (
    cd "$work/reject-$mode"
    if CXXFLAGS="-std=$mode" "$src/configure" > log 2>&1; then exit 1; fi
    grep 'requires C++11 or later' log
  )
done
```

For static comparisons, build and install both revisions with
`--disable-shared --enable-static --without-jpeg --without-tiff --disable-xmltools --disable-desktopfiles`
in separate build directories and pass both prefixes to
`python3 tests/master2/abi-check.py --static OLD NEW`. The static test
compares distinct defined names and types. The dynamic test additionally
compares SONAMEs and runs C11 and C++98 programs linked once against
the baseline, checking which DSO the loader selects. The optional GCC
layout check compares the actual DJVU virtual tables, sizes and alignments
in a common configuration. The [field layout test](field-groups.md)
also checks individual offsets and 68 protected member paths.

For each LLVM-MinGW target, use the matching baseline DLL and invoke
`python3 tests/master2/windows-pe.py ARCH BIN READ_EXE --baseline OLD_DLL`.
See [cross-compilation](windows-build.md) and [ARM64](windows-arm64.md).
Use export names for comparison. Import ordinals are not a stable
interface of these automatically exported DLLs.

### Legacy zone and pixmap calls

The two private OCR stream methods and the initializer of the internal
pixmap encoder were visible in the shared library at `8729e8a`. Existing
binaries can still refer to these symbols. The new codec paths no longer
call them. The updated library provides all three entry points without
changing the installed headers or virtual dispatch.

`DJVU_LEGACY_ITANIUM_X64` in [DjVuGlobal.h](../../libdjvu/DjVuGlobal.h)
selects the adapters for a namespaced Linux x86-64 LP64 build using ELF
and the GNU C++ ABI. For these non-virtual functions returning void,
the first pointer carries the original object. The remaining arguments
retain their types and order, including the by-value mask. The assembler
labels bind the functions to the old C++ symbol spellings. There are no
handwritten instructions. On other targets the compiler emits the
original member calls. Keep that fallback unless the target calling
convention and old client binaries have been checked.

The shared-library `--layout` check above compiles three extra programs
against the original source tree and links each once against the old
library. Use the original C++98 tree for the first layout argument.
The test checks the unresolved references with `nm`, confirms the loaded
library with `ldd`, then runs each program against both installations.

* The C++98 [zone client](../../tests/master2/zone-io.cpp) uses
  `-fno-access-control` only for this test of formerly private calls.
  It supplies explicit parent and sibling pointers as well as a root.
* The C++11 pixmap client compiles the original nested class declaration
  from `IW44EncodeCodec.cpp`. It reinitializes one encoder with each of
  four chroma modes, with and without a mask. Each run compares the
  encoded bytes and rendered pixels. The two outputs matched across
  all eight calls, totaling 1,800 bytes per library.

### Legacy annotation calls

At `76764cb` ten private methods in `DjVuANT` mentioned `GLParser`.
Old programs can import those methods even though the parser itself
is defined in [DjVuAnno.cpp](../../libdjvu/DjVuAnno.cpp). New reads
use the same decoder for a fresh annotation and a merge.

On the Linux x86-64 ABI selected above, the nine static methods retain
their original parameter and result types. This lets the compiler
handle caller-provided storage for lists, maps and strings. The remaining
method, `decode(GLParser &)`, returns void and receives the annotation
object first. The same source keeps ordinary member definitions on
other targets. No data member or virtual function changed.

The [ABI test](../../tests/master2/abi-check.py) extracts the old parser
declaration and compiles a C++98 caller with the old annotation header.
The test requires all ten imports, calls every accessor, removes two zoom
records and checks the resulting default. It runs the same executable
against both libraries and compares the serialized annotation. This
covers the calling convention as well as the exported names.

## Results on 30 December 2026

| Check | Baseline | C++11 |
| --- | ---: | ---: |
| Linux full native checks | 18 | 21 with the pinned codec check |
| Linux minimal native checks | 17 | 18 |
| Installed smoke groups, full and minimal | 20 + 16 | 20 + 16 |
| Other regression runs, full and minimal | 21 + 16 | 21 + 16 |
| Shared library names and types, explicit C++98 baseline | 2,864 | 2,864 |
| Distinct static definitions, explicit C++98 baseline | 2,867 | 2,867 |
| LLVM-MinGW x86 DLL names | 3,022 | 3,052 |
| LLVM-MinGW x64 DLL names | 3,023 | 3,053 |
| LLVM-MinGW ARM64 DLL names | 3,025 | 3,055 |

Linux x86-64 used GCC 14.2. The earlier default GNU C++17 library
exported 2,848 names and types. All remained available. The comparison
found identical tables for 72 virtual classes and matching sizes and
alignments for 262 DJVU types in C++11 and C++17. The 38 public header
probes passed. Old C++98 and new C++11 and C++17 internal clients ran
against both libraries. The grayscale thumbnails and extracted text
of six bundled documents covering 219 pages matched. No file format,
public callback or library version changed.

LLVM-MinGW UCRT 20261215 cross-built the DLL, 17 tools and a separate C
client for each target. x86 and x64 omitted the optional codecs. Both
ARM64 DLL comparisons used the updated codecs. Each candidate retained
every baseline export name. The 30 extra exports per target include
compiler-generated C++ members and the memory port virtual table.
The ARM64 kit verifier resolved 1,095 packaged imports. The cross-build
logged Libtool path conversion messages for uninstalled launchers and
Clang warnings including ignored dllimport attributes. The installed PE
checks passed. Native Windows execution, MSVC ABI and Qt deployment
remain unverified. These measurements do not certify every external
C++ subclass or every toolchain.

[Analysis versions and commands](analysis-tools.md) describe the checks.
The five CodeQL maintainability queries reported the same 74 classes
above ten dependencies. The four enabled clang-tidy rules reported zero
diagnostics. The [PDF follow-up](tiff-types.md#pdf-directory-diagnostics-after-the-c11-migration)
records both libtiff diagnostics, their fixes and the all-page comparison.

## Shared JB2 reading order

The follow-up to [342f1ab](https://github.com/alcovaibe/DjVuLibre/commit/342f1abffb34a3cd216c6f1f2a77c376ad2e2308)
moves the three copies of the connected-component ordering algorithm in
`cjb2`, `cpaldjvu` and `csepdjvu` into a [private tool header](../../tools/reading-order.h).
Each encoder retains its own descriptor and run types. Automake and the
three Visual Studio projects include the header. No installed header,
library source, format identifier or command-line option changed.

### Algorithm and storage

1. Return immediately for fewer than two regular components. Copy only
   the regular prefix into a local vector. The special suffix stays in
   place. The vector and a reusable vector of lower edges release their
   storage on both normal return and exception unwinding. Previously a
   failed second allocation could leave the first array allocated.
2. Sort by descending top, ascending left edge and ascending first run.
   The first run breaks geometric ties because populated components own
   disjoint nonempty ranges of runs.
3. Starting with the topmost component, gather candidates whose top pixel
   reaches the running lower edge and lies within `max(32, width / 40)`
   pixels of the first top. In DjVu coordinates the top pixel is
   `ymax - 1`. A single candidate forms a line by itself.
4. For multiple candidates use `std::nth_element` in descending order at
   index `(count - 1) / 2`. This selects the upper median for an even
   count. The old comparator also sorted descending despite its name.
   Re-evaluate the line against this median across all remaining
   components. Sort the resulting line by ascending left edge, descending
   top and ascending first run.
5. Copy the ordered descriptors back and update the component ID on
   each of their runs. Color and other encoder-specific fields travel
   with the descriptor. The image data stays in its original storage.

Temporary storage is linear in the regular component count. The median
step needs only one ranked value. No performance gain is assumed.

### Required checks and comparison

On native builds `make check` runs the [C++ test](../../tests/master2/reading-order.cpp)
for even medians, equal edges, page width, multiple runs, colors and the
special suffix. The [command-line test](../../tests/master2/build-check.sh)
encodes six staggered marks on two lines in PBM, PPM and R4 form. It
compares the decoded masks and the 26-byte Sjbz payload from `342f1ab`.
Skipping the sort in each old encoder left the mask unchanged and
failed the payload comparison. Review the reference bytes if a future
change intentionally alters the JB2 representation.

For a larger comparison, install the reference and candidate with the
same options and codec libraries. Run from the repository root. The
[generator](../../tests/master2/reading-order.py) needs Python 3 and the
two installations. It writes temporary inputs and removes them on exit.

```sh
python3 tests/master2/reading-order.py "$OLD_FULL" "$NEW_FULL"
python3 tests/master2/reading-order.py "$OLD_SMALL" "$NEW_SMALL"
python3 tests/master2/abi-check.py "$OLD_FULL" "$NEW_FULL"
python3 tests/master2/abi-check.py --static "$OLD_SMALL" "$NEW_SMALL"
python3 tests/master2/windows-build.py
```

The Linux x86-64 comparison used GCC 14.2 and C++11. All 29 inputs per
encoder passed in each profile, including empty and single-mark pages,
color changes, coincident edges, subdivision boundaries, different page
widths and seeded multiline inputs. All 174 pairs of complete DjVu files
matched byte for byte. The decoded masks or RGB foregrounds matched both
the reference output and the generated source. An additional local check
compared 20,000 generated descriptor sequences and their run IDs with
the old cjb2 routine. All matched.

| Native checks | 342f1ab | After both changes |
| --- | ---: | ---: |
| Full build with pinned codecs | 21 | 24 |
| Minimal static build | 18 | 20 |
| Installed smoke groups | 20 + 16 | 20 + 16 |
| Shared library names and types | 2,864 | 2,864 |
| Distinct static definitions | 2,867 | 2,867 |

The public header matrix passed all 38 probes. C11 and C++98 clients ran
against both shared libraries. The earlier GCC layout comparison against
`1a542b9` still matched for 72 virtual tables and 262 class layouts in
C++11 and C++17. The optional standalone `-Wall -Wextra -Werror` probe
encountered unused parameters in the existing GContainer.h and
GSmartPointer.h. The reading-order test passed with `-Wall -Werror`.
The project flags and warning policy are unchanged.

Clang-tidy 23.1.8 reported zero diagnostics across 80 translation units
under the four configured rules. ShellCheck passed four scripts. Lizard
counted 3,514 functions, 158 above complexity 15 and a maximum of 111.
The shared line and ordering functions scored 7 and 10. The PDF image
and tile routines dropped from 77 and 57 to 65 and 46. These numbers
cover the source tree, including conditional code.

LLVM-MinGW cross-builds produced the DLL, 17 utilities and a C client
for x86, x64 and ARM64. All DjVuLibre imports in those binaries resolved
against the matching DLL. Export names matched the C++11 baseline, with
3,052 on x86, 3,053 on x64 and 3,055 on ARM64. Only the ARM64 profile
included the optional codecs. The 21 MSVC project manifests passed
the structural checks. Existing Windows warnings include Libtool path
conversion for uninstalled launchers, ignored DLL attributes and three
size-format warnings in TIFF allocation diagnostics on ARM64. Native
Windows execution and MSVC compilation remain outstanding.
