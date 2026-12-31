# DjVuLibre downstream development

This is an independent fork maintained by alcovaibe. Work on `master2` and use it as the base for downstream reviews. The upstream authors retain credit for the original code. Keep the original copyright notices and the license supplied with each version.

## C++11 and codec migration

For applications built with upstream 3.5.28 through 3.5.30.1, start with
[the migration guide](cxx11.md#moving-an-application-from-upstream).
It distinguishes the installed API, static linking and private C++ headers.

Building the library requires a compiler in C++11 or a later mode. See
[the compatibility checks](cxx11.md) for the installed C headers, symbol
comparisons and the C++98 client. The [codec build](codecs.md) pins
libjpeg-turbo 3.2.2, libtiff 4.7.2 and zlib 1.4 for repeatable tests.
Use [the updated Windows build](windows-build.md) for MSVC and
[the tool setup](analysis-tools.md) for local analysis.
The [PDF checks](tiff-types.md#pdf-directory-diagnostics-after-the-c11-migration)
compare all pages across three export settings. The
[JB2 checks](cxx11.md#shared-jb2-reading-order) cover the shared C++11
sorter and compare output from the three encoders.

## Document text and compatibility

See [Reading document text as UTF-8](encoding.md) for recognized
encodings, BOM handling, legacy OCR offsets, validation and the
migration checks for the six sample documents.

## Branches and synchronization

- Only bring [SourceForge](https://sourceforge.net/p/djvu/djvulibre-git/) changes into branches with upstream names. Preserve existing history and tags. Keep the GitHub landing page already present on `master`.
- Check upstream heads, tags and the merge result before updating. An upstream change in a file maintained by the fork needs a separate review on `master2`.
- `sourceforge/mr-1` preserves an imported review. `docs/mirror-readme` records the landing page change. Neither is an upstream development branch.
- The [import of the 29 December 2026 changes](https://github.com/alcovaibe/DjVuLibre/commit/7bd1eab2401fe07a356f4fe1cf8d19e78768465b) applies three commits as one snapshot. The upstream tip was [e4aafc0](https://sourceforge.net/p/djvu/djvulibre-git/ci/e4aafc074c020b452555e0165e163da2a5f05875/tree/). All upstream files matched. Git ancestry differs, so compare both commit IDs and file trees.

## Track issues independently

The [review of the 50 open reports](open-issues.md) groups the work by component and records the evidence and next check for each item. It covers GitHub issues 2 through 51 as of 30 December 2026.

[Imported reports](https://github.com/alcovaibe/DjVuLibre/issues?q=is%3Aissue+label%3Asourceforge) carry the `sourceforge` label. The [register](issues.csv) maps each GitHub number to an upstream tracker and ticket. Its initial snapshot covers 530 tickets on 30 December 2026. A report's original author and dates are in the linked issue. Some security reports preserve metadata only.

Keep the upstream status and the local disposition separate. Update the source status and timestamp when upstream changes. For an existing report, record downstream work in the same row. Do not copy the report or close the archived ticket when fixing it locally. Reference it with a link in the change description. Record the tested commit in `verified_at_commit` only after a regression check passes.

For a new downstream problem, search [fork issues](https://github.com/alcovaibe/DjVuLibre/issues?q=is%3Aissue+-label%3Asourceforge) first. Use a title starting with `[master2]`, no `sourceforge` label, and include the revision, build profile, expected result and observed result. Avoid posting private documents or sensitive reproductions publicly.

| Local state | Meaning |
| --- | --- |
| archived | Historical record without an active local evaluation |
| external | Work belongs to another component, such as DjView |
| design, review, measure | Scope a feature, review the report or collect performance data |
| reproduced, partial, observed | Confirmed defect, partial match or observed limitation |
| not-reproduced | The tested sample passed. The original report remains open for review |
| review-advisory | Public advisory requiring downstream assessment |
| guarded | Downstream resource limit tested on valid samples. Upstream status and release review remain independent |
| upstream-change | An upstream change exists. Downstream verification is pending |
| verified | A fix was tested on the commit recorded in the last column |
| tested | Downstream implementation or regression case exercised within the scope of the linked work log |
| documented | Reference material checked against the archive inventory |
| cross-tested | Built and linked for the target architecture. Target OS execution is pending |
| wine-tested | The downstream Windows scenario ran under Wine. Native Windows acceptance is still pending |

P0 marks a release decision that needs resolution. P1 covers correctness, integration and packaging. P2 covers follow-up compatibility work. P3 covers longer-term requests. Priorities are local to this fork. A blank priority leaves a record outside the active queue.

The [P1 work log](p1.md) records the current Windows integration tests
and links to the regression checks for the four earlier changes.

See the [P2 work log](p2.md) for reproduction steps and platform coverage.

The [P3 work log](p3.md) covers the nine feature requests and their tests.

## Stage 1. Build and packaging checks

Use a clean checkout of `master2` and an empty build path without spaces. Keep external codec sources and local outputs out of the checkout when creating an archive. Automake includes the entire `win32` directory. The [Windows instructions](windows-build.md) cover Visual Studio, MinGW and the limits of cross-compilation.

On Linux, use GNU Make, Autoconf, Automake, Libtool, C and C++ compilers, pkg-config, GNU Coreutils, Python 3, Pillow, Poppler utilities, the JPEG and TIFF development packages, gzip, bzip2 and xz. The strict header matrix requires C23 and C++23 support, tested with GCC 14. Run from the repository root.

```sh
set -e
src=$PWD
work=$(mktemp -d)
NOCONFIGURE=1 ./autogen.sh
python3 tests/master2/header-matrix.py --check > "$work/headers.json"
python3 tests/master2/windows-build.py
for profile in full small; do
  mkdir "$work/$profile"
  prefix="$work/install-$profile"
  (
    cd "$work/$profile"
    set --
    if test "$profile" = small; then
      set -- --without-jpeg --without-tiff --disable-xmltools \
        --disable-desktopfiles --disable-shared --enable-static
    fi
    "$src/configure" --prefix="$prefix" "$@"
    make -j4
    make check
    make install
  )
  bash tests/master2/smoke.sh "$prefix" "$src" "$profile"
done
python3 tests/master2/cases.py "$work/install-full" "$src"
make -C "$work/full" -j4 distcheck
python3 tests/master2/check-dist.py "$work/full"/djvulibre-*.tar.gz
```

On native builds, `make check` reads a two-page file with the newly built `djvused` and checks a BZZ round trip before installation. The installed tests exercise all 219 pages of the six bundled DjVu documents. Both profiles check the length-aware string functions documented as API 24. The public header now advertises that level. The project version, library SONAME and callback function signature remain unchanged.

The header matrix checks both include orders and each header in isolation. Its six extra probes include the actual `void` callback setter type. The earlier probe tried to compile the obsolete return value from a comment. Without `--check` the matrix still reports observations for older revisions. The historical cases print observations including known failures. A zero exit from `cases.py` only confirms that the measurements completed. Compare installed shared builds with `bash tests/master2/compare.sh "$old_prefix" "$work/install-full" "$src"`.

`make distcheck` rebuilds from an archive, exercises installation and removal under temporary paths, then checks cleanup. Run the archive comparison from a Git checkout. It checks every tracked file against the working copy and compares contents and executable bits across gzip, bzip2 and xz. Review the additional files generated by Autotools before distribution.

For RPM packaging, put the gzip archive in the RPM sources directory and run `rpmbuild -ba djvulibre.spec` on a provisioned build host. The downstream package release includes `master2`. Review the package manifest and run an install and uninstall test on the target distribution before publishing.

### Check the downstream fixes

Use the installed prefixes from the build above. These checks fail on an
unexpected result. The small profile skips the TIFF cases and XML tools.

```sh
set -e
for profile in full small; do
  prefix="$work/install-$profile"
  python3 tests/master2/cli-regression.py "$prefix" "$profile"
  for name in palette document labels annotation; do
    python3 "tests/master2/$name-regression.py" "$prefix" "$src"
  done
done
prefix="$work/install-full"
python3 tests/master2/xml-regression.py "$prefix" "$src"
```

[Document examples](document-tools.md) include an optional searchable PDF
check with separate dependencies. The [Windows guide](windows-build.md)
covers x86, x64 and ARM64 cross-builds, PE inspection and offline QEMU
profiles. Booting firmware alone cannot verify a Windows application.
Follow the [package checklist](windows-packaging.md) on a disposable guest
before making installer claims.

### Decoder resource limits

See the [master2 P0 work log](p0.md) for per-decoder limits, compatibility
trade-offs, issue references and steps to repeat the boundary checks. Each
entry accompanies one implementation commit. The tests use small valid
documents under standard and deliberately reduced build-time limits.
The `guarded` state records the local protection. Reserve `verified_at_commit`
for a separately verified revision. Do not edit imported tickets.

### Limited Linux reader

Use a trusted Linux install and a local document. These examples send a
single page to standard output. The launcher caps virtual address space
at 256 MiB and CPU time at 30 seconds, respects any lower inherited limits
and disables core dumps. Adjust with `--memory-mib` or `--cpu-seconds`.

```sh
python3 tests/master2/limited-read.py "$prefix" text "$src/doc/lizard2002.djvu" --page 1
python3 tests/master2/limited-read.py "$prefix" pgm "$src/doc/lizard2002.djvu" > "$work/page.pgm"
```

The first page of all six bundled documents produced identical text and
grayscale output with and without these limits. Large legitimate pages may
exceed them. CPU time does not limit wall time. This wrapper provides no
sandbox. Its limits apply independently of the [library checks](p0.md).

For optional namespace isolation, see [the Linux sandbox reader](sandboxing.md).
It fails closed when the host does not support the required namespaces.

## Security checks before release

In addition to the CodeQL security-extended profile, use separate sanitizer
builds, staged dependency inventory and advisory review, and isolated
reader integration tests. These are local optional developer tools; they
require no Daybreak account, CI workflow or hosted report upload. The
configuration unit tests exercise the command construction and failure
handling with mock tools, not real library security coverage:

```sh
python3 tests/master2/security-tools-test.py
```

## Local sanitizer builds

Use the [ASan, UBSan and LSan driver](sanitizers.md) in a separate Linux build.
It executes the native regression checks without changing the shipped library.
The [MiniExp tests](sanitizers.md#miniexp-numeric-regressions) cover signed
integer tags and conversion of floating values. Recompile application code that calls
the [inline functions](cxx11.md#miniexp-integer-compatibility) to get the fix.

## Local static analysis

The [thirteenth dependency review](dependencies.md#thirteenth-pass-after-76764cb)
covers all five types that had twelve dependencies. `DjVuANT` and
`GUTF8String` each fell to eleven. All 25 findings remain open.
See the [old annotation caller](cxx11.md#legacy-annotation-calls)
and [regressions for IFF, XML and C messages](dependencies.md#preserving-exposed-types).

The [twelfth dependency review](dependencies.md#twelfth-pass-after-8729e8a)
covers the four classes that had eleven dependencies. The Linux x86-64
run went from 27 to 25 findings. See the [old binary tests](cxx11.md#legacy-zone-and-pixmap-calls)
and the [JB2 and polygon constraints](dependencies.md#why-two-findings-remain-open).

The [eleventh dependency review](dependencies.md#eleventh-pass-after-eae819d)
covers directory indexing, annotation output, document import and a
mixed IW44 session. The total decreased from 528 to 518 dependencies.
All 27 types still exceed ten in their declarations.

The [tenth dependency review](dependencies.md#tenth-pass-after-f6f71c3)
covers document loading and editing, file ranges, includes, palettes,
XML and message catalogues. Seven counts decreased. All 27 classes
remain above the threshold. See the [regression cases](dependencies.md#changes-and-mandatory-regression-cases)
and [compatibility results](dependencies.md#compatibility-checks-against-f6f71c3).

The [ninth dependency review](dependencies.md#ninth-pass-after-19e08e1)
covers directory indexing, batch deletion, OCR, annotations, JB2 and IW44.
It records the [regressions](dependencies.md#mandatory-tests-and-behavior-changes)
and the [limits on changing the four classes at eleven](dependencies.md#design-constraints).

The [eighth dependency review](dependencies.md#eighth-pass-after-2812364)
tracks the 27 locations from 2812364. Eleven counts decreased, with
all 27 still above ten. See the [benchmark instructions](dependencies.md#measuring-the-cost-of-each-operation)
for local timing and allocation measurements and the [verification results](dependencies.md#verification-scope)
for compatibility with 2812364 and upstream 3.5.30.1.

The [seventh dependency review](dependencies.md#seventh-pass-after-3f9930c)
tracks all 30 remaining locations from 3f9930c. Three reached ten or
fewer dependencies and 17 others improved. All 27 open locations exceed
ten in their declarations. The report lists the mandatory regressions,
header probes, ABI checks and cross-build results.

The [sixth dependency review](dependencies.md#sixth-pass-after-1db94a1)
measures the 13 closest partial reductions. Four reached ten dependencies
or fewer, eight improved and one kept the same count. The full quality
suite reported 30 locations at that revision. See the [UTF-8 migration tests](encoding.md#regression-checks)
when comparing older OCR and XML output.

The [fifth dependency review](dependencies.md#fifth-pass-after-aeb6b0d)
tracks all 50 locations. Sixteen reached ten dependencies or fewer and
23 others improved. The remaining 34 include the installed message
union. The report lists the mandatory regressions, compatibility limits
and measurements. Lizard found no function above 15 in 4,164 functions.

The [fourth Lizard pass](complexity.md#fourth-pass-at-6dcaf9e) brought
all 46 remaining functions within the review threshold. Lizard 1.26.2
counted 3,998 functions with a maximum CCN of 15. The report lists each
change, the mandatory tests and the compatibility checks.

The [fourth dependency review](dependencies.md#fourth-pass-after-75c0d6a)
records 65 findings before and 50 after, with 15 classes reaching ten
dependencies or fewer. It lists the added checks, the remaining classes
and [private cache migration](cxx11.md#private-cache-clients). The
[third review](dependencies.md#third-pass-after-1479d7a) covers the earlier
reduction from 76 to 65. The
[second review](dependencies.md#second-pass-after-5e861f0) documents
the earlier XML implementation symbol changes.

See the [field grouping review](field-groups.md) for the seven large types, tests and compatibility notes.

See the [long switch review](long-switch.md) for the follow-up to the 11 CodeQL recommendations and the regression checks.

Run the [analysis driver](../../tests/master2/analyze.py) from a trusted Linux
checkout of `master2`. It copies tracked working files, including edits and
staged additions, into a new private directory outside the checkout. It
does not copy untracked sources. The build scripts execute locally. No
hosted workflow, issue changes or report uploads are part of these commands.

```sh
work=$(mktemp -d)
python3 tests/master2/analyze.py "$work/all" -j 4
cat "$work/all/summary.json"
```

For a single tool use `--only` and a fresh output directory, for example
`python3 tests/master2/analyze.py "$work/ql" --only codeql`. Each tool
must be on PATH. The two compiler-based checks also need the Linux build
dependencies above. Use simple directory names without spaces.

| Tool and tested version | Scope | Output |
| --- | --- | --- |
| [CodeQL CLI](https://docs.github.com/en/code-security/concepts/code-scanning/codeql/codeql-cli) 2.27.7, C++ bundle with `codeql/cpp-queries` 1.10.2 (previously tested for quality) | [Five maintainability queries](../../tests/master2/quality.qls) and the standard [extended security suite](https://docs.github.com/en/code-security/concepts/code-scanning/codeql/codeql-query-suites) | `quality.sarif`, `security.sarif`, `database/`, `codeql.log`, `codeql-security.log` |
| clang-tidy 23.1.8 with `run-clang-tidy.py` and Bear 4.3.1 | Duplicate includes, redundant declarations, missing override specifiers and range-loop copies in sources and included headers | `compile_commands.json`, `clang-tidy.log`, `header-c++11.log`, `header-c++17.log` |
| Lizard 1.26.2 | Function metrics under `libdjvu`, `tools` and `xmltools` | `complexity.csv` with cyclomatic complexity in column 2 |
| ShellCheck 0.12.0 | `autogen.sh` and the fork's shell tests | `shellcheck.log` |

Use the standalone CodeQL distribution with its matching C++ pack.
`codeql resolve queries tests/master2/quality.qls` should list five queries.
The driver now also runs the built-in `cpp-security-extended.qls` suite
from the matching C++ query pack against the same compiled database. It
keeps the existing `codeql` summary counts for quality and adds separate
`codeql-security` counts for security. Review `security.sarif` locally;
a finding is not confirmation of a vulnerability. A clean report does not
establish that all code or build configurations are secure. The security
profile has not yet been run against the library in this change.
CodeQL and Bear trace separate clean compilations. This keeps the compiler
interception independent. Build logs and the database contain local paths
and source information. Keep the output private.

The driver exits nonzero on missing tools, failed builds or tool errors.
It writes `summary.json` after the selected tools succeed. The clang-tidy
run treats `modernize-use-override` diagnostics as errors. ShellCheck
also fails on findings. Other clang-tidy warnings, CodeQL results and
Lizard complexity above 15 are review items. The driver applies no
automated fixes. Compare runs using the same build options and versions.

### C++ override checks

Run both checks from the repository root with the full build described above.

```sh
make -C "$work/full" check
python3 tests/master2/analyze.py "$work/tidy" --only clang-tidy -j 4
```

Native `make check` runs two dispatch tests in both build profiles. They
work with `NDEBUG` and need no analysis tools.

* [override-dispatch](../../tests/master2/override-dispatch.cpp) exercises
  reads and seeks through `ByteStream` on copied, read-only and pooled data,
  BZZ block boundaries, encoder finalization and native string conversion.
* [header-dispatch](../../tests/master2/header-dispatch.cpp) checks
  rectangular, oval and polygonal annotations through `GMapArea`. It tests
  hit detection, copies, transforms and exported coordinates. It also checks
  that a wrapped IFF stream respects chunk lengths and padding.

The driver and direct clang-tidy invocations share the root
[.clang-tidy](../../.clang-tidy) configuration. The header filter includes
all non-system headers reached by the build. A missing override in an
included header fails the run. Use a C++11 or newer build for the main
scan. Conditional code is checked only when the build enables it.

The internal C++ declarations use native `override`. The two installed
headers expose the C interface independently of the library build mode.
Before tracing the build, the driver probes internal override declarations
in C++11 and C++17 modes, including the IW44 subclasses.
A temporary header with a deliberately missing override must then trigger
the expected error. This catches accidental removal of the header filter
or the error policy. Inspect the two header logs for compatibility failures
and `clang-tidy.log` for the main scan.

### Historical analysis before the C++11 migration

Compared with [47b220a](https://github.com/alcovaibe/DjVuLibre/commit/47b220adf087fbedeb956797966a56960f7f583f),
the full Linux x86-64 build with clang-tidy 19.1.7 went from 121 missing
overrides across 17 implementation files to zero in 79 translation units.
A separate scan including project headers found the same 170 additional
override sites on both revisions, counting each file, line, column and
rule combination once.
GCC virtual tables for the 17 files matched the baseline in C++98, C++11
and C++17. The installed headers and symbol lists matched in the full
shared and minimal static builds. Native Windows builds were not run.

The follow-up to [167262b](https://github.com/alcovaibe/DjVuLibre/commit/167262b13fddf8008587e4e2dd9ac6e6cadab218)
removed the redundant `<stdio.h>` from the Unix and OS/2 block in
[`GOS.cpp`](../../libdjvu/GOS.cpp). The unconditional include remains.
The four checks on the same 79 Linux translation units then reported zero
diagnostics in the implementation files.

### Header results against a67af7c

With header diagnostics enabled, [a67af7c](https://github.com/alcovaibe/DjVuLibre/commit/a67af7c2cac69338f95ec5de06a5b14df572867a)
had 170 unique missing overrides in 30 headers. Repeated inclusions
produced 2,933 diagnostics. The same full Linux build now reports zero
across the 79 translation units. All 62 active project headers were
included. `libdjvu/Template.h` is a documentation example.

The C++98 probe also exposed 16 redundant semicolons after declarations
and inline definitions. Each use of `DJVUEXTERNCAPI` now supplies its own
terminator in both C and C++. GCC 14 compiled the 30 affected headers
individually in C++98, C++11 and C++17 modes. The virtual tables, class
sizes and alignments in the combined header probe matched the baseline.
Linux x86-64 clients built with old and new headers passed with both
shared libraries. Native Windows builds were not run.

### First Linux measurements

The 30 December 2026 run used the full build on Debian 13. CodeQL
reported 77 class dependency findings, 7 field-count findings and 11 long
switch cases. clang-tidy covered 79 translation units and emitted 121
override suggestions and one duplicate include warning. Review conditional
includes on other platforms before removing them. Lizard counted 3,312
functions, 166 above complexity 15. The maximum was 117 in
`t2p_read_tiff_data` in `tools/tiff2pdf.c`. ShellCheck passed all four
scripts after changing the smoke test to pass compiler flags as arrays.

The follow-up run with the C/C++ changes in
[1dbf849](https://github.com/alcovaibe/DjVuLibre/commit/1dbf84948c8edeec8e936dec6dc1fd003603b8c0)
counted 3,318 functions. Counts above complexity 15, maximum complexity,
CodeQL, clang-tidy and ShellCheck totals were unchanged. Equal counts
alone cannot establish that the individual findings are identical.

The [switch follow-up](long-switch.md#integration-checks-against-46a91b3)
cleared the 11 long switches in the five-query CodeQL suite. The 77
dependency and 7 field-count results remain. The same series includes
a separate fix for multi-strip JPEG input in the TIFF to PDF converter.

## Release security inventory

Use the [local SBOM and advisory review guide](sbom.md) for each staged release,
including the actual build dependencies and codec configuration.

## Keep releases distinct

| Channel | Git tag | Release title |
| --- | --- | --- |
| [SourceForge archive](https://github.com/alcovaibe/DjVuLibre/releases?q=SourceForge) | Existing upstream tag, typically `release.3.5.x` | `DjVuLibre <version> (SourceForge archive)` |
| [Downstream builds](https://github.com/alcovaibe/DjVuLibre/releases?q=master2) | `master2-v<version>` on a tested fork commit | `DjVuLibre <version> (alcovaibe master2)` |

For each downstream release, identify the upstream revision, fork commit, changes, supported platforms, build dependencies and test results. Include corresponding source, original license notices and SHA-256 checksums. Never replace an archived asset or move an upstream tag. A Git tag alone does not establish that the author published a package.

### Get a pinned source snapshot

For an offline source copy of the exact reviewed revision, run the following
in a checkout containing the commit. Save the hash next to the file.

```sh
rev=$(git rev-parse --verify '1dbf84948c8edeec8e936dec6dc1fd003603b8c0^{commit}')
archive="$work/DjVuLibre-$rev.tar.gz"
git archive --prefix="DjVuLibre-$rev/" --format=tar.gz -o "$archive" "$rev"
sha256sum "$archive" > "$archive.sha256"
sha256sum -c "$archive.sha256"
```

A Git snapshot needs the bootstrap tools described above. For an Autotools
distribution with generated files, use the archives tested by `make distcheck`.
Keep the source commit with each artifact. The example pins the first five
fixes. Select a newer tested revision explicitly to include later work.
