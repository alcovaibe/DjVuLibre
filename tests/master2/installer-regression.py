#!/usr/bin/env python3
"""Exercise master2 packaging in a scratch directory. Never run setup on the host."""
import argparse
from collections import Counter
import os
from pathlib import Path
import re
import runpy
import shutil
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


def exercise(args, work):
    stage = work / "staging area"
    stage.mkdir()
    expected = API["REQUIRED"] | EXTRA
    for name in sorted(expected):
        dest = stage / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        if name.endswith((".nsh", ".nsi")):
            shutil.copyfile(SCRIPTS / name, dest)
        elif name == "COPYING.txt":
            shutil.copyfile(ROOT / "COPYING", dest)
        elif args.stub and name.endswith(".exe"):
            shutil.copyfile(args.stub, dest)
        else:
            dest.write_text("Non-production fixture: " + name, encoding="utf-8")

    def inventory():
        return API["manifest"](stage, "3.5.30", "4.12")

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
                    "--djview", "4.12", "--makensis", args.makensis], check=True)
    setup, = work.glob("*_master2_Setup.exe")
    require(setup.stat().st_size > 0, "Empty test installer")
    print(f"PASS: {len(files)} paired files, {len(links)} paired shortcuts and staging checks")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--makensis", default="makensis")
    parser.add_argument("--fixture", type=Path, help="keep a synthetic kit for an isolated VM")
    parser.add_argument("--stub", type=Path, help="inert executable returning 0 for VM tests")
    args = parser.parse_args()
    if args.fixture:
        if not args.stub:
            parser.error("--fixture requires --stub")
        args.fixture.mkdir()
        exercise(args, args.fixture.resolve())
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exercise(args, Path(tmp).resolve())


if __name__ == "__main__":
    main()
