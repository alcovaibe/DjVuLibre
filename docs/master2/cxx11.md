# C++11 migration and compatibility

The comparison starts at [1a542b9](https://github.com/alcovaibe/DjVuLibre/commit/1a542b977c4169a5a0ce1b0fe50959eaff83f47a).
The library, internal headers, tools and internal C++ tests now require
C++11 or later. A compiler already using a newer dialect keeps that mode.
On GCC 14.2 the old default was GNU C++17. The old source could also
build with an explicit C++98 or C++03 flag. Both older modes now fail
the configure test. MSVC v143 builds the C++11 sources in C++14 mode.

The public contract remains DjVuLibre 3.5.30, DDJVUAPI_VERSION 24,
Libtool 30:0:9 and Linux SONAME `libdjvulibre.so.21`. The two installed
headers, `ddjvuapi.h` and `miniexp.h`, are byte-identical to the baseline.
Applications consuming those headers can continue to use their existing
compiler modes. Rebuilding code that includes private C++ headers needs
C++11. The former private `DjVuOverride.h` shim was removed. Use native
`override` when maintaining downstream subclasses. The change covers
121 implementation declarations and 170 declarations in 30 headers.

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
