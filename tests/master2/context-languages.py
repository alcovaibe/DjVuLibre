#!/usr/bin/env python3
"""Load an installed message catalog and exercise a new C API context per locale."""
import argparse
import os
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("sample", type=Path, help="two-page lizard2002.djvu")
    args = parser.parse_args()
    prefix = args.prefix.resolve()
    catalog = prefix / "share/djvu/osi"
    if not (catalog / "languages.xml").is_file():
        parser.error(f"Missing languages.xml in {catalog}")
    command = prefix / "bin" / ("djvutxt.exe" if os.name == "nt" else "djvutxt")
    env = os.environ.copy()
    env["DJVU_CONFIG_DIR"] = str(catalog)
    env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None, (str(prefix / "lib"),
                                                           env.get("LD_LIBRARY_PATH"))))
    baseline = None
    for language in ("en", "cs", "de", "fr", "ja", "zh"):
        env["LANGUAGE"] = language
        text = subprocess.check_output([command, "--page=1", args.sample.resolve()],
                                       env=env, timeout=60)
        if not text.strip() or (baseline is not None and text != baseline):
            raise SystemExit(f"Unexpected OCR output for LANGUAGE={language}")
        baseline = text
        print(f"PASS #48: LANGUAGE={language}, {len(text)} bytes")


if __name__ == "__main__":
    main()
