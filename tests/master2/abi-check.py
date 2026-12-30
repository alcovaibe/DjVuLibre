#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare installed Linux DjVuLibre libraries and run precompiled client binaries."""
import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def require(condition, reason):
    if not condition:
        raise SystemExit(reason)


def symbols(library, static):
    # Include weak definitions. Repeated instantiations in .a members are fine.
    args = ["nm", "-P", "-g" if static else "-D", "--defined-only", library]
    rows = subprocess.check_output(args, text=True).splitlines()
    exports = {tuple(line.split()[:2]) for line in rows if len(line.split()) >= 2}
    require(("ddjvu_context_create", "T") in exports, f"Missing API in {library}")
    return exports


def soname(library):
    output = subprocess.check_output(["readelf", "-d", library], text=True)
    found = re.findall(r"\(SONAME\).*?\[(.*?)\]", output)
    require(found == ["libdjvulibre.so.21"], f"Unexpected SONAME in {library}: {found}")


def check_clients(old, new):
    # Link just once against the first prefix. Use the same binary with each DSO.
    with tempfile.TemporaryDirectory() as work:
        read = Path(work) / "read"
        legacy = Path(work) / "legacy"
        flags = [f"-I{old / 'include'}", f"-L{old / 'lib'}"]
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c11",
                        *flags, ROOT / "tests/master2/read.c", "-ldjvulibre", "-o", read],
                       check=True)
        subprocess.run([*shlex.split(os.environ.get("CXX", "c++")), "-std=c++98",
                        *flags, "-x", "c++", "-", "-ldjvulibre", "-o", legacy],
                       text=True, check=True, input=r"""
#include <libdjvu/ddjvuapi.h>
#include <libdjvu/miniexp.h>
#include <string.h>
int main() {
  ddjvu_context_t *ctx = ddjvu_context_create("old-client");
  if (!ctx) return 1;
  ddjvu_message_set_callback(ctx, 0, 0);
  ddjvu_context_release(ctx);
  const char *data = 0;
  return miniexp_to_lstr(miniexp_lstring(3, "a\0b"), &data) != 3 ||
         !data || memcmp(data, "a\0b", 3);
}
""")
        for prefix in (old, new):
            dirs = [str(prefix / "lib"), os.environ.get("LD_LIBRARY_PATH", "")]
            env = dict(os.environ, LD_LIBRARY_PATH=os.pathsep.join(filter(None, dirs)))
            for client in (legacy, read):
                links = subprocess.check_output(["ldd", client], text=True, env=env)
                expected = str(prefix / "lib/libdjvulibre.so.21")
                require(f"libdjvulibre.so.21 => {expected} " in links, links)
            subprocess.run([legacy], env=env, check=True, timeout=30)
            for name, count in (("djvu2spec", 39), ("djvu3spec", 71),
                                ("djvulibre-book-en", 57), ("djvulibre-book-ru", 48),
                                ("lizard2002", 2), ("lizard2007", 2)):
                subprocess.run([read, ROOT / "doc" / (name + ".djvu"), str(count)],
                               env=env, check=True, timeout=90)
            print(f"PASS C++98 and C11 clients with {prefix}")


def check_layout(baseline, build):
    """Use one GCC, one generated config and both sides of the language change."""
    names = [h.name for h in sorted((ROOT / "libdjvu").glob("*.h"))
             if re.search(rb"\boverride\s*[;={]", h.read_bytes())]
    require(names, "No virtual declarations to compare")
    code = "#define IW44IMAGE_IMPLIMENTATION\n" + "".join(
        f'#include "{name}"\n' for name in names)

    def layout(tree, standard):
        with tempfile.TemporaryDirectory() as work:
            dump = Path(work) / "classes"
            cmd = [*shlex.split(os.environ.get("CXX", "g++")), f"-std={standard}",
                   "-DHAVE_CONFIG_H", "-I", build, "-I", tree / "libdjvu",
                   *shlex.split(os.environ.get("CPPFLAGS", "")),
                   f"-fdump-lang-class={dump}", "-x", "c++", "-fsyntax-only", "-"]
            subprocess.run(cmd, text=True, input=code, check=True)
            entries = dump.read_text().split("\n\n")
        tables = sorted(s for s in entries if s.startswith("Vtable for DJVU::"))
        classes = sorted(s.splitlines()[:3] for s in entries if s.startswith("Class DJVU::"))
        require(tables and classes, "Expected GCC class dump with DJVU namespace")
        return tables, classes

    tables, classes = layout(baseline, "c++98")
    for standard in ("c++11", "c++17"):
        current, sizes = layout(ROOT, standard)
        require(current == tables, f"Virtual tables changed in {standard}")
        require(sizes == classes, f"Class size or alignment changed in {standard}")
        print(f"PASS {standard}: {len(tables)} vtables and {len(classes)} class layouts")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--static", action="store_true", help="compare two .a installations")
    parser.add_argument("--layout", type=Path, nargs=2, metavar=("OLD_SOURCE", "BUILD"),
                        help="also compare internal C++ class dumps using GCC")
    args = parser.parse_args()
    old, new = args.baseline.resolve(), args.candidate.resolve()
    os.environ["LC_ALL"] = "C"
    for name in ("ddjvuapi.h", "miniexp.h"):
        header = "include/libdjvu/" + name
        require((old / header).read_bytes() == (new / header).read_bytes(), f"Changed {name}")
    library = "lib/libdjvulibre." + ("a" if args.static else "so")
    before, after = old / library, new / library
    require(not before.samefile(after), "Expected two separate installations")
    previous, current = symbols(before, args.static), symbols(after, args.static)
    missing = previous - current
    require(not missing, f"Missing or changed symbol names/types: {sorted(missing)}")
    print(f"PASS {len(previous)} previous definitions, {len(current - previous)} additions")
    if args.layout:
        check_layout(*args.layout)
    if not args.static:
        soname(before)
        soname(after)
        check_clients(old, new)


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error)) from error
