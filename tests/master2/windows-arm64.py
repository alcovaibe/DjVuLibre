#!/usr/bin/env python3
"""Build a local Windows ARM64 kit from prepared sources or verify its ZIP."""

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

import pefile

ROOT = Path(__file__).resolve().parents[2]
TARGET = "aarch64-w64-mingw32"
DJVU = "libdjvulibre-21.dll"
JPEG = "libjpeg-62.dll"
TIFF = "libtiff.dll"
RUNTIME = ("libc++.dll", "libunwind.dll")
TOOLS = ("bzz c44 cjb2 cpaldjvu csepdjvu ddjvu djvm djvmcvt djvudump djvups "
         "djvuextract djvumake djvused djvutxt djvuserve djvutoxml djvuxmlparser").split()


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def run(*cmd, cwd=None):
    subprocess.run(cmd, check=True, cwd=cwd)


def codecs(work, sources, llvm, jobs):
    prefix = work / "codecs"
    libs = prefix / "lib"
    headers = prefix / "include"
    libs.mkdir(parents=True)
    headers.mkdir()

    def cmake(name, *flags, target=None):
        build = work / ("build-" + name)
        source = sources / name
        if name == "zlib":
            # zlib's CMake configuration renames zconf.h in the source tree.
            source = shutil.copytree(source, work / "zlib-source")
        run("cmake", "-G", "Ninja", "-S", source, "-B", build,
            "-DCMAKE_SYSTEM_NAME=Windows", "-DCMAKE_SYSTEM_PROCESSOR=aarch64",
            f"-DCMAKE_C_COMPILER={TARGET}-gcc", f"-DCMAKE_CXX_COMPILER={TARGET}-g++",
            f"-DCMAKE_RC_COMPILER={TARGET}-windres", "-DCMAKE_BUILD_TYPE=Release",
            f"-DCMAKE_FIND_ROOT_PATH={prefix};{llvm / TARGET}",
            f"-DCMAKE_C_FLAGS=-ffile-prefix-map={source}=.",
            "-DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER",
            "-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY",
            "-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY",
            "-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY",
            f"-DCMAKE_INSTALL_PREFIX={prefix}", f"-DCMAKE_INSTALL_LIBDIR={libs}",
            "-DBUILD_SHARED_LIBS=ON", *flags)
        run("cmake", "--build", build, "--parallel", jobs, "--target", target or "install")

    # Debian's zlib sources omit the Windows DLL resource. Link zlib into TIFF.
    cmake("zlib", "-DZLIB_BUILD_EXAMPLES=OFF", target="zlibstatic")
    shutil.copyfile(work / "build-zlib/libzlibstatic.a", libs / "libz.a")
    shutil.copyfile(work / "build-zlib/zconf.h", headers / "zconf.h")
    shutil.copyfile(sources / "zlib/zlib.h", headers / "zlib.h")
    cmake("libjpeg-turbo", "-DENABLE_STATIC=OFF", "-DWITH_TURBOJPEG=OFF", "-DWITH_SIMD=OFF")
    cmake("tiff", "-Dtiff-tools=OFF", "-Dtiff-tests=OFF", "-Dtiff-contrib=OFF",
          "-Dtiff-docs=OFF", "-Dcxx=OFF", "-Dzlib=ON", "-Djpeg=ON", "-Dlibdeflate=OFF",
          "-Dlzma=OFF", "-Djbig=OFF", "-Dwebp=OFF", "-Dzstd=OFF", "-Dlerc=OFF",
          f"-DJPEG_LIBRARY={libs / 'libjpeg.dll.a'}", f"-DJPEG_INCLUDE_DIR={headers}",
          f"-DZLIB_LIBRARY={libs / 'libz.a'}", f"-DZLIB_INCLUDE_DIR={headers}")
    config = (headers / "tiffconf.h").read_text().splitlines()
    for feature in ("ZIP", "JPEG"):
        require(f"#define {feature}_SUPPORT 1" in config, f"Missing TIFF {feature} support")
    return prefix


def build_library(work, prefix, jobs):
    build = work / "build-djvu"
    build.mkdir()
    host = subprocess.check_output([ROOT / "config/config.guess"], text=True).strip()
    run(ROOT / "configure", f"--build={host}", f"--host={TARGET}",
        "--prefix=/djvulibre", f"--with-jpeg={prefix}", f"--with-tiff={prefix}",
        "--disable-desktopfiles", cwd=build)
    config = (build / "config.h").read_text().splitlines()
    for feature in ("JPEG", "TIFF"):
        require(f"#define HAVE_{feature} 1" in config, f"Missing DjVuLibre {feature} support")
    # Libtool uses -nostdlib. Keep LLVM's stack probe implementation linked.
    builtins = subprocess.check_output([TARGET + "-g++", "-print-libgcc-file-name"],
                                       text=True).strip()
    require(Path(builtins).is_file(), "Missing compiler runtime archive")
    options = f"-O2 -Wall -DNDEBUG -ffile-prefix-map={ROOT}=."
    flags = [f"LDFLAGS=-Wl,{builtins}", f"CFLAGS={options}", f"CXXFLAGS={options}"]
    run("make", "-j" + jobs, *flags, cwd=build)
    run("make", "install", f"DESTDIR={work / 'install'}", *flags, cwd=build)
    run("make", "check", *flags, cwd=build)


def stage(work, sources, llvm, prefix):
    install = work / "install/djvulibre"
    kit = work / "sdk"
    files = {}

    def add(source, destination):
        destination = Path(destination)
        require(destination not in files, f"Duplicate kit file {destination}")
        files[destination] = source

    for tool in TOOLS:
        add(install / "bin" / (tool + ".exe"), "bin/" + tool + ".exe")
    for path in ("bin/" + DJVU, "lib/libdjvulibre.dll.a",
                 "include/libdjvu/ddjvuapi.h", "include/libdjvu/miniexp.h"):
        add(install / path, path)
    for name in RUNTIME:
        add(llvm / TARGET / "bin" / name, "bin/" + name)
    for name in (JPEG, TIFF):
        add(prefix / "bin" / name, "bin/" + name)
    for name in ("COPYING", "COPYRIGHT", "tests/master2/read.c",
                 "tests/master2/windows-arm64.py", "docs/master2/windows-arm64.md"):
        add(ROOT / name, name)
    add(ROOT / "tools/tiff2pdf.c", "notices/tiff2pdf.c")
    add(ROOT / "tools/jb2cmp/README", "notices/jb2cmp.txt")
    add(llvm / "LICENSE.TXT", "notices/LLVM.txt")
    for name in ("COPYING", "COPYING.MinGW-w64-runtime.txt", "COPYING.MinGW-w64.txt"):
        add(llvm / TARGET / "share/mingw32" / name, "notices/mingw/" + name)
    for path in ("libjpeg-turbo/LICENSE.md", "libjpeg-turbo/README.ijg",
                 "tiff/LICENSE.md", "zlib/LICENSE"):
        add(sources / path, "notices/" + path)
    for name in ("zlib", "libjpeg-turbo", "tiff"):
        add(sources / name / "debian/copyright", f"notices/{name}/debian-copyright")
    for path, source in files.items():
        dest = kit / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, dest)
    shutil.copytree(install / "share/djvu", kit / "share/djvu")
    # Use the staged import library explicitly so a host install cannot satisfy the link.
    run(TARGET + "-gcc", "-std=c11", "-pedantic-errors", "-Wall", "-Wextra", "-Werror",
        "-I", kit / "include", kit / "tests/master2/read.c", kit / "lib/libdjvulibre.dll.a",
        "-o", kit / "bin/read.exe")
    run(sys.executable, ROOT / "tests/master2/windows-pe.py", "arm64", kit / "bin",
        kit / "bin/read.exe")
    return kit


def checksum(name, data):
    return f"{hashlib.sha256(data).hexdigest()}  {name}\n".encode("utf-8")


def pack(kit, output):
    paths = sorted(p for p in kit.rglob("*") if p.is_file())
    manifest = b"".join(checksum(p.relative_to(kit).as_posix(), p.read_bytes()) for p in paths)
    (kit / "SHA256SUMS").write_bytes(manifest)
    with zipfile.ZipFile(output, "x") as archive:
        for path in paths + [kit / "SHA256SUMS"]:
            info = zipfile.ZipInfo(path.relative_to(kit).as_posix())
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            archive.writestr(info, path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)


def verify(output):
    exports, imports = {}, {}
    programs = {tool + ".exe" for tool in TOOLS + ["read"]}
    libraries = {DJVU, JPEG, TIFF, *RUNTIME}
    with zipfile.ZipFile(output) as archive:
        names = archive.namelist()
        require(len(names) == len(set(n.lower() for n in names)), "Duplicate ZIP entries")
        expected = {"COPYING", "COPYRIGHT", "SHA256SUMS", "include/libdjvu/ddjvuapi.h",
                    "tests/master2/read.c", "docs/master2/windows-arm64.md",
                    "notices/mingw/COPYING", "notices/mingw/COPYING.MinGW-w64-runtime.txt",
                    "include/libdjvu/miniexp.h", "lib/libdjvulibre.dll.a",
                    "notices/LLVM.txt", "notices/tiff/LICENSE.md", "notices/zlib/LICENSE",
                    "notices/libjpeg-turbo/LICENSE.md", "notices/libjpeg-turbo/README.ijg"}
        require(expected <= set(names), f"Missing kit contents: {expected - set(names)}")
        require({n for n in names if n.startswith("bin/")} ==
                {"bin/" + n for n in programs | libraries}, "Incorrect set of binaries")
        sums = b"".join(checksum(n, archive.read(n)) for n in sorted(names) if n != "SHA256SUMS")
        require(sums == archive.read("SHA256SUMS"), "SHA256SUMS mismatch")
        for name in sorted(programs | libraries):
            with pefile.PE(data=archive.read("bin/" + name), fast_load=True) as image:
                require(image.FILE_HEADER.Machine == 0xAA64 and
                        image.is_dll() == (name in libraries), f"Wrong ARM64 PE type: {name}")
                image.parse_data_directories(directories=[0, 1])  # exports and imports
                if name in libraries:
                    exports[name] = {s.name for s in image.DIRECTORY_ENTRY_EXPORT.symbols if s.name}
                imports[name] = {lib.dll.decode("ascii").lower(): {s.name for s in lib.imports}
                                 for lib in image.DIRECTORY_ENTRY_IMPORT}
    resolved = 0
    for name, deps in imports.items():
        if name in programs:
            require(deps.get(DJVU), f"No DjVuLibre imports in {name}")
        for dll, symbols in deps.items():
            if dll.startswith("api-ms-win-") or dll in {"kernel32.dll", "advapi32.dll"}:
                continue
            require(dll in exports, f"Unpackaged dependency {dll} in {name}")
            require(symbols <= exports[dll], f"Unresolved imports from {dll} in {name}")
            resolved += len(symbols)
    for image, library, symbol in ((DJVU, JPEG, b"jpeg_CreateDecompress"),
                                   (TIFF, JPEG, b"jpeg_CreateCompress"),
                                   ("cjb2.exe", TIFF, b"TIFFReadScanline"),
                                   ("ddjvu.exe", TIFF, b"TIFFClientOpen"),
                                   ("read.exe", DJVU, b"ddjvu_page_render"),
                                   ("read.exe", DJVU, b"miniexp_to_lstr")):
        require(symbol in imports[image].get(library, set()), f"Missing {symbol!r} in {image}")
    print(f"PASS: {len(names)-1} checksums, {len(programs)} ARM64 executables, "
          f"{len(libraries)} ARM64 DLLs, {resolved} local imports resolved")
    print(checksum(output.name, output.read_bytes()).decode(), end="")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--verify", type=Path, help="check an existing local kit ZIP")
    mode.add_argument("--work", type=Path, help="new directory outside the source tree")
    parser.add_argument("--llvm", type=Path, help="LLVM-MinGW UCRT toolchain prefix")
    parser.add_argument("--sources", type=Path, help="unpacked Debian codec source directories")
    parser.add_argument("-j", "--jobs", type=int, default=2)
    args = parser.parse_args()
    if args.verify:
        verify(args.verify)
        return
    require(args.llvm and args.sources and args.jobs > 0,
            "Supply --llvm, --sources and positive -j")
    llvm, sources, work = (path.resolve() for path in (args.llvm, args.sources, args.work))
    require(ROOT not in work.parents and not work.exists(), "Use a fresh external work directory")
    require((ROOT / "configure").is_file(), "Run NOCONFIGURE=1 ./autogen.sh first")
    require((llvm / "bin" / (TARGET + "-gcc")).is_file(), "Missing ARM64 cross compiler")
    os.environ["PATH"] = str(llvm / "bin") + os.pathsep + os.environ["PATH"]
    work.mkdir(parents=True)
    prefix = codecs(work, sources, llvm, str(args.jobs))
    build_library(work, prefix, str(args.jobs))
    kit = stage(work, sources, llvm, prefix)
    output = work / "djvulibre-windows-arm64.zip"
    pack(kit, output)
    verify(output)


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.SubprocessError, zipfile.BadZipFile, pefile.PEFormatError) as err:
        raise SystemExit(str(err)) from err
