# Windows package acceptance and release notes

See the [Windows release notes and download inventory](windows-releases.md)
for historical versions, checksums and the 2020 PDF export question.

[Issue 43](https://github.com/alcovaibe/DjVuLibre/issues/43) describes files
left behind after uninstalling DjVuLibre 3.5.28 with DjView 4.12 on Windows 10.
The historical installer depended on a particular NSIS log format. The
original report does not establish why cleanup failed on that machine.

The [NSIS script](../../win32/djvulibre/djvulibre.nsi) builds separate
x86 and x64 combined packages. Archived packages keep their original
uninstaller. The [x64 development kit](windows-build.md#build-a-local-x64-sdk-for-python-clients)
is built separately for local tests. See the [P1 log](p1.md) for
measured results and limits.

## Build from a clean stage

Use an MSYS2 shell at the repository root, GNU sed, Python 3 and stock
Unicode NSIS 3 with `makensis` on PATH. Run the [staging script](../../win32/djvulibre/djvulibre-install.sh)
in the [Qt deployment environment](https://doc.qt.io/qt-6/windows-deployment.html)
used for the viewer. Use matching Release inputs from a single target
architecture. Review the versions, dependencies and redistribution terms
before any release.

The Linux staging checks used NSIS 3.13 and 3.11. Each compiled the
synthetic 22-file, 16-shortcut package for both architectures. This
checks installer generation. Native acceptance remains open.

| Variable | Expected input |
| --- | --- |
| `DJVU_ARCH` | `x86` by default, or `x64` for the 64-bit viewer and libraries |
| `DJVU_RELEASE` | [MSVC output](windows-build.md#build-all-tools-with-installed-windows-codec-libraries) with the 17 tools, libdjvulibre.dll and .lib, jpeg62.dll, tiff.dll and libz.dll. The historical x86 solution uses libjpeg.dll and libtiff.dll instead |
| `DJVIEW_SRC` | DjView source directory containing djview.pro and release/djview.exe. A djview.exe in DJVU_RELEASE takes precedence. |
| `DJVIEW_TRANSLATIONS` | Directory with the compiled DjView .qm files. If omitted, the script runs lrelease on djview.pro for the historical viewer build |
| `QTDIR` | Qt root matching DjView. Use the x64 Qt 6 MSVC kit for a Qt 6 x64 viewer. The x86 path still accepts a matching 32-bit Qt 5 kit |
| `VCREDIST` | Full path to the matching [Microsoft Visual C++ v14 runtime installer](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist), at least as new as the tools used to build the binaries |
| `OPENSSL_BIN` | Optional directory for an OpenSSL backend. Use libssl-3-x64.dll and libcrypto-3-x64.dll on x64, or the corresponding -3.dll pair on x86. An old x86 Qt 5 build can use its matching -1_1.dll pair. Omit for a native TLS backend |

For x86, keep a single matching codec pair in `DJVU_RELEASE` and a single
TLS pair in `OPENSSL_BIN` when supplied. Staging stops before creating
the target if it finds files from both codec layouts or both OpenSSL
versions. Even one leftover DLL from the other pair triggers this check.

Use a new private directory for each build. The versions below are examples.
Substitute the actual versions of both inputs.

```sh
work=$(mktemp -d)
export DJVU_ARCH=x64 DJVU_RELEASE=/c/work/x64/Release
export DJVIEW_SRC=/c/work/djview/src DJVIEW_TRANSLATIONS=/c/work/djview/translations
export QTDIR=/c/Qt/6.12.0/msvc2022_64 VCREDIST=/c/work/VC_redist.x64.exe
sh win32/djvulibre/djvulibre-install.sh "$work/stage"
python3 win32/djvulibre/installer-files.py "$work/stage" --arch "$DJVU_ARCH" --djvulibre 3.5.30 --djview 4.12
```

The example writes `DjVuLibre-3.5.30_DjView-4.12_x64_master2_Setup.exe` in
`$work`. For x86, use x86 inputs for the same commands. The x86 filename
keeps the previous format without the architecture suffix. These example
version strings do not establish that a specific DjView release builds
with a particular Qt version. Use the actual viewer build and run it
outside the development environment.

`windeployqt` selects release modules and plugins from the viewer imports.
The stage includes the tools, viewer, libraries, plugins, public
headers, translations, documentation, scripts, COPYING.txt and COPYRIGHT.txt.
Inspect these files before compiling. The [builder](../../win32/djvulibre/installer-files.py)
checks required files and directories, rejects links, ambiguous Windows
names and stale installers, and derives a destination length limit. It
checks the PE machine field of each staged EXE and DLL except the runtime
bootstrapper, which can be a 32-bit program even for x64. Independently
check the redistributable target, signatures, dependencies and versions. Run the
builder to supply the temporary NSIS include and enable warnings as errors.
Direct compilation of the .nsi file lacks the inventory.

## How removal works

The x64 package requires 64-bit Windows. It selects the native Program
Files folder and 64-bit registry view for installation and cleanup.
Setup checks the other registry view for an existing installation before
copying files. Remove that installation first because both architectures
share the file associations and shortcuts.

The same ordered paths generate setup's existence checks, file extraction
and the uninstaller's individual Delete instructions. There is no runtime
log parser. Setup refuses a conflicting package file or uninstaller. A
silent install also refuses an existing registration. Interactive setup
offers to run the registered uninstaller before rechecking the destination.
An older uninstaller still runs its own cleanup logic.

Under `HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\DjVuLibre+DjView`,
setup records InstallLocation, PackageID and NSIS:Language. The ID is a
digest of the component versions, paths and staged contents. It identifies
the package and provides no signature. Cleanup requires a matching ID and
location and a recognized language. Directories are removed from the leaves
up, only when empty. A locked payload file can stop removal after earlier
files have gone. Close the program holding it and retry. There is no rollback.

Setup records which shortcuts it created in the shared menu, shared desktop
and optional current-user Quick Launch folder. It saves prior machine-level
.djv and .djvu handlers when associations are enabled. Cleanup restores them
only if the current value still names Djview.DjVuFile. Windows per-user
default application choices are outside this registry check.

Ownership is tracked by path. A replacement at a package-owned file or
shortcut path can be removed. Keep personal files at other names. The
packaged runtime installer is removed with the files. A shared runtime
installed by it remains on the machine.

## Repeat the checks

Run the [packaging regression](../../tests/master2/installer-regression.py)
from the repository root. It builds a temporary fixture, checks rejected
inputs, compares the preprocessed install and removal paths and compiles
both x86 and x64 NSIS scripts. It also checks malformed and mismatched
PE headers. Linux exercises both staging paths using a stand-in for
`windeployqt`. These tests never launch setup or a real Qt application.

```sh
python3 tests/master2/installer-regression.py
```

For a disposable VM test, use an x86 MinGW compiler to generate an inert
program for the viewer, tools and runtime installer. The fixture directory
must be new. Keep this synthetic package out of release artifacts.

```sh
work=$(mktemp -d)
printf 'int main(void) { return 0; }\n' > "$work/stub.c"
i686-w64-mingw32-gcc -s -mwindows "$work/stub.c" -o "$work/stub.exe"
python3 tests/master2/installer-regression.py --fixture "$work/fixture" --stub "$work/stub.exe"
```

1. Snapshot an isolated guest. Record the OS, locale, registry view, package
   hash and pre-existing shortcuts. Set the test machine handlers for .djv
   and .djvu to Example.Reader and Initial.Reader respectively.
2. Run the fixture setup with `/S /D=C:\DjTest`. Compare its files with
   `fixture/staging area` by path and SHA-256, allowing the generated
   uninst.exe. Check the uninstall entry, both previous handlers, both
   new associations and the 14 default English shortcuts.
3. Add `user-owned.txt` and `doc/user-owned.txt` with known contents. Set
   the machine handler for .djvu to NewChoice.Reader. Repeat silent setup.
   Expect exit code 1 and no overwritten files.
4. Run `C:\DjTest\uninst.exe /S` and wait for the child uninstaller to
   finish. Only the two added files should remain. Check their contents,
   the absence of all created links and the uninstall entry, restoration
   of Example.Reader for .djv and preservation of NewChoice.Reader for .djvu.

## Native Windows acceptance still required

On disposable Windows snapshots repeat the lifecycle with real x86 and
x64 binaries. Verify that a package refuses a registered installation of
the other architecture. Check viewer startup, TLS, the runtime, paths with spaces and Cyrillic,
English, Russian and Spanish menus, disabled optional sections, a pre-existing
shortcut and an upgrade from a recorded older package. Compare App Paths,
Open With, machine handlers and user defaults before and after each run.
Check the menu and Quick Launch under the installing account.

From separate snapshots, verify refusal with a mismatched package ID or
location, an unsupported stored language and an occupied file path. Check
that preflight failure leaves files in place. Lock a payload file against
deletion, check the failure and retry after unlocking. Keep evidence outside
the application tree and restore the snapshot between tests.

## Downstream Windows release note template

For [issue 35](https://github.com/alcovaibe/DjVuLibre/issues/35), place the
completed note beside the matching download. Follow the [release channel
rules](README.md#keep-releases-distinct). Preserve archived files and author
credits. Use one entry per architecture and package revision.

| Field | Fill in before publication |
| --- | --- |
| Download | Filename, size, SHA-256, publication date in UTC and downstream tag |
| Components | DjVuLibre and DjView versions and commit IDs, upstream base, Qt, codecs, compiler, runtime and NSIS versions |
| Compatibility | CPU architecture, tested Windows builds, required runtime and upgrade path |
| Changes | Previous package identifier, user-visible changes, report links and known limitations |
| DjView PDF export | Available, unavailable or untested. Record the menu action, sample, pages selected, reopened PDF page count and visual result. |
| Command-line PDF export | Record a separate result for the bundled `ddjvu -format=pdf`. State whether extracted text and page order were checked. |
| Installer | Clean install, upgrade, uninstall and unrelated-file preservation results by scenario, with evidence links |
| Sources and notices | Corresponding source, patches, build instructions, original credits, licenses and checksum file |
