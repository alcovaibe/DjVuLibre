#!/usr/bin/env python3
"""Verify Windows binaries in a full MinGW XML build without executing them."""
import argparse
from pathlib import Path

import pefile


MACHINES = {"x86": 0x14C, "x64": 0x8664, "arm64": 0xAA64}


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def inspect(filename, arch, dll=False):
    with pefile.PE(str(filename), fast_load=True) as image:
        require(image.FILE_HEADER.Machine == MACHINES[arch], f"Wrong machine: {filename}")
        require(image.is_dll() == dll, f"Wrong PE type: {filename}")
        image.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_" +
                                                    ("EXPORT" if dll else "IMPORT")]])
        if dll:
            return {symbol.name for symbol in image.DIRECTORY_ENTRY_EXPORT.symbols if symbol.name}
        return {symbol.name for library in image.DIRECTORY_ENTRY_IMPORT
                if library.dll.lower() == b"libdjvulibre-21.dll" for symbol in library.imports}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("arch", choices=MACHINES)
    parser.add_argument("bin", type=Path, help="directory containing the DLL and 17 tools")
    parser.add_argument("client", type=Path, help="read.exe built using the installed C headers")
    parser.add_argument("--baseline", type=Path, help="earlier DLL built for the same target")
    args = parser.parse_args()
    exports = inspect(args.bin / "libdjvulibre-21.dll", args.arch, dll=True)
    if args.baseline:
        previous = inspect(args.baseline, args.arch, dll=True)
        require(not previous - exports, f"Lost exports: {sorted(previous - exports)}")
        print(f"PASS {len(previous)} previous exports, {len(exports - previous)} additions")
    tools = sorted(path for path in args.bin.glob("*.exe") if path.resolve() != args.client.resolve())
    require(len(tools) == 17, f"Expected 17 tools, found {len(tools)}")
    used = set()
    for path in tools + [args.client]:
        imports = inspect(path, args.arch)
        require(imports, f"No DjVuLibre imports: {path}")
        require(imports <= exports, f"Unresolved DjVuLibre symbols in {path}: {imports - exports}")
        used.update(imports)
    require({b"miniexp_lstring", b"miniexp_to_lstr"} <= used, "Missing API 24 imports")
    print(f"PASS {args.arch}: DLL, {len(tools)} tools and C client, "
          f"{len(used)} distinct DjVuLibre imports resolved")


if __name__ == "__main__":
    main()
