# Local sanitizer builds (Linux)

These are developer/release checks, not production runtime dependencies.
The normal build, installed headers, SONAME and C++11 minimum are unchanged.
Use a trusted clean `master2` checkout. Run on a disposable build host as an
ordinary user. Install the native Linux build prerequisites from the
[build guide](README.md#stage-1-build-and-packaging-checks) and a compiler with
its matching sanitizer runtimes. For Debian/Ubuntu, the distribution
`build-essential`, `clang` and matching compiler runtime packages are options;
check the exact packages for the compiler version using the package manager.

The [driver](../../tests/master2/sanitizers.py) supports GCC and Clang on
Linux. It creates a separate source snapshot, instruments C and C++ and
links with the selected compiler. Its default full build uses the configured
local codecs. For the private codec prefix follow [codecs.md](codecs.md)
and pass `--codec-prefix "$codecs"` to require the pinned profile. Codec libraries
are not instrumented just by instrumenting DjVuLibre; instrument those
in a separate dependency build if coverage is required.

```sh
work=$(mktemp -d)
# First check toolchain support without building DjVuLibre.
CC=gcc CXX=g++ python3 tests/master2/sanitizers.py "$work/probe" --probe
# Explicitly select a fresh directory for each run.
CC=gcc CXX=g++ python3 tests/master2/sanitizers.py "$work/address" --mode asan-ubsan -j 2
CC=gcc CXX=g++ python3 tests/master2/sanitizers.py "$work/leaks" --mode lsan -j 2
# Optional smaller configuration with codecs and XML disabled.
CC=gcc CXX=g++ python3 tests/master2/sanitizers.py "$work/small" --profile small -j 2
```

[AddressSanitizer](https://clang.llvm.org/docs/AddressSanitizer.html) checks
memory access; [UBSan](https://clang.llvm.org/docs/UndefinedBehaviorSanitizer.html)
checks selected undefined operations; [LSan](https://clang.llvm.org/docs/LeakSanitizer.html)
checks leaks. ASan+UBSan enables leak detection as well, while the independent
LSan build isolates leak diagnostics. The runtime can need large virtual
address space; do not combine this build with the limited-reader address-space
cap. A host that prohibits sanitizer runtime operation is not a passing host.

The driver runs the existing native regression suite using `make check`.
Logs, compiler probes and `summary.json` remain local. Reports from the
sanitizer runtimes have their own directory so a regression test expecting a
nonzero exit cannot silently discard a diagnostic. Any failed subprocess or
nonempty report directory fails the run. Review the build/check logs too.
A successful probe does not establish that the library was tested. Do not
ship or replace release packages with instrumented builds. Native Windows,
Android, all-page installed tests, optional dependency instrumentation and
ABI/release verification remain separate gates. Passing the suite is not
proof that all inputs are secure.

## Configuration validation

The mock configuration tests passed. On the restricted Linux development host,
GCC 14.2 compiled the C toolchain probes, but LeakSanitizer could not run
under the host restrictions (both profiles exited nonzero). No complete
instrumented DjVuLibre build or regression run was verified there.
