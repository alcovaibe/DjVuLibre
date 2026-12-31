#!/usr/bin/env python3
"""Check Visual Studio manifests and optionally build the core or full kit with MSVC."""

import argparse
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
SOLUTION = ROOT / "win32" / "djvulibre"
VENDORS = {"libjpeg", "libtiff", "libz"}
CONFIGS = ("Debug", "Release")
CORE = ("libdjvulibre", "cjb2", "ddjvu")
MACHINES = {"x86": 0x014c, "x64": 0x8664, "arm64": 0xaa64}
CODEC_DLLS = ("jpeg62.dll", "tiff.dll", "libz.dll")
CODEC_LIBS = ("jpeg.lib", "tiff.lib", "libz.lib")


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def check_machine(path, arch):
    """Check the PE signature and actual machine type, independent of host architecture."""
    with path.open("rb") as binary:
        header = binary.read(64)
        require(len(header) == 64 and header[:2] == b"MZ", f"{path}: invalid DOS header")
        offset = struct.unpack_from("<I", header, 60)[0]
        require(offset >= 64, f"{path}: invalid PE offset")
        binary.seek(offset)
        pe = binary.read(6)
    require(len(pe) == 6 and pe[:4] == b"PE\0\0", f"{path}: invalid PE signature")
    machine = struct.unpack_from("<H", pe, 4)[0]
    require(machine == MACHINES[arch], f"{path}: unexpected PE machine 0x{machine:04x}")


def automake_sources():
    """Read the plain source assignments and shared jb2cmp group in this tree."""
    expected = {}
    for folder in ("libdjvu", "tools", "xmltools"):
        directory = ROOT / folder
        text = (directory / "Makefile.am").read_text(encoding="utf-8").replace("\\\n", " ")
        groups = dict(re.findall(r"^(\w+)_SOURCES\s*=([^\n]*)", text, re.M))
        shared = groups.pop("jb2cmp", "")
        for name, value in groups.items():
            value = value.replace("$(jb2cmp_SOURCES)", shared)
            require("$" not in value, f"Unsupported source expression in {name}")
            key = "libdjvulibre" if name == "libdjvulibre_la" else name
            expected[key] = {directory / f for f in value.split() if f.endswith((".c", ".cpp"))}
    return expected


def item_path(project, element):
    return (project.parent / element.attrib["Include"].replace("\\", "/")).resolve()


def check_projects(with_dependencies):
    sln = (SOLUTION / "djvulibre.sln").read_text(encoding="utf-8-sig")
    settings = ET.parse(SOLUTION / "warnings.props").find(".//{*}ClCompile")
    require(settings.findtext("{*}LanguageStandard") == "stdcpp14" and
            "/Zc:__cplusplus" in settings.findtext("{*}AdditionalOptions", "").split(),
            "Expected the MSVC C++14 mode and a conforming __cplusplus")
    entries = re.findall(r'^Project\(.*?\) = "([^"]+)", "([^"]+)", "([^"]+)"', sln, re.M)
    projects = {name: (SOLUTION / path.replace("\\", "/"), guid.upper()) for name, path, guid in entries}
    expected = automake_sources()
    require(len(projects) == len(entries), "Duplicate solution project")
    delta = set(projects) ^ (set(expected) | VENDORS)
    require(not delta, f"Solution and Automake targets differ: {sorted(delta)}")
    sources, defines = {}, {}
    sheets = set()
    for name, (path, guid) in projects.items():
        project = ET.parse(path)
        filters = ET.parse(str(path) + ".filters")
        require(project.findtext(".//{*}ProjectGuid", "").upper() == guid, f"{name}: wrong GUID")
        require(project.findtext(".//{*}WindowsTargetPlatformVersion") == "10.0",
                f"{name}: expected the Windows 10 SDK family")
        for node in project.findall(".//{*}Import"):
            ref = node.attrib["Project"].replace("\\", "/")
            if "$" not in ref:
                sheets.add((path.parent / ref).resolve())
        for config in CONFIGS:
            cfg = config + "|Win32"
            entry = project.find(f".//{{*}}ProjectConfiguration[@Include='{cfg}']")
            require(entry is not None, f"{name}: missing {cfg}")
            cfg_groups = [g for g in project.findall("{*}PropertyGroup[@Label='Configuration']")
                          if f"'{cfg}'" in g.get("Condition", "")]
            require(len(cfg_groups) == 1 and cfg_groups[0].findtext("{*}PlatformToolset") == "v143",
                    f"{name}: expected v143 in {cfg}")
            require(any(f"'{cfg}'" in group.get("Condition", "") and
                        group.find(r"{*}Import[@Project='..\warnings.props']") is not None
                        for group in project.findall("{*}ImportGroup[@Label='PropertySheets']")),
                    f"{name}: missing common compiler settings in {cfg}")
            if name in expected:
                groups = [g for g in project.findall("{*}ItemDefinitionGroup")
                          if f"'{cfg}'" in g.get("Condition", "")]
                require(len(groups) == 1, f"{name}: expected one settings group for {cfg}")
                macros = groups[0].findtext("{*}ClCompile/{*}PreprocessorDefinitions", "")
                if name == "libdjvulibre":
                    exports = {"DJVUAPI_EXPORT", "DDJVUAPI_EXPORT", "MINILISPAPI_EXPORT"}
                    require(exports.issubset(macros.split(";")), f"{name}: missing exports in {cfg}")
                defines[name, config] = [f"/D{m}" for m in macros.split(";")
                                         if m and m != "%(PreprocessorDefinitions)"]
            for key in ("ActiveCfg", "Build.0"):
                require(f"{guid}.{cfg}.{key} = {cfg}" in sln, f"{name}: missing {cfg} {key}")
        for ref in project.findall(".//{*}ProjectReference"):
            target = item_path(path, ref)
            require(projects.get(target.stem) == (target, ref.findtext("{*}Project", "").upper()),
                    f"{name}: broken reference to {target}")
        for kind in ("ClCompile", "ClInclude", "ResourceCompile"):
            selector = ".//{*}" + kind + "[@Include]"
            items = [item_path(path, node) for node in project.findall(selector)]
            listed = [item_path(path, node) for node in filters.findall(selector)]
            require(sorted(items) == sorted(listed), f"{name}: {kind} filters differ")
            require(len(set(items)) == len(items), f"{name}: duplicate {kind} entry")
            if with_dependencies or name not in VENDORS:
                for item in items:
                    require(item.is_file(), f"{name}: missing {item}")
            if kind == "ClCompile" and name in expected:
                delta = expected[name] ^ set(items)
                require(not delta, f"{name}: sources differ from Automake: {sorted(delta)}")
                sources[name] = items
    for sheet in sorted(sheets):
        ET.parse(sheet)
    print(f"Checked {len(projects)} projects, {len(sheets)} property sheets and "
          f"{len(sources)} DjVuLibre source lists "
          f"({len(sources['libdjvulibre'])} library sources).")
    if not with_dependencies:
        print("Skipped file existence checks for libjpeg, libtiff and libz.")
    return sources, defines


def smoke_test(directory, with_codecs):
    raster = b"".join((b"\x00\xff" * 4 if 8 <= y < 40 else b"\x00" * 8) for y in range(64))
    original = b"P4\n64 64\n" + raster
    (directory / "in.pbm").write_bytes(original)
    subprocess.run([directory / "cjb2.exe", "in.pbm", "image.djvu"], cwd=directory,
                   check=True, timeout=60)
    subprocess.run([directory / "ddjvu.exe", "-format=pbm", "image.djvu", "out.pbm"],
                   cwd=directory, check=True, timeout=60)
    require((directory / "out.pbm").read_bytes() == original, "PBM round trip mismatch")
    if with_codecs:
        for program, args in (
            ("ddjvu", ["-format=tiff", "image.djvu", "image.tif"]),
            ("cjb2", ["image.tif", "tiff.djvu"]),
            ("ddjvu", ["-format=pbm", "tiff.djvu", "tiff.pbm"]),
            ("ddjvu", ["-format=pdf", "image.djvu", "image.pdf"]),
        ):
            subprocess.run([directory / (program + ".exe"), *args], cwd=directory,
                           check=True, timeout=60)
        require((directory / "tiff.pbm").read_bytes() == original, "TIFF round trip mismatch")
        require((directory / "image.pdf").read_bytes().startswith(b"%PDF-"), "Missing PDF header")


def check_codecs(prefix, directory, arch):
    """Use only the DLLs and import libraries from one matching Release install."""
    for folder, files in (("bin", CODEC_DLLS), ("lib", CODEC_LIBS),
                          ("include", ("jconfig.h", "jpeglib.h", "tiffio.h", "tiffvers.h", "zlib.h"))):
        for name in files:
            path = prefix / folder / name
            require(path.is_file(), f"Missing {path}")
    for name in CODEC_DLLS:
        shutil.copyfile(prefix / "bin" / name, directory / name)
    subprocess.run(["cl.exe", "/nologo", "/MD", "/DZLIB_DLL", f"/I{prefix / 'include'}",
                    Path(__file__).with_name("codec-check.c").resolve(), "/link", f"/MACHINE:{arch}",
                    *(prefix / "lib" / name for name in CODEC_LIBS)], cwd=directory, check=True)
    subprocess.run([directory / "codec-check.exe"], cwd=directory, check=True, timeout=60)


def check_imports(directory):
    for binary, expected in (("libdjvulibre.dll", {"jpeg62.dll"}),
                             ("tiff.dll", {"jpeg62.dll", "libz.dll"}),
                             ("ddjvu.exe", {"libdjvulibre.dll", "tiff.dll"}),
                             ("cjb2.exe", {"libdjvulibre.dll", "tiff.dll"})):
        output = subprocess.check_output(["dumpbin.exe", "/nologo", "/dependents", binary],
                                         cwd=directory)
        imports = {line.strip().lower().decode("ascii", "ignore") for line in output.splitlines()}
        require(expected <= imports, f"{binary}: missing imports {sorted(expected - imports)}")


def build(sources, defines, arch, config, directory, codecs=None, report=None):
    # The developer prompt selects the compiler. /MACHINE also checks the target at link time.
    flags = ["/nologo", "/EHsc", "/std:c++14", "/Zc:__cplusplus", "/DHAVE_NAMESPACES", "/wd4996",
             "/wd4251", "/wd4275", f"/I{ROOT}", f"/I{ROOT / 'libdjvu'}", f"/I{ROOT / 'tools'}"]
    flags += ["/MDd", "/Od", "/Z7"] if config == "Debug" else ["/MD", "/O2"]
    if codecs:
        check_codecs(codecs, directory, arch)
        flags += [f"/I{codecs / 'include'}", "/DNEED_JPEG_DECODER", "/DHAVE_TIFF"]
    targets = ("libdjvulibre", *sorted(set(sources) - {"libdjvulibre"})) if codecs else CORE
    for name in targets:
        dll = name == "libdjvulibre"
        settings = defines[name, config] + (["/LD"] if dll else [])
        output = name + (".dll" if dll else ".exe")
        libs = ["advapi32.lib", "user32.lib"] if dll else ["libdjvulibre.lib", "setargv.obj"]
        if codecs and name in CORE:
            libs.append(codecs / "lib" / ("jpeg.lib" if dll else "tiff.lib"))
        command = ["cl.exe", *flags, *settings, f"/Fe{output}", *sources[name],
                   "/link", f"/MACHINE:{arch}", *libs]
        subprocess.run(command, cwd=directory, check=True)
        check_machine(directory / output, arch)
    exports = subprocess.check_output(["dumpbin.exe", "/nologo", "/exports", "libdjvulibre.dll"],
                                      cwd=directory)
    for symbol in (b"miniexp_lstring", b"miniexp_to_lstr"):
        require(re.search(rb"\b_?" + symbol + rb"\b", exports), f"Missing export {symbol.decode()}")
    if codecs:
        check_imports(directory)
    smoke_test(directory, bool(codecs))
    # A C11 application links the installed public interface and executes on Windows.
    subprocess.run(["cl.exe", "/nologo", "/std:c11",
                    "/MDd" if config == "Debug" else "/MD", f"/I{ROOT}",
                    str(ROOT / "tests/master2/read.c"), "/Fe:read.exe",
                    "/link", f"/MACHINE:{arch}", "libdjvulibre.lib"],
                   cwd=directory, check=True)
    check_machine(directory / "read.exe", arch)
    subprocess.run([directory / "read.exe", "image.djvu", "1"],
                   cwd=directory, check=True, timeout=60)
    if report:
        (report / f"{config.lower()}-exports.txt").write_bytes(exports)
        (report / f"{config.lower()}-result.txt").write_text(
            f"{config} {arch}: native PE, C11 API and PBM round trip passed\n",
            encoding="utf-8")
    print(f"{config} {arch}: DLL, {len(targets) - 1} tools, C11 client and round trips passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--with-dependencies", action="store_true",
                        help="also check local JPEG, TIFF and zlib source files")
    parser.add_argument("--build", choices=MACHINES,
                        help="build in a matching VS developer prompt")
    parser.add_argument("--codecs", type=Path, metavar="PREFIX",
                        help="build all Release tools with installed JPEG, TIFF and zlib")
    parser.add_argument("--output", type=Path, metavar="DIR",
                        help="new directory for the tested --codecs binaries")
    parser.add_argument("--report", type=Path, metavar="DIR",
                        help="new directory for export listings and native results")
    parser.add_argument("--sdk", type=Path, metavar="ZIP",
                        help="also test and package the x64 Release DLL with CPython")
    args = parser.parse_args()
    if args.codecs or args.output:
        require(args.build and args.codecs and args.output and not args.sdk and
                not args.with_dependencies, "Use --build ARCH --codecs PREFIX --output DIR")
        require(not args.output.exists(), f"Refusing to overwrite {args.output}")
    if args.sdk:
        require(args.build == "x64", "--sdk requires --build x64")
        require(sys.maxsize > 2**32 and sys.implementation.name == "cpython",
                "Use 64-bit CPython for the Windows x64 SDK")
        require(not args.sdk.exists(), f"Refusing to overwrite {args.sdk}")
    if args.report:
        require(args.build and not args.report.exists(),
                "--report requires --build and a fresh directory")
        args.report.mkdir(parents=True)
    sources, defines = check_projects(args.with_dependencies)
    if args.build:
        require(os.name == "nt" and shutil.which("cl.exe") and
                os.environ.get("VSCMD_ARG_TGT_ARCH") == args.build,
                f"Run from the {args.build} Visual Studio Native Tools Command Prompt")
        for config in (("Release",) if args.codecs else CONFIGS):
            with tempfile.TemporaryDirectory(prefix="djvulibre-") as tmp:
                build(sources, defines, args.build, config, Path(tmp),
                      args.codecs.resolve() if args.codecs else None, args.report)
                if args.codecs:
                    args.output.mkdir()
                    for name in (*CODEC_DLLS, "libdjvulibre.dll", "libdjvulibre.lib",
                                 *(key + ".exe" for key in sources if key != "libdjvulibre")):
                        shutil.copyfile(Path(tmp) / name, args.output / name)
                if args.sdk and config == "Release":
                    subprocess.run([sys.executable, Path(__file__).with_name("windows-sdk.py"),
                                    "--msvc", tmp, "--python-sdk", sys.base_prefix,
                                    "--output", args.sdk], check=True)


if __name__ == "__main__":
    main()
