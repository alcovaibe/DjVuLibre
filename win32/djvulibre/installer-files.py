#!/usr/bin/env python3
"""Build a master2 NSIS installer from an isolated Windows staging directory."""
import argparse
import hashlib
from pathlib import Path
import os
import re
import struct
import subprocess
import tempfile

TREES = {"doc", "include", "plugins", "share"}
MACHINES = {"x86": 0x014c, "x64": 0x8664}
REQUIRED = {
    "COPYING.txt", "qt.conf", "djview.exe", "libdjvulibre.dll", "libdjvulibre.lib",
    "include/libdjvu/ddjvuapi.h", "include/libdjvu/miniexp.h",
    "djvulibre.nsi", "djvulibrelang-en.nsh", "djvulibrelang-ru.nsh",
    "djvulibrelang-es.nsh", "doc/djvulibre-book-en.djvu", "doc/djvulibre-book-ru.djvu",
    "doc/djvu2spec.djvu", "doc/djvu3spec.djvu", "doc/djvuchanges.txt",
    "doc/lizard2002.djvu", "doc/lizard2007.djvu",
}
RESERVED = re.compile(r"(?:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\..*)?", re.I)


def version(value):
    if not re.fullmatch(r"[0-9]+(?:\.[0-9]+){1,3}", value) or any(
            int(part) > 65535 for part in value.split(".")):
        raise argparse.ArgumentTypeError("Expected two to four numeric version components")
    return value


def check_machine(path, arch):
    with path.open("rb") as binary:
        header = binary.read(64)
        if len(header) == 64 and header.startswith(b"MZ"):
            binary.seek(struct.unpack_from("<I", header, 60)[0])
            if binary.read(6) == b"PE\0\0" + struct.pack("<H", MACHINES[arch]):
                return
    raise ValueError(f"Expected {arch} PE image: {path.name}")


def inventory(root, arch):
    runtime = f"vcredist_{arch}.exe"
    paths, seen, folders = [], set(), set()
    for path in sorted(root.rglob("*")):
        name = path.name
        rel = path.relative_to(root)
        key = rel.as_posix()
        if path.is_symlink() or getattr(path.lstat(), "st_file_attributes", 0) & 0x400:
            raise ValueError(f"Link or reparse point in staging area: {key}")
        if (re.search(r'[\x00-\x1f<>:"/\\|?*$]', name) or name.endswith((" ", "."))
                or RESERVED.fullmatch(name) or key.casefold() in seen):
            raise ValueError(f"Ambiguous or unsupported Windows path: {key}")
        seen.add(key.casefold())
        if path.is_dir() and rel.parts[0] in TREES:
            continue
        top = (len(rel.parts) == 1 and
               (name in REQUIRED or name == "COPYRIGHT.txt"
                or path.suffix.lower() in (".dll", ".lib", ".exe")))
        if (not path.is_file() or (not top and rel.parts[0] not in TREES)
                or name.lower() == "uninst.exe" or name.lower().endswith("setup.exe")):
            raise ValueError(f"Unexpected staged item: {key}")
        # A Microsoft redistributable bootstrapper may itself be a 32-bit program.
        if key != runtime and path.suffix.lower() in (".exe", ".dll"):
            if name.lower().startswith("vcredist_"):
                raise ValueError(f"Unexpected runtime installer: {key}")
            check_machine(path, arch)
        paths.append(key)
        for parent in rel.parents:
            if parent.parts:
                folders.add(parent.as_posix())
    missing = (REQUIRED | {runtime}).difference(paths) | TREES.difference(folders)
    if missing:
        raise ValueError("Missing package inputs: " + ", ".join(sorted(missing)))
    return paths, sorted(folders, key=lambda x: (x.count("/"), x))


def manifest(root, library, viewer, arch="x86"):
    paths, folders = inventory(root, arch)
    digest = hashlib.sha256(f"{library}/{viewer}\0".encode())
    for item in paths:
        digest.update(item.encode() + b"\0")
        digest.update(hashlib.sha256((root / item).read_bytes()).digest())
    product = ".".join((viewer.split(".") + ["0"] * 4)[:4])
    # Keep paths within the ordinary Win32 path limit, including subdirectories.
    max_root = 245 - max(len(item.encode("utf-16le")) // 2 for item in paths)
    if max_root < 3:
        raise ValueError("Staged paths are too long for this installer")
    result = [
        f'!define PACKAGE_ARCH "{arch}"',
        f'!define DJVULIBRE_VERSION "{library}"',
        f'!define DJVIEW_VERSION "{viewer}"',
        f'!define VI_PRODUCT_VERSION "{product}"',
        f'!define PACKAGE_ID "{digest.hexdigest()}"',
        f'!define MAX_ROOT {max_root}',
    ]
    for name, entries in (("PackageFiles", paths), ("PackageDirectories", folders),
                          ("RemoveDirectories", reversed(folders))):
        result.append(f"!macro {name} Action")
        for entry in entries:
            windows = entry.replace("/", "\\")
            result.append('  !insertmacro ${Action} "' + windows + '"')
        result.append("!macroend")
    return "\n".join(result) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("--djvulibre", type=version, required=True)
    parser.add_argument("--djview", type=version, required=True)
    parser.add_argument("--arch", choices=tuple(MACHINES), default="x86")
    parser.add_argument("--makensis", default="makensis")
    args = parser.parse_args()
    root = args.stage.resolve(strict=True)
    try:
        data = manifest(root, args.djvulibre, args.djview, args.arch)
    except ValueError as exc:
        parser.error(str(exc))
    switch = "/" if os.name == "nt" else "-"
    with tempfile.TemporaryDirectory(dir=root.parent) as tmp:
        include = Path(tmp) / "payload.nsh"
        include.write_text(data, encoding="utf-8-sig")
        subprocess.run([args.makensis, switch + "WX", switch + "DPACKAGE_MANIFEST=" + str(include),
                        "djvulibre.nsi"], cwd=root, check=True)


if __name__ == "__main__":
    main()
