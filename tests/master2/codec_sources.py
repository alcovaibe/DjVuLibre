#!/usr/bin/env python3
"""Verify release archives and prepare a private codec build outside the tree."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import urllib.request

# Use the release tarballs, not snapshots of the Git tags.
SOURCES = {
    "zlib": ("https://github.com/madler/zlib/releases/download/v1.4/zlib-1.4.tar.gz",
             "02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584"),
    "libjpeg-turbo": ("https://github.com/libjpeg-turbo/libjpeg-turbo/releases/"
                      "download/3.2.2/libjpeg-turbo-3.2.2.tar.gz",
                      "6d47c2b56790451c118a7a5d6a905c7a0f0ca51ba7adeaf5321f576d95ed385a"),
    "tiff": ("https://download.osgeo.org/libtiff/tiff-4.7.2.tar.gz",
             "672bd7d10aee4606171afb864f3570b83340f6a33e2c186dc0512f7145ffdf6a"),
}


def prepare(cache, download):
    archives = {}
    for name, (url, digest) in SOURCES.items():
        path = cache / url.rsplit("/", 1)[1]
        if download and not path.exists():
            cache.mkdir(parents=True, exist_ok=True)
            with urllib.request.urlopen(url, timeout=90) as response:
                data = response.read()
            if hashlib.sha256(data).hexdigest() != digest:
                raise SystemExit(f"Unexpected SHA-256 for {url}")
            with path.open("xb") as destination:
                destination.write(data)
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise SystemExit(f"Unexpected SHA-256 for {path}")
        print(f"PASS {path.name} {digest}", flush=True)
        archives[name] = path
    return archives


def build_linux(work, jobs):
    prefix = work / "prefix"
    lib = prefix / "lib"
    common = ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
              f"-DCMAKE_INSTALL_PREFIX={prefix}", "-DCMAKE_INSTALL_LIBDIR=lib",
              f"-DCMAKE_PREFIX_PATH={prefix}", "-DBUILD_SHARED_LIBS=ON"]
    options = {
        "zlib": ["-DZLIB_BUILD_STATIC=OFF"],
        "libjpeg-turbo": ["-DENABLE_STATIC=OFF", "-DWITH_TURBOJPEG=OFF"],
        "tiff": ["-Dtiff-docs=OFF", "-Dtiff-contrib=OFF", "-Dtiff-cxx=OFF",
                 "-Djpeg=ON", "-Dzlib=ON", "-Dlibdeflate=OFF",
                 f"-DZLIB_LIBRARY={lib / 'libz.so'}", f"-DZLIB_INCLUDE_DIR={prefix / 'include'}"],
    }
    for name, flags in options.items():
        build = work / ("build-" + name)
        subprocess.run(["cmake", "-S", work / "sources" / name, "-B", build,
                        *common, *flags], check=True)
        subprocess.run(["cmake", "--build", build, "--parallel", str(jobs)], check=True)
        subprocess.run(["ctest", "--test-dir", build, "--no-tests=error",
                        "--output-on-failure", "-j", str(jobs)], check=True)
        subprocess.run(["cmake", "--install", build], check=True)
    for path in ("libz.so", "libjpeg.so", "libtiff.so"):
        if not (lib / path).is_file():
            raise SystemExit(f"Missing library {lib / path}")
    print(f"Codec prefix: {prefix}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path, help="directory with the three .tar.gz files")
    parser.add_argument("work", type=Path, help="new directory outside the checkout")
    parser.add_argument("--download", action="store_true", help="fetch missing archives")
    parser.add_argument("--linux", action="store_true", help="build, test and install into WORK/prefix")
    parser.add_argument("-j", type=int, default=2)
    args = parser.parse_args()
    work = args.work.resolve()
    root = Path(__file__).resolve().parents[2]
    if args.j < 1 or work.exists() or root in work.parents:
        parser.error("use a new work directory outside the checkout and a positive job count")
    archives = prepare(args.cache.resolve(), args.download)
    for name, path in archives.items():
        dest = work / "sources" / name
        dest.mkdir(parents=True)
        subprocess.run(["tar", "-xzf", path, "--strip-components=1", "-C", dest], check=True)
    if args.linux:
        build_linux(work, args.j)


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error)) from error
