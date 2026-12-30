# Reproducing the C++11 quality checks

These tools run on the build host. They add no dependency to the installed
library. The [build guide](README.md) lists the native build prerequisites.
The following setup was tested on Linux x86-64 with GCC 14.2 and Python 3.12.

| Tool | Earlier check | C++11 check |
| --- | --- | --- |
| [clang-tidy](https://pypi.org/project/clang-tidy/23.1.8/) | 19.1.7 | 23.1.8 |
| [Bear](https://github.com/rizsotto/Bear/releases/tag/4.3.1) | 3.1.6 | 4.3.1 |
| [ShellCheck](https://github.com/koalaman/shellcheck/releases/tag/v0.12.0) | 0.10.0 | 0.12.0 |
| [Lizard](https://pypi.org/project/lizard/1.26.2/) | 1.26.2 | 1.26.2 |
| [CodeQL C++ bundle](https://github.com/github/codeql-action/releases/tag/codeql-bundle-v2.27.7) | CLI 2.27.7, cpp-queries 1.10.2 | Same versions |

## Set up the analysis environment

Run from the root of a clean `master2` checkout. The
[wheel requirements](../../tests/master2/analysis-requirements.txt) pin all five
distributions, including Lizard's two dependencies. The hashes apply to the
Linux x86-64 wheels. On other platforms use matching native tools and record
the versions. Bear and CodeQL are separate native programs.

```sh
set -eu
test "$(git branch --show-current)" = master2
work=$(mktemp -d)
python3 -m venv "$work/venv"
. "$work/venv/bin/activate"
python -m pip install --only-binary=:all: --require-hashes \
  -r tests/master2/analysis-requirements.txt
clang-tidy --version
lizard --version
shellcheck --version
```

If Bear is already on PATH, check `bear --version`. To reproduce the tested
Debian amd64 setup without changing system packages, use the following
commands on a host with glibc 2.39 or newer and libgcc-s1. The symlink keeps
the driver next to its companion library and wrapper in the unpacked tree.

```sh
curl -fLsS https://deb.debian.org/debian/pool/main/b/bear/bear_4.3.1-1_amd64.deb \
  -o "$work/bear.deb"
echo "13eb2434fc010b3f378f9e9b71172f7f01429a07feaa39c3278dd8d906f10017  $work/bear.deb" | sha256sum -c -
dpkg-deb -x "$work/bear.deb" "$work/bear"
ln -s "$work/bear/usr/libexec/bear/bin/bear-driver" "$work/venv/bin/bear"
bear --version
```

## Run the checks

Use a fresh output directory for each run. The [driver](../../tests/master2/analyze.py)
copies tracked working files before configuring the build. New source files
must be tracked to be included. Keep the environment active between steps.

For the migration profile, set `codecs` to the absolute path of the private
`prefix` installed by [codec_sources.py](../../tests/master2/codec_sources.py)
with `--linux`. Set these variables before starting the analysis. For a build
with system codecs omit the three path settings.

```sh
export CXXFLAGS=-std=c++11
export CPPFLAGS="-I$codecs/include"
export LDFLAGS="-L$codecs/lib"
export LD_LIBRARY_PATH="$codecs/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
```

Run each tool separately so earlier checks leave their results available.

```sh
python tests/master2/analyze.py "$work/tidy" --only clang-tidy -j 4
python tests/master2/analyze.py "$work/lizard" --only lizard
python tests/master2/analyze.py "$work/shell" --only shellcheck
```

The Python wheel provides `run-clang-tidy.py`. The driver also accepts
`run-clang-tidy` and passes the selected `clang-tidy` path to the runner.
This keeps the compiler probes and the parallel scan on the same binary.
The [four rules](../../.clang-tidy) and the threshold for Lizard remain unchanged.

The full scan covers included headers. A second check groups the internal
headers containing `override` declarations, including the guarded IW44
subclasses. Both C++11 and C++17 must accept them with `-pedantic-errors`.
See `header-c++11.log` and `header-c++17.log`. A generated header without
a required override must produce a `modernize-use-override` error. A disabled
header filter or a downgraded error fails this check. Public C API clients
are checked separately in the [header matrix](../../tests/master2/header-matrix.py).

### Compare the five CodeQL maintainability queries

Use the C++ Linux x64 archive from the bundle linked above. The SHA-256
of `codeql-bundle-cpp-linux64.tar.zst` is
`2488602f8d85350466e1ba7744d58ebde46ea23703ff8945fff2ac59d826a10e`.
Extract the bundle and add its `codeql` directory to PATH. Run the following
from the repository root to measure a committed revision in a fresh build.
The source snapshot comes from HEAD. Keep the database and logs local.

```sh
codeql version
codeql resolve queries tests/master2/quality.qls
mkdir "$work/source" "$work/build"
git archive HEAD | tar -xf - -C "$work/source"
(cd "$work/source" && NOCONFIGURE=1 ./autogen.sh)
(cd "$work/build" && "$work/source/configure" --prefix="$work/install")
codeql database create "$work/db" --language=cpp --source-root="$work/source" \
  --command="make -C $work/build -j4" --threads=4
codeql database analyze "$work/db" "$work/source/tests/master2/quality.qls" \
  --format=sarifv2.1.0 --output="$work/quality.sarif" --threads=4
```

### Security-extended profile

The existing local driver builds one CodeQL database and runs the quality
and official security-extended suites separately. Use the same reviewed
CodeQL bundle and a new private output path:

```sh
python3 tests/master2/analyze.py "$work/security-ql" --only codeql -j 2
```

Keep security.sarif local, review any results independently, and record
the actual revision and scope. No hosted scan, workflow or public report
is required. A successful quality analysis is not a security scan result.

## Migration checks

On [1a542b9](https://github.com/alcovaibe/DjVuLibre/commit/1a542b977c4169a5a0ce1b0fe50959eaff83f47a),
Bear 3.1.6 captured 84 commands and Bear 4.3.1 captured 79. Both covered the
same 79 source files. The five duplicate commands in the older recording
differed only by object output names. With either database clang-tidy 23.1.8
reported no diagnostics under the four enabled rules. Lizard counted 3,512
functions, 158 above complexity 15, with a maximum of 111. ShellCheck 0.12.0
passed the four scripts selected by the driver.

The migration build used `-std=c++11`, libjpeg-turbo 3.2.2, libtiff 4.7.2
and zlib 1.4. The 79 original files and `LegacyExports.cpp` made up
80 entries. Clang-tidy reported no diagnostics for the four enabled rules.
The GCC ELF and LLVM-MinGW export code is conditional and is covered
by the [binary comparison](cxx11.md). The header probes exercise 30
headers in C++11 and C++17 modes. ShellCheck passed the same four scripts.
Lizard counted 3,519 functions, 158 above complexity 15, with a maximum
of 111. Its source count includes conditional implementations.
