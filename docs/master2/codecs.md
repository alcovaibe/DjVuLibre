# Building the master2 codec set

The fork's tested full build uses the releases below. Normal Autotools
builds still use local system libraries. A distribution can apply its own
patches and use its own package versions. The small build can still omit
JPEG, TIFF and XML. No configure or make target downloads source files.

| Library | Previous Linux build | Current private build | Used by |
| --- | --- | --- | --- |
| [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo/releases/tag/3.2.2) | 2.1.5 | 3.2.2, IJG 6b API 62 | DjVuLibre JPEG decoder and libtiff |
| [libtiff](https://libtiff.gitlab.io/libtiff/) | 4.7.0 | 4.7.2 | cjb2 and ddjvu, including PDF output |
| [zlib](https://github.com/madler/zlib/releases/tag/v1.4) | 1.3.1 | 1.4 | TIFF Deflate |

[codec_sources.py](../../tests/master2/codec_sources.py) records the release
URLs and expected SHA-256 values. The JPEG and zlib archives are release
assets. Automatic snapshots of the Git tags have different digests.
The script verifies all archives before extracting any. It can read a
cache containing `libjpeg-turbo-3.2.2.tar.gz`, `tiff-4.7.2.tar.gz` and
`zlib-1.4.tar.gz` offline. Add `--download` only when fetching missing files.
Use a new work directory for each build.

## Linux

Start in a clean checkout of master2. Use the [native prerequisites](README.md#stage-1-build-and-packaging-checks)
plus tar, CMake, CTest, Ninja and NASM for x86 SIMD. The reference build
used GCC 14.2, Python 3.12, CMake 3.31.6, Ninja 1.13.2 and NASM 2.16.03.
Run the dependency build before setting any paths for DjVuLibre. External
include and library overrides can select incompatible copies.

```sh
set -eu
src=$PWD
work=$(mktemp -d)
python3 tests/master2/codec_sources.py "$work/cache" "$work/libs" --download --linux -j 4
codecs="$work/libs/prefix"
export CPPFLAGS="-I$codecs/include"
export LDFLAGS="-L$codecs/lib"
export LD_LIBRARY_PATH="$codecs/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export CXXFLAGS="-std=c++11"
NOCONFIGURE=1 ./autogen.sh
mkdir "$work/full"
prefix="$work/install"
(
  cd "$work/full"
  "$src/configure" --prefix="$prefix" --enable-pinned-codecs \
    --with-jpeg="$codecs" --with-tiff="$codecs"
  make -j4 check
  make install
)
LD_LIBRARY_PATH="$prefix/lib:$LD_LIBRARY_PATH" ldd "$prefix/bin/ddjvu"
bash tests/master2/smoke.sh "$prefix" "$src" full
python3 tests/master2/switch-tiff.py "$work/full"
```

Check the four paths in the loader output. DjVuLibre should come from
`$prefix/lib`, and libjpeg.so.62, libtiff.so.6 and libz.so.1 from
`$codecs/lib`. Keep that search path for installed tests. It belongs to
this private build only.

The helper runs each dependency's CTest suite before installation. It
requires at least one test in each suite. The reference run passed all 14
zlib, 212 libjpeg-turbo and 156 libtiff cases. Counts can vary by platform
and optional codecs. The JPEG build enabled x86-64 SIMD. TIFF enabled
JPEG and Deflate and used zlib for the latter.

`--enable-pinned-codecs` requires both codecs and adds a mandatory
[compile and runtime check](../../tests/master2/codec-check.c) to
`make check`. It checks the header versions, creates a JPEG decompressor,
compares runtime TIFF and zlib versions and requires both TIFF codecs.
A disabled TIFF build failed configure as expected. Using the old Linux
headers failed the version checks. A modified archive failed before unpacking.
See [TIFF field widths](tiff-types.md) for the strip and pixel regression
and the existing diagnostic during some PDF conversions.

## Windows

[MSVC builds](windows-build.md) consume matching installed DLLs and import
libraries. The MSVC and MinGW binary names differ. For the [ARM64 kit](windows-arm64.md)
use the same archive preparation command without `--linux` and pass the
resulting `sources` directory to the cross-builder. It builds the codecs for
the target, links zlib statically into TIFF and checks the PE imports.
A cross-build does not execute target-side tests.
