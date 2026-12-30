# Local Windows ARM64 development kit

Build this kit on Linux for native ARM64 Windows. It includes the DjVuLibre
DLL, its MinGW import library, two public C headers, 17 command-line tools,
language resources, an independently linked C client and source, codec and
C++ runtime DLLs, notices and SHA-256 checksums. The build runs locally and
does not publish a release or create an installer.

## Prepare the inputs

The verified host setup used Debian 13 x86-64, Python 3 with `pefile`,
Autoconf, Automake, Libtool, GNU Make, CMake 3.31.6 and Ninja 1.12.1.
Use the [LLVM-MinGW UCRT toolchain](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215)
with the `aarch64-w64-mingw32` target. The tested host archive was
`llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64.tar.xz` with SHA-256
`7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be`.

Prepare the following patched Debian source packages. Keep their
`debian/copyright` files. Use the same signed Debian source indexes or
an archived snapshot when the mirror has newer revisions.

| Directory under `sources/` | Debian source version | Linkage |
| --- | --- | --- |
| `libjpeg-turbo` | `1:2.1.5-4` | `libjpeg-62.dll`, IJG v6b API |
| `tiff` | `4.7.0-3+deb13u3` | `libtiff.dll`, JPEG and Deflate enabled |
| `zlib` | `1:1.3.dfsg+really1.3.1-1+deb13u1` | Static inside libtiff |

For example, on a host with matching `deb-src` entries, run these commands
from the repository root. Use a fresh working directory without spaces
for Autotools and Libtool.

```sh
set -eu
work=$(mktemp -d)
mkdir "$work/sources" "$work/djvu"
git archive master2 | tar -xf - -C "$work/djvu"
(
  cd "$work/sources"
  apt-get source --download-only libjpeg-turbo=1:2.1.5-4 \
    tiff=4.7.0-3+deb13u3 zlib=1:1.3.dfsg+really1.3.1-1+deb13u1
  for source in libjpeg-turbo tiff zlib; do
    dpkg-source -x "${source}_"*.dsc "$source"
  done
)
```

## Build and verify

Set `llvm` to the unpacked toolchain prefix. The script expects a fresh
output directory outside the exported source tree.

```sh
llvm="$HOME/llvm-mingw"
cd "$work/djvu"
NOCONFIGURE=1 ./autogen.sh
python3 tests/master2/windows-arm64.py --llvm "$llvm" \
  --sources "$work/sources" --work "$work/arm64" -j 2
cd "$work/arm64"
python3 "$work/djvu/tests/master2/windows-arm64.py" \
  --verify djvulibre-windows-arm64.zip
(cd sdk && sha256sum --check SHA256SUMS)
```

The build produces `sdk/` and `djvulibre-windows-arm64.zip`. Record the
printed archive digest separately. The verifier checks the file manifest,
PE machine and file types, DjVuLibre and codec imports, and symbol
resolution against each included DLL. It leaves Windows system APIs to
the operating system. The checksums detect changes to individual files.
Use a trusted copy of the archive digest to verify provenance.

The build uses software JPEG without SIMD, TIFF, XML and LLVM's own
stack-probe builtins. The Debian zlib source omits the Windows DLL
resource, so the build selects the static library target. The kit includes
`libc++.dll` and `libunwind.dll` from the same LLVM-MinGW ARM64 prefix.
Libtool can report path conversion diagnostics for uninstalled launchers
if `winepath` is missing. The native test in `make check` is skipped during
cross-compilation.

## Test on Windows ARM64

Unpack the ZIP into a fresh directory. Keep all files in `bin` together.
Copy the repository's `doc/lizard2002.djvu` next to `bin` and run the
following commands from that directory in a native ARM64 Command Prompt.

```bat
bin\read.exe lizard2002.djvu 2
bin\djvused.exe lizard2002.djvu -e n
bin\ddjvu.exe -page=1 -format=tiff -quality=80 lizard2002.djvu jpeg.tif
bin\ddjvu.exe -page=1 -format=tiff -quality=deflate lizard2002.djvu deflate.tif
bin\ddjvu.exe -page=1 -format=pdf lizard2002.djvu first.pdf
```

Check the exit code after each command. The reader should render both
pages and return zero. The editor should print `2`. Inspect the two TIFFs
and the single-page PDF. Record the guest architecture, Windows version
and archive digest with the results. A cross-build, PE verification or
[QEMU firmware smoke test](windows-build.md#test-the-emulators-without-windows)
does not establish that the programs ran on Windows.

This software is based in part on the work of the Independent JPEG Group.
See `COPYING`, `COPYRIGHT` and `notices/` in the kit for the license texts
and acknowledgments.
