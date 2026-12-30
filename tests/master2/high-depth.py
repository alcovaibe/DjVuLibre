#!/usr/bin/env python3
"""Check exact HD16 samples, display windows and unchanged c44 rendering."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib


def check(ok, why):
    if not ok:
        raise SystemExit(why)


def exercise(prefix, helper, work):
    env = dict(os.environ, PATH=str(prefix / "bin") + os.pathsep + os.environ["PATH"])
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))

    def run(*cmd, fail=False):
        result = subprocess.run(cmd, cwd=work, env=env, capture_output=True, timeout=30)
        check(bool(result.returncode) == fail and b"Traceback" not in result.stderr,
              f"{cmd} status {result.returncode}: {result.stderr!r}")
        return result.stdout

    def reject(op, src, *options):
        dest = work / "rejected"
        run(helper, op, src, dest, *options, fail=True)
        check(not dest.exists(), "failed operation published output")

    cases = [
        (5, 64, 64, 4095, list(range(4096)), (512, 3584)),
        (6, 3, 3, 65535, [0x2300, 0x0a00, 0x2000] +
         [65535, 32768, 0, 0, 65535, 65535, 65535, 0, 65535, 1, 2, 3] * 2, (0, 65535)),
        (5, 1, 1, 256, [256], (1, 2)),
        (5, 13, 13, 65535, [0, 65535, 1, 32768] * 42 + [12345], (1, 65534)),
    ]
    for i, (kind, width, height, maximum, samples, limits) in enumerate(cases):
        image = work / f"source {i}.pnm"
        dest = work / f"depth {i}.djvu"
        exact = work / f"exact {i}.pnm"
        mapped = work / f"mapped {i}.pnm"
        header = f"P{kind}\n{width} {height}\n".encode()
        raw = struct.pack(f">{len(samples)}H", *samples)
        original = header + f"{maximum}\n".encode() + raw
        image.write_bytes(original.replace(b"\n", b"\n# test\n", 1))
        options = ("--window", *map(str, limits))
        run(helper, "encode", image, dest, *(options if i else ()))
        run(helper, "extract", dest, exact)
        check(exact.read_bytes() == original, f"exact recovery failed for P{kind}:{i}")
        run(helper, "extract", dest, mapped, *options)

        def mapped_pnm(low, high):
            levels = bytes(min(255, max(0, int((s - low) * 255 / (high - low) + .5)))
                           for s in samples)
            return header + b"255\n" + levels

        check(mapped.read_bytes() == mapped_pnm(*limits), "display window mismatch")
        dump = run("djvudump", dest)
        check(b"BG44" in dump and dump.count(b"HD16") == 1, "bad layer layout")
        reference = work / f"preview {i}.pnm"
        preview = work / f"preview {i}.djvu"
        reference.write_bytes(mapped_pnm(*(limits if i else (0, maximum))).replace(
            b"\n", b"\n# independent preview\n", 1))
        run("c44", reference, preview)
        fmt = "-format=pgm" if kind == 5 else "-format=ppm"
        check(run("ddjvu", fmt, dest, "-") == run("ddjvu", fmt, preview, "-"),
              "unknown HD16 layer changed standard preview rendering")
        reject("extract", preview)

    # Independent reference vector. The vertical difference of horizontal
    # differences needs 18 signed bits, even for an unsigned 16-bit image.
    vector = work / "vector.pgm"
    encoded = work / "vector.djvu"
    vector.write_bytes(b"P5\n2 2\n65535\n" + struct.pack(">4H", 0, 65535, 65535, 0))
    run(helper, "encode", vector, encoded)
    payload = encoded.read_bytes()
    record = payload.index(b"HD16") + 8 + 12 + 32 + 4
    check(zlib.decompress(payload[record:]) == struct.pack(">4i", 32767, 0, 0, -131070),
          "unexpected Haar sign, rounding or coefficient order")

    reject("encode", image, "--window", "-1", "99")
    reject("encode", image, "--window", "20", "20")
    reject("extract", dest, "--window", "0", "65536")
    run(helper, "extract", dest, image, fail=True)
    check(image.read_bytes() == original.replace(b"\n", b"\n# test\n", 1), "output overwritten")
    bad = work / "bad"
    for data in (b"P5\n1 1\n255\n\x01", b"P5\n1 1\n256\n\x01\x01",
                 b"P6\n65535 65535\n4095\n", original[:-1], original + b"x"):
        bad.write_bytes(data)
        reject("encode", bad)

    valid = dest.read_bytes()
    layer = valid.index(b"HD16")
    coeff = layer + 8 + 12 + 32
    for offset in (20, 42, layer + 8, layer + 20, coeff, coeff + 4):
        altered = bytearray(valid)
        altered[offset] ^= 1
        bad.write_bytes(altered)
        reject("extract", bad)
    for data in (valid[:-1], valid + b"x", valid + valid[layer:]):
        bad.write_bytes(data[:8] + struct.pack(">I", len(data) - 12) + data[12:])
        reject("extract", bad)
    # A complete zlib stream still has to decode to exactly one band.
    first, = struct.unpack_from(">I", valid, coeff)
    for raw_size in (4, 4 * (width * 2 + 1)):
        record = zlib.compress(bytes(raw_size))
        altered = bytearray(valid[:coeff] + struct.pack(">I", len(record)) +
                            record + valid[coeff + 4 + first:])
        struct.pack_into(">I", altered, 8, len(altered) - 12)
        struct.pack_into(">I", altered, layer + 4, len(altered) - layer - 8)
        bad.write_bytes(altered)
        reject("extract", bad)
    print("PASS #2: exact high-depth PGM/PPM, windowing, IW44 compatibility and rejection cases")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("--helper", type=Path, help="override installed djvu-depth.py")
    args = parser.parse_args()
    helper = args.helper or args.prefix / "bin/djvu-depth.py"
    with tempfile.TemporaryDirectory() as tmp:
        exercise(args.prefix.resolve(), helper.resolve(), Path(tmp).resolve())
