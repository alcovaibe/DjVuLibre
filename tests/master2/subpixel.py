#!/usr/bin/env python3
"""Build a C11 client against an installed DjVuLibre and test LCD rendering."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


def test(prefix, source, work):
    lib = prefix / "lib"
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(lib), env.get("LD_LIBRARY_PATH"))))

    def run(*cmd):
        subprocess.run(cmd, check=True, cwd=work, env=env, timeout=60)

    run("cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", f"-I{prefix / 'include'}",
        "-c", source / "tests/master2/subpixel.c", "-o", "subpixel.o")
    if (lib / "libdjvulibre.so").is_file():
        run("cc", "subpixel.o", f"-L{lib}", "-ldjvulibre", "-o", "subpixel")
    else:
        flags = subprocess.check_output(["pkg-config", "--static", "--libs",
                                         lib / "pkgconfig/ddjvuapi.pc"], text=True)
        run("c++", "subpixel.o", *shlex.split(flags), "-o", "subpixel")

    with (work / "edge.pbm").open("w", encoding="ascii") as pbm:
        print("P1\n39 27", file=pbm)
        for y in range(27):
            print(*(int(x < 8 or x >= 35 or (15 <= x < 25 and y >= 16) or x == 12)
                    for x in range(39)), file=pbm)
    run(prefix / "bin/cjb2", "edge.pbm", "edge.djvu")
    run(work / "subpixel", work / "edge.djvu", source / "doc/lizard2002.djvu")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("source", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        test(args.prefix.resolve(), args.source.resolve(), Path(tmp))
