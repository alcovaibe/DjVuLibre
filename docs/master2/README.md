# DjVuLibre downstream development

This is an independent fork maintained by alcovaibe. Work on `master2` and use it as the base for downstream reviews. The upstream authors retain credit for the original code. Keep the original copyright notices and the license supplied with each version.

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
| upstream-change | An upstream change exists. Downstream verification is pending |
| verified | A fix was tested on the commit recorded in the last column |

P0 marks a release decision that needs resolution. P1 covers correctness, integration and packaging. P2 covers follow-up compatibility work. P3 covers longer-term requests. Priorities are local to this fork. A blank priority leaves a record outside the active queue.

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

## Keep releases distinct

| Channel | Git tag | Release title |
| --- | --- | --- |
| [SourceForge archive](https://github.com/alcovaibe/DjVuLibre/releases?q=SourceForge) | Existing upstream tag, typically `release.3.5.x` | `DjVuLibre <version> (SourceForge archive)` |
| [Downstream builds](https://github.com/alcovaibe/DjVuLibre/releases?q=master2) | `master2-v<version>` on a tested fork commit | `DjVuLibre <version> (alcovaibe master2)` |

For each downstream release, identify the upstream revision, fork commit, changes, supported platforms, build dependencies and test results. Include corresponding source, original license notices and SHA-256 checksums. Never replace an archived asset or move an upstream tag. A Git tag alone does not establish that the author published a package.
