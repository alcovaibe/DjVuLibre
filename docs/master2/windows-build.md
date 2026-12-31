# Checking the Windows build

Run these commands from the repository root with Python 3.8 or later. The checks
read the working tree and do not download packages or modify the solution.

## Check the source lists on any host

```sh
python3 tests/master2/windows-build.py
```

The check compares Visual Studio compile lists with the Automake definitions
for the DLL and 17 tools. It also checks project references, GUIDs, project
filters, the Debug and Release Win32 mappings, the Windows SDK family,
the v143 toolset and the shared language settings. It checks files in the
three external projects only when requested. A missing file, a stale entry
such as the former `JB2EncodeCodec.cpp`, or a mismatched source list fails
the check. The JB2 encoder is part of `libdjvu/JB2Image.cpp`.

## Test the DLL and two tools on Windows

Use Visual Studio 2022 with Desktop development with C++, v143 and a
Windows 10 or 11 SDK. MSVC's [earliest selectable C++ mode](https://learn.microsoft.com/cpp/build/reference/std-specify-language-standard-version)
is `/std:c++14`. Both build paths use it with [`/Zc:__cplusplus`](https://learn.microsoft.com/cpp/build/reference/zc-cplusplus)
so that the compiler reports the selected language mode. The shared
source requirement is C++11. The solution selects the installed 10.0 SDK
family. Record the resolved SDK version for a reproducible build. Run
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

## Hosted native Windows CI (master2)

The branch-only workflow [Windows native core](../../.github/workflows/windows.yml)
runs on source, Windows build or core test changes pushed to `master2`. It
does not run on upstream branches, pull requests from forks, or documentation-only
changes. It uses standard GitHub-hosted runners and selects the installed MSVC
compiler and SDK using Visual Studio's developer command environment. The chosen
versions and host architecture are recorded in CI logs.

| Target | GitHub image | Execution |
| --- | --- | --- |
| x86 | `windows-2025` | 32-bit process through WoW64 |
| x64 | `windows-2025` | native x64 Windows Server |
| ARM64 | `windows-11-arm` | native Windows on Arm |

Each job independently checks the project manifests, builds Debug and Release,
checks the PE machine fields, verifies the two length-aware MiniExp exports,
runs the lossless generated PBM round trip, and compiles and executes the public
C11 reader against the freshly generated single-page DjVu. Export listings are
saved as small, seven-day artifacts. The synthetic PE-validator tests run on any
host via `python3 tests/master2/windows-ci-test.py`.

This smoke matrix is not a full historical ABI comparison, does not build the
optional codecs or prove the complete MSBuild solution on ARM64, and does not
test Windows 7 or 10. The full cross-build and offline licensed guest procedures
below remain independent. Manual `workflow_dispatch` requires a workflow in the
default branch; upstream branches remain read-only, so the first run is a
master2 push. Commits marked `[skip ci]` do not start a push workflow.

On the appropriate native tools prompt, use
`py -3 tests/master2/windows-build.py --build arm64` for the ARM64 core,
or add `--report DIR` to any build to save the export listings locally.
The report directory must be new.

## Build all tools with installed Windows codec libraries

Use the Native Tools prompt for one architecture at a time. Install
Release DLLs, import libraries and headers in a dedicated prefix per
architecture. The following example uses CMake and Ninja from the prompt.
Use clean source directories from the three releases and a fresh build
directory. Set `SRC` to the directory containing the unpacked sources.

```bat
set "SRC=C:\work\sources"
set "WORK=C:\work\x64"
set "P=%WORK%\codecs"
cmake -S "%SRC%\zlib-1.4" -B "%WORK%\z" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="%P%" -DZLIB_BUILD_STATIC=OFF
cmake --build "%WORK%\z" --target install
cmake -S "%SRC%\libjpeg-turbo-3.2.2" -B "%WORK%\jpeg" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="%P%" -DWITH_CRT_DLL=ON -DENABLE_STATIC=OFF -DWITH_TURBOJPEG=OFF
cmake --build "%WORK%\jpeg" --target install
cmake -S "%SRC%\tiff-4.7.2" -B "%WORK%\tiff" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="%P%" -DCMAKE_PREFIX_PATH="%P%" -DBUILD_SHARED_LIBS=ON -DZLIB_LIBRARY="%P%\lib\libz.lib" -DJPEG_LIBRARY="%P%\lib\jpeg.lib" -Dlibdeflate=OFF -Dlzma=OFF -Dzstd=OFF -Dwebp=OFF -Djbig=OFF -Dlerc=OFF -Dtiff-tools=OFF -Dtiff-tests=OFF -Dtiff-docs=OFF
cmake --build "%WORK%\tiff" --target install
py -3 tests\master2\windows-build.py --build x64 --codecs "%P%" --output "%WORK%\Release"
```

For x86, use an x86 prompt, change `WORK` to a new directory and use
`--build x86`. Leave libjpeg-turbo's JPEG 7 and 8 emulation disabled.
Check the libtiff configuration for JPEG and zlib support. The expected
MSVC layout differs from MinGW's DLL names.

| Source | Import library in lib | Runtime in bin |
| --- | --- | --- |
| libjpeg-turbo 3.2.2, IJG API 62 | jpeg.lib | jpeg62.dll |
| libtiff 4.7.2 | tiff.lib | tiff.dll |
| zlib 1.4 | libz.lib | libz.dll |

The [build script](../../tests/master2/windows-build.py) reads all 18
DjVuLibre targets from the checked manifests and invokes MSVC directly.
It leaves the optional vendor source projects alone. It uses `/MD` and
checks the selected target with `/MACHINE`. A [C probe](../../tests/master2/codec-check.c)
checks the version macros, creates a JPEG decompressor, compares the
runtime TIFF and zlib versions and checks TIFF's JPEG and Deflate codecs.
The installed JPEG header identifies the turbo release. The runtime
creation check validates JPEG API compatibility. Keep provenance and
checksums for the actual DLLs.

Only after the DLL import and export checks, lossless PBM and TIFF round trips and
PDF header check does the script copy the DLL, import library, 17 tools
and three codec DLLs to a new output directory. Test the result on a
clean Windows machine without the compiler or codec prefix on PATH.
Keep the older clients with their own DLLs. A client importing
`libtiff.dll` cannot use `tiff.dll` as a drop-in replacement. Do not
rename the libraries or overwrite other installations.

## Build the historical Win32 solution

The checked-in solution has Debug and Release for Win32 only. Its projects
specify the v143 toolset. Use a developer prompt with the v143 C++ build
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

## Cross-compile Windows x86, x64 and ARM64 on Linux

The Autotools path builds a DLL, an import library and 17 executables per
target. The commands below use the POSIX variants of MinGW-w64 GCC and G++
14.2 for x86 and x64. ARM64 uses LLVM-MinGW UCRT (20261215, Clang 23.1.8).
They include XML and omit JPEG, TIFF and desktop integration. Put the
two GCC toolchains first on PATH, followed by LLVM-MinGW. Install Python
`pefile` for the import checks. Run from the repository root. This is a
local cross-build, independent of the historical Win32 solution.

On ARM64, Libtool invokes the C++ driver with `-nostdlib` for the shared
library. Supply the compiler's own builtins archive at link time to resolve
the Windows stack probe. Keep the stack probe enabled.

```sh
set -e
src=$PWD
work=$(mktemp -d)
NOCONFIGURE=1 ./autogen.sh
for target in i686-w64-mingw32 x86_64-w64-mingw32 aarch64-w64-mingw32; do
  case "$target" in
    i686-*) arch=x86 ;;
    x86_64-*) arch=x64 ;;
    aarch64-*) arch=arm64 ;;
  esac
  prefix="$work/install-$target"
  mkdir "$work/$target"
  CC="$target-gcc" CXX="$target-g++" \
    python3 tests/master2/header-matrix.py --check > "$work/$target.json"
  (
    cd "$work/$target"
    "$src/configure" --build="$("$src/config/config.guess")" --host="$target" \
      --prefix="$prefix" --without-jpeg --without-tiff --disable-desktopfiles
    set --
    if test "$arch" = arm64; then
      builtins=$("$target-g++" -print-libgcc-file-name)
      test -f "$builtins"
      set -- "LDFLAGS=-Wl,$builtins"
    fi
    make -j3 "$@"
    make install "$@"
  )
  "$target-gcc" -std=c11 -pedantic-errors -Wall -Wextra -Werror \
    -I"$prefix/include" tests/master2/read.c -L"$prefix/lib" -ldjvulibre \
    -o "$prefix/bin/read.exe"
  "$target-objdump" -p "$prefix/bin/read.exe" > "$work/$target-imports.txt"
  "$target-objdump" -p "$prefix/bin/libdjvulibre-21.dll" > "$work/$target-exports.txt"
  python3 tests/master2/windows-pe.py "$arch" "$prefix/bin" "$prefix/bin/read.exe"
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
Repeat for all three architectures. Linking alone cannot verify this step.

## Build a local x64 SDK for Python clients

The kit contains the Release or MinGW x64 DjVuLibre DLL and its matching
import library, the two public C headers, a CPython extension and its
source, notices, the test script and `SHA256SUMS`. Keep the DLL name and
import library together. Use the MSVC `.lib` with Visual Studio or the
MinGW `.dll.a` with MinGW. The archive is a local development artifact.
It contains no Python interpreter, third-party runtime DLLs or sample books.

Use regular 64-bit CPython with its development files and install `pefile`
in the build interpreter. The example extension `_djvucheck` uses the
CPython limited API with a 3.8 floor and links to `python3.lib`. Its
`page_count(str)` method uses DjVuLibre's UTF-8 filename API, processes
the decoder message queue and releases the GIL during document access.

### Native MSVC build

From an x64 Native Tools Command Prompt, select the x64 interpreter that
provides `include\Python.h`, `libs\python3.lib` and `python3.dll`. The
following command builds both configurations, tests the Release extension
in a fresh interpreter and archives the Release kit after the checks pass.

```bat
py -3.12-64 tests\master2\windows-build.py --build x64 --sdk "%TEMP%\djvu-x64-msvc.zip"
```

### MinGW cross-build

Use the installed x64 prefix from the previous cross-compilation steps
and a genuine Windows AMD64 CPython SDK. For example, the Python Software
Foundation's NuGet package `python` 3.12.10 has the SDK in `tools/`.
The SHA-256 of the .nupkg used for this check is
`0eb85c2dfccccf1b17352de4c397f69194035b7d37149eacc16f1147d93de3b8`.
Keep the package outside the checkout. The script downloads nothing.

```sh
python3 tests/master2/windows-sdk.py \
  --mingw "$work/install-x86_64-w64-mingw32" \
  --python-sdk "$HOME/cpython-x64/tools" \
  --output "$work/djvu-x64-mingw.zip"
```

The check inspects AMD64 PE headers, the Python initialization export,
the extension's imports from DjVuLibre and Python, and the MinGW runtime
imports. Use a fresh output name. For identical input files and the same
MinGW toolchain, rebuilding the kit at another path should produce the
same ZIP bytes. Rebuilding the underlying DLL from source can change it.

### Run the extension

Unpack the ZIP on Windows. The sample below uses the MinGW kit. In
`C:\mingw-runtime` place `libstdc++-6.dll`, `libgcc_s_seh-1.dll` and
`libwinpthread-1.dll` from the exact x64 POSIX toolchain used to build
the DLL. For MSVC, use the matching Visual C++ runtime and omit
`--runtime`. Run from the checkout so the sample document is available.

```bat
py -3.12-64 -I -S tests\master2\windows-sdk.py --check C:\djvu-sdk --runtime C:\mingw-runtime --sample doc\lizard2002.djvu
```

The test starts a separate Python process, imports the compiled module,
checks missing files and invalid arguments, then counts two pages in the
original document and a copy with a Cyrillic filename. The parent deletes
the copy after the reader exits. DjVuLibre can hold file references after
the caller releases its document. Temporary-file cleanup may otherwise
fail on Windows with a sharing violation. To exercise the same C extension on Linux
with a locally installed DjVuLibre, use a prefix with `include/libdjvu`
and `lib/libdjvulibre.so`. This checks the extension logic separately
from Windows loading and requires the Linux CPython development headers.

```sh
python3 tests/master2/windows-sdk.py --linux "$HOME/djvulibre-install"
```

## Boot an offline QEMU guest

Use a Debian 13 Linux host with Python 3 and QEMU 10.0 machine support.
The launcher uses QEMU's software CPU emulator (TCG), two virtual CPUs
and local storage. It configures no guest network adapter, shared folders
or remote display. Installation and normal boots need a local GTK desktop.

| Profile | Machine | Firmware | Guest RAM | System disk |
| --- | --- | --- | --- | --- |
| `x86` | i440FX | SeaBIOS | 2 GiB | IDE |
| `x64` | Q35 | OVMF UEFI | 4 GiB | SATA |
| `arm64` | Arm virt, GICv3 | AAVMF UEFI | 4 GiB | NVMe |

Install the host packages `qemu-system-common`, `qemu-system-data`,
`qemu-system-gui`, `qemu-utils` and `seabios`. For x86 and x64 use
`qemu-system-x86`, adding `ovmf` for x64. For ARM64 use `qemu-system-arm`
and `qemu-efi-aarch64`. Keep the Debian directory layout under the QEMU
prefix so the launcher can find the firmware.

### Test the emulators without Windows

Run the profiles installed on the host. Each smoke test uses 512 MiB of
guest RAM, a temporary 256 MiB virtual disk and a blank read-only disc.
It checks the two CPUs, the disk modes, absence of networking, KVM status
and the change in the guest program counter during firmware execution.
It uses QMP over standard I/O and removes its temporary files on exit.

```sh
python3 tests/master2/windows-vm.py x86 --smoke
python3 tests/master2/windows-vm.py x64 --smoke
python3 tests/master2/windows-vm.py arm64 --smoke
```

These checks cover firmware startup only. Windows setup, drivers, the GTK
display and DjVuLibre runtime tests require separate verification.

### Install and restart a guest

Supply a licensed local ISO for the chosen architecture. Use a Windows
edition compatible with the listed devices and offline setup. These
profiles provide no virtual TPM or Secure Boot configuration. ARM64 is
experimental and needs compatible guest drivers. The launcher does not
download Windows, configure activation or change setup requirements.

```sh
vm=tests/master2/windows-vm.py
state="$HOME/djvu-vms"
python3 "$vm" x64 --state "$state" --install "$HOME/iso/windows-x64.iso"
```

Use `x86` or `arm64` with the corresponding ISO for another guest. Select
the virtual disk during setup. Shut down from inside the guest before
restarting. Each profile gets a private subdirectory under `--state`,
outside the checkout. Its sparse `system.qcow2` can grow to 80 GiB.
UEFI profiles store a separate `vars.fd`. Keep these files together.
A second `--install` refuses to overwrite an existing profile.

```sh
python3 "$vm" x64 --state "$state" --start
```

To resume setup with the disc still attached, pass the installer ISO to
`--start --media`. The system disk takes priority on subsequent boots.

### Transfer a local test fixture

After the cross-build above, keep the same `$work` directory and run this
from the repository root with `xorriso` available. The runtime DLL names
match the Debian MinGW-w64 POSIX toolchains used in that build. Confirm the
imports again when switching compilers. This disc is for local testing.

```sh
set -eu
vm=tests/master2/windows-vm.py
state="$HOME/djvu-vms"
test -d "$work"
test ! -e "$work/djvu-test.iso"
mkdir "$work/disc"
for arch in x86 x64 arm64; do
  case "$arch" in
    x86) target=i686-w64-mingw32; unwind=libgcc_s_dw2-1.dll ;;
    x64) target=x86_64-w64-mingw32; unwind=libgcc_s_seh-1.dll ;;
    arm64) target=aarch64-w64-mingw32 ;;
  esac
  bin="$work/install-$target/bin"
  files="$work/disc/$arch"
  mkdir "$files"
  cp "$bin/read.exe" "$bin/libdjvulibre-21.dll" doc/lizard2002.djvu "$files/"
  if test "$arch" = arm64; then
    llvm=$(dirname "$(command -v "$target-g++")")/..
    cp "$llvm/$target/bin/libc++.dll" "$llvm/$target/bin/libunwind.dll" "$files/"
    continue
  fi
  for dll in "$unwind" libstdc++-6.dll libwinpthread-1.dll; do
    path=$("$target-g++" -print-file-name="$dll")
    test "$path" != "$dll"
    cp "$path" "$files/"
  done
done
xorriso -as mkisofs -J -R -V DJVUTEST -o "$work/djvu-test.iso" "$work/disc"
python3 "$vm" x64 --state "$state" --start --media "$work/djvu-test.iso"
```

In a guest Command Prompt, replace `D:` with the optical drive letter.
Use the matching directory for each guest.

```bat
cd /d D:\x64
read.exe lizard2002.djvu 2
echo %ERRORLEVEL%
```

Repeat with the x86 and ARM64 VMs using `D:\x86` and `D:\arm64`,
respectively. Record the Windows version, guest architecture and exit code.
