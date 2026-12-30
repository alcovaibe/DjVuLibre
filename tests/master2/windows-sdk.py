#!/usr/bin/env python3
"""Build a local x64 development kit or test its CPython extension."""

import argparse
import hashlib
import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import sys
import sysconfig
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = Path(__file__).with_name("windows-python.c").resolve()
DLL = "libdjvulibre-21.dll"
PYD = "_djvucheck.pyd"


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def test_extension(extension, sample, runtime, copy):
    """Load this exact module and check the C API through Python."""
    require(sys.implementation.name == "cpython" and sys.maxsize > 2**32,
            "Use 64-bit CPython")
    require(sample.is_file(), f"Missing two-page test document: {sample}")
    if runtime:
        require(os.name == "nt", "--runtime requires Windows")
        directory = os.add_dll_directory(str(runtime.resolve()))
    try:
        spec = importlib.util.spec_from_file_location("_djvucheck", extension)
        require(spec and spec.loader, f"Unsupported extension: {extension}")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        for path, error in ((str(copy) + ".missing", OSError), (None, TypeError),
                            (str(copy) + "\0suffix", ValueError)):
            try:
                module.page_count(path)
            except error:
                continue
            raise SystemExit(f"Expected {error.__name__} for {path!r}")
        for path in (sample, copy):
            require(module.page_count(str(path)) == 2, f"Expected two pages in {path}")
    finally:
        if runtime:
            directory.close()


def check_kit(kit, sample, runtime):
    # The decoder can retain a file handle after ddjvu_document_release.
    # Let the parent own both the scratch file and its cleanup on Windows.
    with tempfile.TemporaryDirectory() as tmp:
        copy = Path(tmp) / "DjVu test \u043a\u043d\u0438\u0433\u0430.djvu"
        shutil.copyfile(sample, copy)
        cmd = [sys.executable, "-I", "-S", Path(__file__).resolve(), "--check", kit,
               "--sample", sample, "--test-copy", copy]
        if runtime:
            cmd.extend(["--runtime", runtime])
        subprocess.run(cmd, check=True, timeout=60)
    print(f"PASS: CPython {sys.version.split()[0]}, two pages, Unicode path and error handling")


def linux_test(prefix, sample):
    require(sys.platform.startswith("linux"), "--linux requires Linux")
    with tempfile.TemporaryDirectory() as tmp:
        module = Path(tmp) / "_djvucheck.abi3.so"
        library = prefix / "lib/libdjvulibre.so"
        require(library.is_file(), f"Missing installed library: {library}")
        subprocess.run(["cc", "-O2", "-fPIC", "-shared", "-Wall", "-Wextra", "-Werror",
                        "-I", sysconfig.get_path("include"), "-I", prefix / "include",
                        SOURCE, library, "-o", module], check=True)
        env = dict(os.environ, LD_LIBRARY_PATH=str(library.parent.resolve()))
        subprocess.run([sys.executable, "-I", "-S", Path(__file__).resolve(), "--check", tmp,
                        "--sample", sample], env=env, check=True, timeout=90)


def pe_symbols(path):
    try:
        import pefile
    except ImportError:
        raise SystemExit("Install pefile in the build interpreter to verify x64 binaries")
    with pefile.PE(str(path), fast_load=True) as image:
        require(image.FILE_HEADER.Machine == 0x8664 and image.is_dll(),
                f"Expected an AMD64 DLL: {path}")
        image.parse_data_directories(directories=[0, 1])  # exports and imports
        exports = {item.name for item in image.DIRECTORY_ENTRY_EXPORT.symbols}
        imports = {lib.dll.decode("ascii").lower(): {sym.name for sym in lib.imports}
                   for lib in getattr(image, "DIRECTORY_ENTRY_IMPORT", [])}
        return exports, imports


def verify_extension(extension, library, python):
    exports, imports = pe_symbols(extension)
    require(b"PyInit__djvucheck" in exports, "Missing CPython entry point")
    for path, expected in ((library, b"ddjvu_document_get_pagenum"),
                           (python, b"PyModule_Create2")):
        names = imports.get(path.name.lower(), set())
        require(expected in names, f"Expected a direct import from {path.name}")
        missing = names - pe_symbols(path)[0]
        require(not missing, f"Unresolved imports from {path.name}: {missing}")
        print(f"PASS AMD64: {len(names)} imports resolved from {path.name}")


def check_mingw_runtime(library):
    """Resolve the POSIX MinGW runtime separately. Do not copy it into the kit."""
    dependencies = {}
    for name in ("libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll"):
        path = subprocess.check_output(["x86_64-w64-mingw32-g++", "-print-file-name=" + name],
                                       text=True).strip()
        require(path != name, f"Missing MinGW runtime: {name}")
        dependencies[name] = pe_symbols(path)
    edges = 0
    for _, imports in [pe_symbols(library), *dependencies.values()]:
        for name, imported in imports.items():
            if name in dependencies:
                require(imported <= dependencies[name][0], f"Unresolved imports from {name}")
                edges += len(imported)
    print(f"PASS AMD64: {edges} MinGW runtime imports resolved")


def package(kit, output):
    # Fixed member order, timestamps and permissions for identical input files.
    files = sorted(p for p in kit.rglob("*") if p.is_file())
    sums = "".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  "
                   f"{p.relative_to(kit).as_posix()}\n" for p in files)
    manifest = kit / "SHA256SUMS"
    manifest.write_bytes(sums.encode("utf-8"))
    with zipfile.ZipFile(output, "x") as archive:
        for path in files + [manifest]:
            info = zipfile.ZipInfo(path.relative_to(kit).as_posix())
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            archive.writestr(info, path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
    print(f"Created {output} (SHA-256 {hashlib.sha256(output.read_bytes()).hexdigest()})")


def build(args, kit):
    sdk = args.python_sdk.resolve()
    py_lib = sdk / "libs/python3.lib"
    for path in (py_lib, sdk / "include/Python.h", sdk / "python3.dll", sdk / "LICENSE.txt"):
        require(path.is_file(), f"Missing CPython SDK file: {path}")
    if args.mingw:
        prefix = args.mingw.resolve()
        include = prefix / "include/libdjvu"
        dll = prefix / "bin" / DLL
        implib = prefix / "lib/libdjvulibre.dll.a"
    else:
        include = ROOT / "libdjvu"
        dll = args.msvc.resolve() / "libdjvulibre.dll"
        implib = dll.with_suffix(".lib")
    for folder in ("include/libdjvu", "lib", "bin", "tests/master2", "docs/master2"):
        (kit / folder).mkdir(parents=True, exist_ok=True)
    for name in ("ddjvuapi.h", "miniexp.h"):
        shutil.copyfile(include / name, kit / "include/libdjvu" / name)
    for path in ("COPYING", "COPYRIGHT", "tests/master2/windows-python.c",
                 "tests/master2/windows-sdk.py", "docs/master2/windows-build.md"):
        shutil.copyfile(ROOT / path, kit / path)
    shutil.copyfile(sdk / "LICENSE.txt", kit / "CPython-LICENSE.txt")
    shutil.copyfile(dll, kit / "bin" / dll.name)
    shutil.copyfile(implib, kit / "lib" / implib.name)
    module = kit / "bin" / PYD
    # Compile against the staged public headers and import library.
    code = kit / "tests/master2/windows-python.c"
    if args.mingw:
        # GNU ld derives the PE image base from the output name. Avoid a random
        # temporary directory in that name while retaining dynamic relocation.
        cmd = ["x86_64-w64-mingw32-gcc", "-std=c11", "-O2", "-Wall", "-Wextra",
               "-Werror", "-shared", "-s", "-Wl,--no-insert-timestamp",
               "-I", kit / "include", "-isystem", sdk / "include", code,
               kit / "lib" / implib.name, py_lib, "-o", module.relative_to(kit.parent)]
    else:
        cmd = ["cl.exe", "/nologo", "/LD", "/MD", "/O2", "/TC",
               f"/I{kit / 'include'}", f"/I{sdk / 'include'}", code, f"/Fe{module}",
               "/link", "/MACHINE:X64", "/IMPLIB:_djvucheck.lib", f"/LIBPATH:{sdk / 'libs'}",
               kit / "lib" / implib.name, py_lib]
    subprocess.run(cmd, check=True, cwd=kit.parent)
    verify_extension(module, kit / "bin" / dll.name, sdk / "python3.dll")
    if args.mingw:
        check_mingw_runtime(kit / "bin" / dll.name)
    else:
        subprocess.run([sys.executable, "-I", "-S", kit / "tests/master2/windows-sdk.py",
                        "--check", kit, "--sample", args.sample], check=True, timeout=90)
    package(kit, args.output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--mingw", type=Path, help="installed x86_64-w64-mingw32 prefix")
    mode.add_argument("--msvc", type=Path, help="MSVC Release DLL and .lib directory")
    mode.add_argument("--linux", type=Path, help="test the C source with a Linux install prefix")
    mode.add_argument("--check", type=Path, help="test an unpacked kit in Windows CPython")
    parser.add_argument("--python-sdk", type=Path, help="Windows x64 CPython installation root")
    parser.add_argument("--output", type=Path, help="new local kit ZIP")
    parser.add_argument("--runtime", type=Path, help="local MinGW runtime DLL directory")
    parser.add_argument("--sample", type=Path, default=ROOT / "doc/lizard2002.djvu")
    parser.add_argument("--test-copy", type=Path, help=argparse.SUPPRESS)
    args = parser.parse_args()
    require(not args.test_copy or args.check, "--test-copy requires --check")
    require(not args.runtime or args.check, "--runtime requires --check")
    if args.check or args.linux:
        require(not args.python_sdk and not args.output, "Build-only options in a runtime check")
        if args.linux:
            linux_test(args.linux, args.sample)
        elif not args.test_copy:
            check_kit(args.check, args.sample, args.runtime)
        else:
            module = "bin/" + PYD if os.name == "nt" else "_djvucheck.abi3.so"
            test_extension(args.check.resolve() / module, args.sample, args.runtime, args.test_copy)
        return
    require(args.output and args.python_sdk, "Supply --output and --python-sdk")
    require(not args.msvc or os.name == "nt", "--msvc requires a Windows developer prompt")
    require(not args.output.exists(), f"Refusing to overwrite {args.output}")
    with tempfile.TemporaryDirectory() as tmp:
        build(args, Path(tmp).resolve() / "kit")


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error)) from error
