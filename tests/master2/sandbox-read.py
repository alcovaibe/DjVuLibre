#!/usr/bin/env python3
"""Read one bundled/local DjVu page inside an opt-in Linux Bubblewrap sandbox."""
import argparse
import os
from pathlib import Path
import resource
import shutil
import signal
import subprocess
import sys

# Reuse the same conservative resource-limit semantics as limited-read.py.
def lower_limit(kind, value):
    soft, hard = resource.getrlimit(kind)
    cap = min(v for v in (value, soft, hard) if v != resource.RLIM_INFINITY)
    resource.setrlimit(kind, (cap, cap))


def command(bwrap, prefix, document, mode, page, codecs=None):
    cmd = [bwrap, '--unshare-user', '--unshare-pid', '--unshare-net',
           '--unshare-ipc', '--unshare-uts', '--disable-userns',
           '--new-session', '--die-with-parent', '--cap-drop', 'ALL',
           '--clearenv', '--setenv', 'PATH', '/usr/bin:/bin',
           '--setenv', 'HOME', '/tmp', '--setenv', 'LC_ALL', 'C',
           '--ro-bind', '/usr', '/usr', '--dev', '/dev', '--proc', '/proc',
           '--tmpfs', '/tmp', '--dir', '/input']
    # Preserve the loader paths on both merged-/usr and separate-/usr Linux.
    for name in ('/bin', '/lib', '/lib64', '/lib32'):
        path = Path(name)
        if path.is_symlink():
            cmd += ['--symlink', os.readlink(path), name]
        elif path.is_dir():
            cmd += ['--ro-bind', name, name]
    if Path('/etc/ld.so.cache').is_file():
        cmd += ['--ro-bind', '/etc/ld.so.cache', '/etc/ld.so.cache']
    cmd += ['--ro-bind', str(prefix), '/app',
            '--ro-bind', str(document), '/input/document.djvu']
    libraries = '/app/lib:/app/lib64'
    if codecs:
        cmd += ['--ro-bind', str(codecs), '/codecs']
        libraries += ':/codecs/lib:/codecs/lib64'
    cmd += ['--setenv', 'LD_LIBRARY_PATH', libraries, '--chdir', '/tmp', '--']
    if mode == 'pgm':
        cmd += ['/app/bin/ddjvu', '-format=pgm', f'-page={page}', '/input/document.djvu', '-']
    else:
        cmd += ['/app/bin/djvutxt', f'--page={page}', '/input/document.djvu']
    return cmd


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('prefix', type=Path, help='trusted staged DjVuLibre installation')
    parser.add_argument('mode', choices=('text', 'pgm'))
    parser.add_argument('file', type=Path, help='one local regular DjVu file')
    parser.add_argument('--codec-prefix', type=Path, help='trusted private dependency installation')
    parser.add_argument('--page', type=int, default=1)
    parser.add_argument('--memory-mib', type=int, default=256)
    parser.add_argument('--cpu-seconds', type=int, default=30)
    parser.add_argument('--wall-seconds', type=int, default=45)
    args = parser.parse_args()
    if not sys.platform.startswith('linux') or min(args.page, args.memory_mib,
            args.cpu_seconds, args.wall_seconds) < 1:
        parser.error('Linux and positive page/budgets required')
    prefix, document = args.prefix.resolve(), args.file.resolve()
    codecs = args.codec_prefix.resolve() if args.codec_prefix else None
    if not document.is_file() or not prefix.is_dir() or prefix == Path('/'):
        parser.error('select a local file and a dedicated trusted install')
    if codecs and (not codecs.is_dir() or codecs == Path('/')):
        parser.error('select a dedicated trusted codec install')
    executable = prefix / 'bin' / ('ddjvu' if args.mode == 'pgm' else 'djvutxt')
    if not executable.is_file() or not executable.resolve().is_relative_to(prefix):
        parser.error('decoder must be installed inside the selected prefix')
    if not os.access(executable, os.X_OK):
        parser.error('decoder is not executable')
    bwrap = shutil.which('bwrap')
    if not bwrap:
        parser.error('Bubblewrap (bwrap) is required; no unsandboxed fallback')
    cmd = command(bwrap, prefix, document, args.mode, args.page, codecs)
    lower_limit(resource.RLIMIT_CORE, 0)
    lower_limit(resource.RLIMIT_CPU, args.cpu_seconds)
    lower_limit(resource.RLIMIT_AS, args.memory_mib * 1024 * 1024)
    proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, start_new_session=True,
                            close_fds=True)
    try:
        return proc.wait(timeout=args.wall_seconds)
    except (subprocess.TimeoutExpired, KeyboardInterrupt):
        # Bubblewrap's parent-death handling and private PID namespace also
        # terminate children; do not retry outside isolation.
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        proc.wait()
        print('Sandbox read interrupted or exceeded wall-clock budget', file=sys.stderr)
        return 124


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, OverflowError) as error:
        sys.exit(f'Sandbox read failed: {error}')
