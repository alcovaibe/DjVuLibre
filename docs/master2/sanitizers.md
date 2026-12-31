# Local sanitizer builds (Linux)

These are developer/release checks, not production runtime dependencies.
Instrumentation does not change the normal build, SONAME or C++11 minimum.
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
CC=gcc CXX=g++ python3 tests/master2/sanitizers.py "$work/undefined" --mode ubsan -j 2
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

## MiniExp numeric regressions

With GCC 14.2 on Linux x86-64 at `eae819d`, `lizard-text` stopped while
parsing −3. The old inline encoder shifted a negative signed integer left
by two. A second reproducer passed `DBL_MAX` to `miniexp_double` and hit
an out-of-range conversion to `int` before the old round-trip test.
The library now checks the signed payload range first and converts only
values in that range. Fractional values and numbers outside the range
retain their floating representation, including infinities and NaNs.

The mandatory [C test](../../tests/master2/miniexp-numbers.c) checks both
ends of the payload, adjacent values, −3, `INT_MIN`, `INT_MAX`, fractional
and extreme doubles, and nonfinite numbers when the macros are available.
It compares complete tags using multiplication within the representable
range. [See the migration note](cxx11.md#miniexp-integer-compatibility)
for applications containing the old inline code.

Both `ubsan` and the default `asan-ubsan` now include
`-fsanitize=undefined,float-cast-overflow` and
`-fno-sanitize-recover=all`. The latter mode also enables address and
leak checking. The independent `ubsan` mode runs the full native suite
for the selected profile without requiring the address or leak runtime.
To reproduce the numeric check, use a clean checkout and run the
`--mode ubsan` command above. Check `summary.json`, `reports/` and
`check.log`. Instrument both the client and the library. Instrumenting a
client alone only covers calls compiled into that client.

### Validation on Linux x86-64

* With the old header, the new test stopped at the first negative
  boundary in C11, C++11 and C++17. GCC did not diagnose that shift
  in C++98 mode. With the new header all four modes passed against
  both the old and new shared libraries.
* A separate optimized C11 run with UBSan checked all 4,294,967,296
  values of a 32-bit `int`. The reference reduced each input modulo
  2^30 into the signed payload range and computed `4 * payload + 3`
  in 64-bit arithmetic. Both the full tag and decoded value matched.
  This exhaustive sweep is outside normal `make check`.
* Both `--mode ubsan` profiles passed with empty report directories.
  The full build printed 80 PASS lines and the minimal build printed 73.
  A separate full static UBSan build produced identical pixels, text
  and XML to the earlier release build for all 219 pages.
* A minimal static ASan+UBSan run passed with leak detection off for
  that experiment only. The default driver probe failed in LeakSanitizer on
  this host before reaching the library. Leak checking remains enabled
  by default and its result is unverified here.
