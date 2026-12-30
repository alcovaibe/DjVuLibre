#!/usr/bin/env python3
"""Create or check a DjVuLibre commit snapshot against local Git objects (#30)."""
import argparse
import gzip
import hashlib
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import zlib


GIT = ["git", "--no-replace-objects"]


def git(*args):
    return subprocess.check_output([*GIT, *args])


def inventory(commit, root):
    # Use the raw tree, so dropped files and export substitutions are detectable.
    members = {root: ("040000", None, 0)}
    for entry in git("ls-tree", "-rtzl", "--full-tree", commit).split(b"\0"):
        if not entry:
            continue
        metadata, name = entry.split(b"\t", 1)
        mode, _, oid, size = metadata.decode("ascii").split()
        if mode not in ("100644", "100755", "040000"):
            raise ValueError(f"unsupported Git mode {mode} for {name!r}")
        members[root + "/" + name.decode()] = (mode, oid, 0 if size == "-" else int(size))
    return members


def verify(path, commit, root):
    expected = inventory(commit, root)
    timestamp = int(git("show", "-s", "--format=%ct", commit))
    count = executable = 0
    with gzip.open(path, "rb") as stream:
        with tarfile.open(fileobj=stream, mode="r:") as archive:
            if archive.pax_headers.get("comment") != commit:
                raise ValueError("missing or different Git commit in tar header")
            for item in archive:
                if item.name not in expected:
                    raise ValueError(f"unexpected or duplicate path {item.name!r}")
                mode, oid, size = expected.pop(item.name)
                directory = mode == "040000"
                if item.type != (tarfile.DIRTYPE if directory else tarfile.REGTYPE):
                    raise ValueError(f"incorrect member type for {item.name!r}")
                permissions = (0o644, 0o664) if mode == "100644" else (0o755, 0o775)
                if item.mode not in permissions or item.mtime != timestamp or item.size != size:
                    raise ValueError(f"incorrect mode, timestamp or size for {item.name!r}")
                if not directory:
                    with archive.extractfile(item) as data:
                        if data.read() != git("cat-file", "blob", oid):
                            raise ValueError(f"content mismatch for {item.name!r}")
                    count += 1
                    executable += mode == "100755"
        # Also validate the gzip trailer, which can follow the tar end marker.
        while block := stream.read(65536):
            if block.strip(b"\0"):
                raise ValueError("unexpected data after end of tar")
    if expected:
        raise ValueError(f"missing member {next(iter(expected))!r}")
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(65536), b""):
            digest.update(block)
    print(f"PASS {commit} ({count} files, {executable} executable)", file=sys.stderr)
    print(f"{digest.hexdigest()}  {path}")


def create(path, commit, root):
    cmd = [*GIT, "-c", "tar.umask=0002", "archive", "--format=tar",
           f"--prefix={root}/", commit]
    target = path.open("xb")
    try:
        with target, gzip.GzipFile(filename="", fileobj=target, mode="wb", mtime=0) as output:
            with subprocess.Popen(cmd, stdout=subprocess.PIPE) as archive:
                with archive.stdout:
                    shutil.copyfileobj(archive.stdout, output)
                if archive.wait():
                    raise ValueError("git archive failed")
        verify(path, commit, root)
    except BaseException:
        path.unlink(missing_ok=True)
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("commit", help="full 40-character commit ID from a trusted source")
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--verify", type=Path, help="existing .tar.gz file")
    action.add_argument("--create", type=Path, help="new .tar.gz file, checked after writing")
    args = parser.parse_args()
    commit = args.commit
    if not re.fullmatch("[0-9a-f]{40}", commit) or git("cat-file", "-t", commit) != b"commit\n":
        parser.error("provide a full lowercase commit ID available in this repository")
    root = f"DjVuLibre-{commit}"
    if args.create:
        create(args.create, commit, root)
    else:
        verify(args.verify, commit, root)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, EOFError, zlib.error, tarfile.TarError,
            subprocess.CalledProcessError) as error:
        sys.exit(f"snapshot check failed: {error}")
