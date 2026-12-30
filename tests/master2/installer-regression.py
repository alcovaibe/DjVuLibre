#!/usr/bin/env python3
"""Exercise master2 packaging in a scratch directory. Never run setup on the host."""
import argparse
from collections import Counter
import os
from pathlib import Path
import re
import runpy
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SCRIPTS = ROOT / "win32/djvulibre"
BUILDER = SCRIPTS / "installer-files.py"
API = runpy.run_path(str(BUILDER))
EXTRA = {"plugins/test folder/модуль.dll", "share/djvu/osi/languages.xml", "djvused.exe"}


def require(ok, why):
    if not ok:
        raise SystemExit(why)


def pe_header(arch):
    # Minimal signature and machine field for the inventory test, never executable.
    return b"MZ" + bytes(58) + struct.pack("<I", 64) + b"PE\0\0" + struct.pack("<H", API["MACHINES"][arch])


def check_staging(work, arch):
    """Run the MSYS2 script against stand-ins for Qt's deployment tool and the PE files."""
    release, qt, stage = work / "Release", work / "Qt test", work / "deploy"
    release.mkdir()
    (qt / "bin").mkdir(parents=True)
    (qt / "translations").mkdir()
    (qt / "translations/qtbase_ru.qm").touch()
    (release / "djview_ru.qm").touch()
    (release / "libdjvulibre.lib").touch()
    deploy = qt / "bin/windeployqt"
    deploy.write_text("""#!/bin/sh
set -eu
test "$4" = --dir && test "$6" = --plugindir
mkdir -p "$7/platforms"
cp "$8" "$7/platforms/qwindows.dll"
cp "$8" "$5/Qt${TEST_QT}Core.dll"
""", encoding="utf-8")
    deploy.chmod(0o755)
    tools = [p.stem + ".exe" for p in SCRIPTS.glob("*/*.vcxproj") if not p.stem.startswith("lib")]
    codecs = ["libjpeg.dll", "libtiff.dll"] if arch == "x86" else ["jpeg62.dll", "tiff.dll"]
    ssl = "1_1" if arch == "x86" else "3-x64"
    tls = [f"lib{name}-{ssl}.dll" for name in ("crypto", "ssl")]
    for name in tools + codecs + tls + ["djview.exe", "libdjvulibre.dll", "libz.dll"]:
        (release / name).write_bytes(pe_header(arch))
    env = dict(os.environ, DJVU_ARCH=arch, DJVU_RELEASE=str(release), QTDIR=str(qt),
               DJVIEW_TRANSLATIONS=str(release), VCREDIST=str(release / "djview.exe"),
               OPENSSL_BIN=str(release), TEST_QT="5" if arch == "x86" else "6")
    subprocess.run(["sh", SCRIPTS / "djvulibre-install.sh", stage], check=True, env=env)
    files, _ = API["inventory"](stage, arch)
    require(set(tools + codecs + tls).issubset(files) and "plugins/platforms/qwindows.dll" in files,
            "Incomplete staged runtime")
    if arch == "x86":
        for kind, extras in (("codecs", ("jpeg62.dll", "tiff.dll")),
                             ("OpenSSL", ("libssl-3.dll", "libcrypto-3.dll"))):
            for name in extras:
                (release / name).write_bytes(pe_header(arch))
            result = subprocess.run(["sh", SCRIPTS / "djvulibre-install.sh", work / kind],
                                    env=env, capture_output=True, text=True)
            require(result.returncode != 0 and f"Mixed {kind}" in result.stderr,
                    f"Ambiguous {kind} inputs accepted")
            for name in extras:
                (release / name).unlink()


def exercise(args, work, arch):
    stage = work / "staging area"
    stage.mkdir()
    expected = API["REQUIRED"] | EXTRA | {f"vcredist_{arch}.exe"}
    for name in sorted(expected):
        dest = stage / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        if name.endswith((".nsh", ".nsi")):
            shutil.copyfile(SCRIPTS / name, dest)
        elif name == "COPYING.txt":
            shutil.copyfile(ROOT / "COPYING", dest)
        elif args.stub and name.endswith(".exe"):
            shutil.copyfile(args.stub, dest)
        elif name.endswith((".dll", ".exe")):
            dest.write_bytes(pe_header(arch))
        else:
            dest.write_text("Non-production fixture: " + name, encoding="utf-8")

    def inventory():
        return API["manifest"](stage, "3.5.30", "4.12", arch)

    first = inventory()
    require(first == inventory(), "Unstable inventory")
    for item in ("uninst.exe", "stale_setup.exe", "install.log", "doc/aux.txt",
                 "doc/unexpected$variable.txt"):
        path = stage / item
        path.touch()
        try:
            inventory()
        except ValueError:
            pass
        else:
            raise SystemExit("Unexpected staged file accepted: " + item)
        finally:
            path.unlink()

    main = stage / "djview.exe"
    data = main.read_bytes()
    main.unlink()
    try:
        inventory()
    except ValueError:
        pass
    else:
        raise SystemExit("A required file was missing")
    main.write_bytes(data + b"changed")
    require(first != inventory(), "Changed payload retained its previous identity")
    main.write_bytes(data)
    for wrong in (b"not a PE file", pe_header("x86" if arch == "x64" else "x64")):
        main.write_bytes(wrong)
        try:
            inventory()
        except ValueError:
            pass
        else:
            raise SystemExit("Incorrect viewer architecture accepted")
    main.write_bytes(data)
    if os.name != "nt":
        link = stage / "share/linked"
        link.symlink_to(main)
        try:
            inventory()
        except ValueError:
            pass
        else:
            raise SystemExit("A symlink was accepted")
        link.unlink()

    include = work / "inventory.nsh"
    include.write_text(first, encoding="utf-8-sig")
    switch = "/" if os.name == "nt" else "-"
    cmd = [args.makensis, switch + "WX", switch + "PPO",
           switch + "DPACKAGE_MANIFEST=" + str(include), "djvulibre.nsi"]
    flat = subprocess.check_output(cmd, cwd=stage).decode("utf-8-sig")
    require(f'vcredist_{arch}.exe" /passive' in flat, "Wrong runtime selected")
    require(('InstallDir "$PROGRAMFILES64' in flat) == (arch == "x64"), "Wrong Program Files")
    require("SetRegView lastused" in flat, "Missing cross-architecture installation check")
    install = re.findall(r'(?m)^File "/oname=\$INSTDIR\\([^"]+)" "([^"]+)"', flat)
    remove = re.findall(r'(?m)^Delete "\$INSTDIR\\([^"]+)"', flat)
    files = Counter(item.replace("/", "\\") for item in expected)
    require(all(a == b for a, b in install) and Counter(a for a, _ in install) == files,
            "The compiled install list differs from the fixture")
    require(Counter(remove) == files + Counter(["uninst.exe"]),
            "The compiled removal list differs from the fixture")
    require(not re.search(r"(?im)^\s*(LogSet|RMDir\s+/r)\b", flat),
            "Unexpected logging or recursive removal")
    links = re.findall(r'(?m)^CreateShortCut "([^"]+)"', flat)
    deletes = re.findall(r'(?m)^Delete "([^"]+\.lnk)"', flat)
    require(len(links) == 16 and Counter(links) == Counter(deletes), "Shortcut mismatch")
    subprocess.run([sys.executable, BUILDER, stage, "--djvulibre", "3.5.30",
                    "--djview", "4.12", "--arch", arch, "--makensis", args.makensis], check=True)
    setup, = work.glob("*_master2_Setup.exe")
    require(setup.stat().st_size > 0, "Empty test installer")
    if not args.fixture and sys.platform.startswith("linux"):
        check_staging(work, arch)
    print(f"PASS {arch}: {len(files)} paired files, {len(links)} paired shortcuts and staging checks")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--makensis", default="makensis")
    parser.add_argument("--arch", choices=tuple(API["MACHINES"]), help="test one architecture")
    parser.add_argument("--fixture", type=Path, help="keep a synthetic kit for an isolated VM")
    parser.add_argument("--stub", type=Path, help="inert executable returning 0 for VM tests")
    args = parser.parse_args()
    if args.fixture:
        if not args.stub:
            parser.error("--fixture requires --stub")
        args.fixture.mkdir()
        exercise(args, args.fixture.resolve(), args.arch or "x86")
    else:
        for arch in ([args.arch] if args.arch else API["MACHINES"]):
            with tempfile.TemporaryDirectory() as tmp:
                exercise(args, Path(tmp).resolve(), arch)


if __name__ == "__main__":
    main()
