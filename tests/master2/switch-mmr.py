#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check all seven Group 4 vertical modes against a moving black bar."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile


WIDTH = 32
# Each row gives the T.6 codes and the expected half-open black interval.
# Start with horizontal mode (8 white, 8 black) and finish each line with V0.
ROWS = (
    ("001 10011 000101 1", 8, 16),
    ("1 1 1", 8, 16),              # V0
    ("011 011 1", 9, 17),          # VR1
    ("000011 000011 1", 11, 19),   # VR2
    ("0000011 0000011 1", 14, 22), # VR3
    ("010 010 1", 13, 21),         # VL1
    ("000010 000010 1", 11, 19),   # VL2
    ("0000010 0000010 1", 8, 16),  # VL3
    ("011 010 1", 9, 15),          # narrow, then widen
    ("010 011 1", 8, 16),
    ("0001 1", 0, 0),              # pass over the previous bar
)


def page(striped, invert):
    rows = ROWS * (2 if striped else 1)
    bits = "".join(line.replace(" ", "") for line, _, _ in ROWS) + "000000000001"*2
    payload = (int(bits, 2) << (-len(bits) % 8)).to_bytes((len(bits)+7)//8, "big")
    if striped:
        payload = struct.pack(">H", len(ROWS)) + (struct.pack(">I", len(payload)) + payload)*2
    header = struct.pack(">3sBHH", b"MMR", 2*striped + invert, WIDTH, len(rows))
    expected = f"P5\n{WIDTH} {len(rows)}\n255\n".encode() + bytes(
        0 if (left <= x < right) != invert else 255
        for _, left, right in rows for x in range(WIDTH))
    return header + payload, expected


def check(prefix, work):
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))

    def run(tool, *args):
        return subprocess.check_output([prefix / "bin" / tool, *args], env=env,
                                       cwd=work, timeout=30)

    for striped in (False, True):
        for invert in (False, True):
            source, expected = page(striped, invert)
            (work / "bar.mmr").write_bytes(source)
            run("djvumake", "bar.djvu", "Smmr=bar.mmr")
            observed = run("ddjvu", "-1", "-mode=mask", "-format=pgm", "bar.djvu", "-")
            if observed != expected:
                raise SystemExit(f"MMR pixel mismatch for striped={striped}, invert={invert}")
    print("PASS MMR V0, VR1–3, VL1–3, mixed transitions, strips and inversion")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        check(args.prefix.resolve(), Path(work))
