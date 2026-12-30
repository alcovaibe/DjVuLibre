#!/usr/bin/env python3
"""Compare all three Automake archives with each other and a clean source checkout."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tarfile


def fingerprint(data, mode):
    return hashlib.sha256(data).digest(), bool(mode & 0o111)


def inventory(filename, name):
    files = {}
    with tarfile.open(filename) as archive:
        for item in archive:
            if {'.deps', '.libs'}.intersection(Path(item.name).parts):
                raise SystemExit(f'{filename}: build output in source distribution: {item.name}')
            if item.isdir():
                continue
            parent, _, path = item.name.partition('/')
            if parent != name or not path or path in files or not item.isfile():
                raise SystemExit(f'{filename}: unexpected member {item.name}')
            with archive.extractfile(item) as data:
                files[path] = fingerprint(data.read(), item.mode)
    return files


def compare(label, expected, actual):
    different = sorted(path for path in expected.keys() | actual.keys()
                       if expected.get(path) != actual.get(path))
    if different:
        raise SystemExit(f'{label}: missing, extra or changed files: {different}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('gzip', type=Path, help='path to the .tar.gz from make dist')
    gzip = parser.parse_args().gzip
    if not gzip.name.endswith('.tar.gz'):
        parser.error('expected a .tar.gz path')
    name = gzip.name[:-7]
    root = Path(__file__).resolve().parents[2]
    paths = subprocess.check_output(['git', 'ls-files', '-z'], cwd=root).decode().split('\0')
    tracked = {p: fingerprint((root / p).read_bytes(), (root / p).stat().st_mode)
               for p in paths if p}
    files = inventory(gzip, name)
    compare('source checkout', tracked, {p: files[p] for p in tracked if p in files})
    for suffix in ('bz2', 'xz'):
        other = gzip.with_suffix('.' + suffix)
        compare(other, files, inventory(other, name))
    print(f'PASS: {len(tracked)} tracked files, {len(files)} files per archive')
    print('Additional files:', ', '.join(sorted(files.keys() - tracked.keys())))


if __name__ == '__main__':
    main()
