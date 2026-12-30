# Checking the Windows build

Run these commands from the repository root with Python 3.8 or later. The checks
read the working tree and do not download packages or modify the solution.

## Check the source lists on any host

```sh
python3 tests/master2/windows-build.py
```

The check compares Visual Studio compile lists with the Automake definitions
for the DLL and 17 tools. It also checks project references, GUIDs, project
filters and the Debug and Release Win32 mappings. It checks files in the
three external projects only when requested. A missing file, a stale entry
such as the former `JB2EncodeCodec.cpp`, or a mismatched source list fails
the check. The JB2 encoder is part of `libdjvu/JB2Image.cpp`.

## Test the DLL and two tools on Windows

Use Visual Studio with Desktop development with C++ and a Windows SDK. Run
the first command in the x86 Native Tools Command Prompt, then the second
in a separate x64 Native Tools Command Prompt.

```bat
py -3 tests\master2\windows-build.py --build x86
py -3 tests\master2\windows-build.py --build x64
```

Each command runs the manifest checks, then uses `cl.exe` to build Debug
and Release in fresh temporary directories. The test reuses the project
sources and configuration macros. It selects the architecture through the
developer prompt and checks it at link time. It omits the optional JPEG and
TIFF property sheet definitions, so it needs no external codec sources.

For each build, `dumpbin` checks the DLL exports for `miniexp_lstring` and
`miniexp_to_lstr`. Then `cjb2` encodes a generated 64 × 64 PBM and `ddjvu`
decodes it. The entire PBM must match byte for byte. Temporary outputs are
removed when the test ends. This covers the core DLL and two command-line
tools. It does not exercise JPEG, TIFF, PDF output or the full MSBuild graph.

## Build the historical Win32 solution

The checked-in solution has Debug and Release for Win32 only. Its projects
specify the v142 toolset. Use a developer prompt with the v142 C++ build
tools and a Windows SDK. Work in a disposable source copy for this build
because the solution creates subdirectories under `win32`.

The solution expects local source trees under `win32/jpeg/jpeg-6b`,
`win32/tiff/tiff` and `win32/zlib/zlib`. The adjacent README files describe
the historical layouts. Use reviewed local sources and record their exact
versions and checksums for repeat builds. The repository does not pin the
full dependency set. Presence checks alone cannot establish compatibility.

```bat
py -3 tests\master2\windows-build.py --with-dependencies
msbuild win32\djvulibre\djvulibre.sln /m /t:Rebuild /p:Configuration=Debug /p:Platform=Win32
msbuild win32\djvulibre\djvulibre.sln /m /t:Rebuild /p:Configuration=Release /p:Platform=Win32
```

Check the output under `win32/djvulibre/Debug` and `win32/djvulibre/Release`.
Record the compiler and SDK versions along with the build logs.

## Cross-compile Win32 and Win64 on Linux

The Autotools path builds a DLL, an import library and 17 executables per
target. The commands below use the POSIX variants of MinGW-w64 GCC and G++
14.2. They include XML and omit JPEG, TIFF and desktop integration. Run
from the repository root with both toolchains on PATH.

```sh
set -e
src=$PWD
work=$(mktemp -d)
NOCONFIGURE=1 ./autogen.sh
for target in i686-w64-mingw32 x86_64-w64-mingw32; do
  prefix="$work/install-$target"
  mkdir "$work/$target"
  CC="$target-gcc" CXX="$target-g++" \
    python3 tests/master2/header-matrix.py --check > "$work/$target.json"
  (
    cd "$work/$target"
    "$src/configure" --build="$("$src/config/config.guess")" --host="$target" \
      --prefix="$prefix" --without-jpeg --without-tiff --disable-desktopfiles
    make -j3
    make install
  )
  "$target-gcc" -std=c11 -pedantic-errors -Wall -Wextra -Werror \
    -I"$prefix/include" tests/master2/read.c -L"$prefix/lib" -ldjvulibre \
    -o "$prefix/bin/read.exe"
  "$target-objdump" -p "$prefix/bin/read.exe" > "$work/$target-imports.txt"
  "$target-objdump" -p "$prefix/bin/libdjvulibre-21.dll" > "$work/$target-exports.txt"
done
```

Inspect the machine type and imports in the installed executables and
compare their DjVuLibre imports with the DLL exports. Libtool can warn
about uninstalled launchers when `winepath` is unavailable. The native
test in `make check` is skipped during cross-compilation.

For a runtime check on Windows, provide the matching MinGW runtime DLLs
listed in the import tables, put the bundled `doc/lizard2002.djvu` beside
`read.exe`, and run `read.exe lizard2002.djvu 2` in that directory. A zero
exit code means the C client checked API 24 and rendered both pages.
Repeat for both architectures. Linking alone cannot verify this step.
