# Downloading the exact source for release.3.5.27.1

[Issue #30](https://github.com/alcovaibe/DjVuLibre/issues/30) asks for HTTP
access to a specific Git revision. The mirror serves a
[tar.gz archive pinned to the full commit ID](https://github.com/alcovaibe/DjVuLibre/archive/4e04145b823ed77a5435fa3dd25e44165a1c7a3c.tar.gz).
Downloading it requires no Git checkout or account.

| Field | Verified value |
| --- | --- |
| Mirrored tag | `release.3.5.27.1` |
| [Commit](https://github.com/alcovaibe/DjVuLibre/commit/4e04145b823ed77a5435fa3dd25e44165a1c7a3c) | `4e04145b823ed77a5435fa3dd25e44165a1c7a3c` |
| Git tree | `654fa10a01f0f77648f2b30f19eec006cdc0c707` |
| Commit time | 2015-04-02 19:51:53 UTC |
| Files | 333 including 10 executable files |
| Download checked on 2026-12-30 | HTTP 200, 3,232,631 bytes |
| SHA-256 of that download | `e92c0bf79ba2936f34c303b9fab931f947c8461d90b34d0550c7486e940d930b` |

This is a source snapshot. It includes the original `COPYING`, `COPYRIGHT`
and file notices. The tag suffix differs from the version in `configure.ac`,
which still declares 3.5.27. The tree includes `autogen.sh` and omits the
generated `configure` script. A maintainer's distribution tarball can include
generated files and has its own checksum. No release or tag is created here.

## Download and verify

For verification run these commands from a `master2` checkout that already
contains the commit. The helper uses Git and Python 3.8 or newer. It reads
Git objects directly, leaving the index, checkout and refs alone.

```sh
set -eu
sha=4e04145b823ed77a5435fa3dd25e44165a1c7a3c
work=$(mktemp -d)
curl --fail --location --proto '=https' \
  "https://github.com/alcovaibe/DjVuLibre/archive/$sha.tar.gz" \
  --output "$work/github.tar.gz"
python3 tests/master2/source-snapshot.py "$sha" --verify "$work/github.tar.gz" \
  > "$work/github.sha256"
cat "$work/github.sha256"
```

If the local clone has the tag, `git rev-parse 'refs/tags/release.3.5.27.1^{commit}'`
should print the pinned ID. A clone without the tag can still verify the
archive if it has the commit, tree and blobs. Keep the ID independent of
the downloaded archive.

The check requires a single `DjVuLibre-<commit>` directory and the Git commit
comment in the tar header. It compares all paths, file types, sizes, contents,
executable flags and commit timestamps, including the directory entries.
It accepts Git archive modes with or without group write permission. It reads
through the gzip trailer without unpacking files on disk. A duplicate,
unexpected or missing member fails verification. This helper targets the
regular files and directories in this repository. It rejects symlinks,
submodules and snapshots with exported contents that differ from Git blobs.

## Create and check a local copy

With the same variables, the following commands also work offline.

```sh
python3 tests/master2/source-snapshot.py "$sha" --create "$work/local.tar.gz" \
  > "$work/local.sha256"
sha256sum --check "$work/local.sha256"
```

The helper calls `git archive`, sets the gzip timestamp to zero and omits
the local filename from the gzip header. It refuses to overwrite an existing
archive. It prints a checksum only after verifying the newly written file.
Keep the checksum alongside the corresponding artifact for later comparison.

[GitHub can regenerate compressed archives](https://docs.github.com/en/repositories/working-with-files/using-files/downloading-source-code-archives#stability-of-source-code-archives).
Local compression can also produce a different SHA-256. A changed checksum
means that the downloaded bytes differ. Verify the contents against the pinned
commit before accepting another copy. This comparison assumes a trusted local
Git history and does not authenticate a publisher's signature.
