# Opt-in Linux decoder isolation

The existing [limited reader](README.md#limited-linux-reader) applies process
limits only. The separate [Bubblewrap reader](../../tests/master2/sandbox-read.py)
adds a private mount, user, network, IPC, UTS and PID namespace, drops
capabilities, prevents further user namespaces and clears the decoder
environment. It mounts one input file and trusted install directories
read-only and uses private temporary storage. It never falls back to running
the decoder outside isolation if setup fails. It does not replace the
library API or change the default command-line tools.

Install an up-to-date [Bubblewrap](https://github.com/containers/bubblewrap)
package from the host distribution (for Debian/Ubuntu, `bubblewrap`).
The host must allow unprivileged user namespaces and support
`--disable-userns`. If it does not, use a correctly configured disposable
Linux VM; do not disable host restrictions to make the check pass.

```sh
bwrap --version
# Run only after installing a normal, trusted, non-sanitized build.
python3 tests/master2/sandbox-read.py "$prefix" text "$src/doc/lizard2002.djvu" --page 1
python3 tests/master2/sandbox-read.py "$prefix" pgm "$src/doc/lizard2002.djvu" > "$work/page.pgm"
# If private codec libraries are necessary, add --codec-prefix "$codecs".
```

The example binds host system tools and libraries under /usr and loader
paths, but does not bind home directories, desktop sockets or the full
host root. Use a dedicated minimal build/runtime machine with no secrets
in mounted directories; both application prefixes must be trusted, contain
only the intended installed files and be inaccessible to modification by
untrusted parties. The caller must control the input path.

Virtual memory, CPU time and core dumps are bounded; the parent also
enforces a wall-clock deadline. Output is written to the caller's stdout
(no inherited stdin). The consumer must apply an output-size limit,
and a production deployment should impose process/aggregate memory and
temporary-storage quotas using its service manager or cgroups. This is
defense in depth, not a fully hardened production sandbox: there is no
custom seccomp profile, system libraries and selected directories remain
readable, and a kernel or sandbox vulnerability can undermine isolation.
Only bundled/standalone local documents are supported; indirect DjVu files
requiring sibling files are not mounted. Test in-process library consumers,
Windows and Android isolation separately before claiming coverage.

Acceptance: on a namespace-capable Linux host, compare the first page in
text and PGM modes on all six bundled documents against the normal
trusted reader; check exit status and exact output. Test with a benign
fixture and an intentionally small wall/CPU/memory budget. Confirm
namespace setup failure terminates without an unisolated invocation.
These checks are not a substitute for the full regression suite.

The restricted development host had Bubblewrap 0.12.0, but opening the
private network namespace failed with a permission error. The configuration
unit tests passed; end-to-end isolated decoding still requires a capable host.
