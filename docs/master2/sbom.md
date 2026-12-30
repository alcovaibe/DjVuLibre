# Release dependency inventory and advisory review

Use [Syft](https://github.com/anchore/syft/releases) to inventory an actual
staged installation and export native JSON and CycloneDX. Use
[Grype](https://github.com/anchore/grype/releases) to compare the catalog
with known advisories. Install verified release binaries appropriate for the
build host from those release pages, review their checksums and record the
versions. Neither tool is linked into DjVuLibre. Do not pipe an unreviewed
remote install script into a shell.

```sh
syft version
grype version
# Refresh the advisory database explicitly while online.
grype db update
grype db status
work=$(mktemp -d)
# prefix is the staged output of the build under review, not the source tree.
python3 tests/master2/sbom.py "$prefix" "$work/sbom"
python3 tests/master2/sbom.py "$prefix" "$work/advisories" --scan
# If using the private codec build:
python3 tests/master2/sbom.py "$prefix" "$work/with-codecs" --codec-prefix "$codecs" --scan
```

The [driver](../../tests/master2/sbom.py) disables automatic version checks,
database refresh and external enrichment for those commands. Keep the report
directory private; for guaranteed offline execution run the tools on a
network-disabled host with a prepared database. It records versions, database
status, JSON inventories and advisory matches. A missing/stale database or a
failed scan is not a pass. An empty inventory is never sufficient for an
advisory review.

## Required reconciliation

C and C++ libraries compiled from source may be absent from an automated
catalog, especially static dependencies and distribution backports. An
inventory is not a complete dependency declaration. For each actual build:

- Record the Git revision, source-archive SHA-256, compiler versions,
  target architecture, configure arguments and enabled features.
- Enumerate shared-library imports from trusted release binaries
  (`readelf -d` on ELF, the existing PE inspection on Windows), and resolve
  them against the exact runtime environment, including indirect imports.
- Record the actual runtime JPEG, TIFF, zlib and other enabled library
  versions and distributions. For the [pinned codec profile](codecs.md),
  use the mandatory codec-check evidence and verified source hashes.
  Do not assume the pinned versions for every build.
- Compare those records with the SBOM. Add missing components and verified
  identifiers to the release inventory; record static/transitive dependencies
  even if scans missed them. Review a fresh known-advisory match using the
  actual vendor version and patch/backport status.
- Check every relevant target (Linux full/small, Windows, other delivered
  builds) independently. Archive the reconciled inventory, the source
  revision, database status and reviewed findings with private release
  evidence. Publish only the intended release inventory after review.

The script has no automatic severity-based patch or issue publication.
A match needs triage; zero matches do not establish security. The scanner
does not replace CodeQL, runtime regression tests or human dependency review.

The configuration was tested with mock Syft/Grype commands, including
empty-inventory rejection. No real SBOM or advisory scan was run for this change.
