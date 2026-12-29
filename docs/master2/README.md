# DjVuLibre downstream development

This is an independent fork maintained by alcovaibe. Work on `master2` and use it as the base for downstream reviews. The upstream authors retain credit for the original code. Keep the original copyright notices and the license supplied with each version.

## Branches and synchronization

- Only bring [SourceForge](https://sourceforge.net/p/djvu/djvulibre-git/) changes into branches with upstream names. Preserve existing history and tags. Keep the GitHub landing page already present on `master`.
- Check upstream heads, tags and the merge result before updating. An upstream change in a file maintained by the fork needs a separate review on `master2`.
- `sourceforge/mr-1` preserves an imported review. `docs/mirror-readme` records the landing page change. Neither is an upstream development branch.
- The [import of the 29 December 2026 changes](https://github.com/alcovaibe/DjVuLibre/commit/7bd1eab2401fe07a356f4fe1cf8d19e78768465b) applies three commits as one snapshot. The upstream tip was [e4aafc0](https://sourceforge.net/p/djvu/djvulibre-git/ci/e4aafc074c020b452555e0165e163da2a5f05875/tree/). All upstream files matched. Git ancestry differs, so compare both commit IDs and file trees.

## Track issues independently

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

## Local checks

Use a clean checkout, a private install prefix without spaces, and a Linux environment with GNU Make, Autotools, C and C++ compilers, pkg-config, GNU Coreutils, Python 3, Pillow, Poppler utilities and the JPEG and TIFF development packages. Run from the repository root.

```sh
prefix="$(mktemp -d)"
./autogen.sh --prefix="$prefix"
make -j4
make install
bash tests/master2/smoke.sh "$prefix" "$PWD" full
python3 tests/master2/cases.py "$prefix" "$PWD"
python3 tests/master2/header-matrix.py
```

The smoke suite checks the installed tools, C API and reference documents. Use `small` for a build without JPEG, TIFF and XML tools. The historical cases and header matrix print observations, including known failures. A zero exit from either probe only confirms that the measurements completed. Compare two dynamic installations with `bash tests/master2/compare.sh "$old_prefix" "$prefix" "$PWD"`. The scripts run locally and require no hosted workflow.

## Keep releases distinct

| Channel | Git tag | Release title |
| --- | --- | --- |
| [SourceForge archive](https://github.com/alcovaibe/DjVuLibre/releases?q=SourceForge) | Existing upstream tag, typically `release.3.5.x` | `DjVuLibre <version> (SourceForge archive)` |
| [Downstream builds](https://github.com/alcovaibe/DjVuLibre/releases?q=master2) | `master2-v<version>` on a tested fork commit | `DjVuLibre <version> (alcovaibe master2)` |

For each downstream release, identify the upstream revision, fork commit, changes, supported platforms, build dependencies and test results. Include corresponding source, original license notices and SHA-256 checksums. Never replace an archived asset or move an upstream tag. A Git tag alone does not establish that the author published a package.
