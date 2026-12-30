#!/usr/bin/env python3
"""Exercise djvm with a literal dash, including native Windows path separators."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    args = parser.parse_args()
    prefix = args.prefix.resolve()
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))
    with tempfile.TemporaryDirectory() as tmp:
        literal = Path(tmp) / "-"

        def run(tool, *params):
            name = tool + (".exe" if os.name == "nt" else "")
            return subprocess.check_output([prefix / "bin" / name, *params],
                                           cwd=tmp, env=env, timeout=60)

        for i in range(2):
            (Path(tmp) / "p.pbm").write_bytes(b"P4\n16 16\n" + bytes([i * 255]) * 32)
            run("cjb2", "p.pbm", f"{i}.djvu")
        paths = ["./-", str(literal)]
        if os.name == "nt":
            paths.append(".\\-")
        for path in paths:
            if run("djvm", "-c", path, "0.djvu", "1.djvu"):
                raise SystemExit("A literal filename wrote to stdout")
            before = literal.read_bytes()
            data = run("djvm", "-c", "-", "1.djvu")
            if before != literal.read_bytes() or not data.startswith(b"AT&TFORM"):
                raise SystemExit("The stream and the file were not independent")
            (Path(tmp) / "stream.djvu").write_bytes(data)
            # Other tools have their own conventions for a final dash.
            literal.rename(Path(tmp) / "literal.djvu")
            for filename, count in (("literal.djvu", b"2"), ("stream.djvu", b"1")):
                if run("djvused", "-e", "n", filename).strip() != count:
                    raise SystemExit("Wrong document in " + filename)
            (Path(tmp) / "literal.djvu").unlink()
        print(f"PASS #10: {len(paths)} literal paths and binary stdout")


if __name__ == "__main__":
    main()
