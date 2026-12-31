#!/usr/bin/env python3
"""Build a committed master2 snapshot with Linux C/C++ sanitizers and run make check."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
MODES = {
    'asan-ubsan': '-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all',
    'ubsan': '-fsanitize=undefined,float-cast-overflow -fno-sanitize-recover=all',
    'lsan': '-fsanitize=leak',
}


def run(args, cwd, env, log):
    with log.open('wb') as stream:
        subprocess.run(args, cwd=cwd, env=env, stdout=stream,
                       stderr=subprocess.STDOUT, check=True)


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT, text=True).strip()


def sanitizer_reports(out):
    return sorted(p.name for p in (out / 'reports').iterdir() if p.is_file())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='new private path outside source tree')
    parser.add_argument('--mode', choices=MODES, default='asan-ubsan')
    parser.add_argument('--profile', choices=('full', 'small'), default='full')
    parser.add_argument('--codec-prefix', type=Path, help='trusted private pinned codec installation (full only)')
    parser.add_argument('-j', '--jobs', type=int, default=2)
    parser.add_argument('--probe', action='store_true', help='only check compiler/runtime on benign C and C++ programs')
    args = parser.parse_args()
    out = args.output.resolve()
    if not sys.platform.startswith('linux') or args.jobs < 1:
        parser.error('Linux and a positive job count are required')
    if out == ROOT or ROOT in out.parents or out.exists() or ' ' in str(out):
        parser.error('choose a new path outside the source tree, without spaces')
    if not args.probe:
        if git('branch', '--show-current') != 'master2' or git('status', '--porcelain', '-uno'):
            parser.error('use a clean committed master2 checkout')
    codecs = args.codec_prefix.resolve() if args.codec_prefix else None
    if codecs and (args.profile != 'full' or args.probe or not codecs.is_dir() or ' ' in str(codecs)):
        parser.error('codec prefix requires a full build and a trusted directory without spaces')
    env = os.environ.copy()
    if codecs:
        env['CPPFLAGS'] = env.get('CPPFLAGS', '') + f' -I{codecs}/include'
        env['LDFLAGS'] = env.get('LDFLAGS', '') + f' -L{codecs}/lib'
        env['LD_LIBRARY_PATH'] = os.pathsep.join(filter(None, (str(codecs / 'lib'),
                                                               env.get('LD_LIBRARY_PATH'))))
    # Do not silently inherit sanitizer suppressions or preload tools.
    env.pop('LD_PRELOAD', None)
    cc, cxx = (env.get('CC', 'cc'), env.get('CXX', 'c++'))
    needed = [cc, cxx] + ([] if args.probe else ['git', 'tar', 'autoreconf', 'make'])
    missing = [exe for exe in needed if not shutil.which(exe)]
    if missing:
        parser.error('missing programs: ' + ', '.join(missing))
    out.mkdir(mode=0o700, parents=True)
    reports = out / 'reports'
    reports.mkdir()
    flags = '-O1 -g -fno-omit-frame-pointer ' + MODES[args.mode]
    env.update(CC=cc, CXX=cxx, CFLAGS=flags, CXXFLAGS='-std=c++11 ' + flags,
               LDFLAGS=env.get('LDFLAGS', '') + ' ' + MODES[args.mode],
               ASAN_OPTIONS=f'detect_leaks=1:halt_on_error=1:log_path={reports}/asan',
               UBSAN_OPTIONS=f'halt_on_error=1:print_stacktrace=1:log_path={reports}/ubsan',
               LSAN_OPTIONS=f'exitcode=23:log_path={reports}/lsan')
    summary = {'mode': args.mode, 'profile': args.profile,
               'compiler': cc, 'cxx': cxx, 'flags': flags,
               'scope': 'toolchain-only' if args.probe else 'make check',
               'status': 'failed'}
    if codecs:
        summary['codec_prefix'] = str(codecs)
    if not args.probe:
        summary['commit'] = git('rev-parse', 'HEAD')
    try:
        # Positive smoke: a tiny valid program checks both link and execution.
        for compiler, suffix in ((cc, 'c'), (cxx, 'cpp')):
            source = out / f'probe.{suffix}'
            binary = out / f'probe-{suffix}'
            source.write_text('int main(void) { return 0; }\n')
            run([compiler, *flags.split(), str(source), '-o', str(binary)],
                out, env, out / f'probe-{suffix}-build.log')
            run([binary], out, env, out / f'probe-{suffix}-run.log')
        if not args.probe:
            src = out / 'source'
            src.mkdir()
            archive = out / 'snapshot.tar'
            run(['git', 'archive', '-o', archive, 'HEAD'], ROOT, env, out / 'archive.log')
            run(['tar', '-xf', archive, '-C', src], out, env, out / 'extract.log')
            options = ['--prefix=' + str(out / 'install')]
            if codecs:
                options += ['--enable-pinned-codecs', f'--with-jpeg={codecs}', f'--with-tiff={codecs}']
            if args.profile == 'small':
                options += ['--without-jpeg', '--without-tiff', '--disable-xmltools',
                            '--disable-desktopfiles', '--disable-shared', '--enable-static']
            run(['./autogen.sh', *options], src, env, out / 'configure.log')
            run(['make', f'-j{args.jobs}'], src, env, out / 'build.log')
            run(['make', f'-j{args.jobs}', 'check'], src, env, out / 'check.log')
        if sanitizer_reports(out):
            raise ValueError('sanitizer diagnostics were written; review reports/')
        summary['status'] = 'passed'
    finally:
        summary['reports'] = sanitizer_reports(out)
        (out / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(json.dumps(summary, indent=2))


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f'Sanitizer check failed: {error}')
