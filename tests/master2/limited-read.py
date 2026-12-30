#!/usr/bin/env python3
"""Read a local DjVu page under process limits on Linux, writing to stdout."""
import argparse
import os
from pathlib import Path
import resource
import sys


def lower_limit(kind, value):
    soft, hard = resource.getrlimit(kind)
    cap = min(v for v in (value, soft, hard) if v != resource.RLIM_INFINITY)
    resource.setrlimit(kind, (cap, cap))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('prefix', type=Path, help='trusted DjVuLibre installation')
    parser.add_argument('mode', choices=['text', 'pgm'])
    parser.add_argument('file', type=Path)
    parser.add_argument('--page', type=int, default=1)
    parser.add_argument('--memory-mib', type=int, default=256)
    parser.add_argument('--cpu-seconds', type=int, default=30)
    args = parser.parse_args()
    if not sys.platform.startswith('linux'):
        parser.error('this launcher requires Linux process limits')
    if min(args.page, args.memory_mib, args.cpu_seconds) < 1:
        parser.error('page number and budgets must be positive')
    prefix = args.prefix.resolve()
    document = args.file.resolve()
    if not document.is_file():
        parser.error('expected a local file')
    if args.mode == 'pgm':
        command = [str(prefix / 'bin/ddjvu'), '-format=pgm', f'-page={args.page}']
    else:
        command = [str(prefix / 'bin/djvutxt'), f'--page={args.page}']
    command.append(str(document))
    if args.mode == 'pgm':
        command.append('-')
    if not os.access(command[0], os.X_OK):
        parser.error(f'missing executable: {command[0]}')

    libs = [str(prefix / 'lib'), str(prefix / 'lib64'), os.getenv('LD_LIBRARY_PATH')]
    os.environ['LD_LIBRARY_PATH'] = os.pathsep.join(filter(None, libs))
    lower_limit(resource.RLIMIT_CORE, 0)
    lower_limit(resource.RLIMIT_CPU, args.cpu_seconds)
    lower_limit(resource.RLIMIT_AS, args.memory_mib * 1024 * 1024)
    os.execv(command[0], command)


if __name__ == '__main__':
    try:
        main()
    except (OSError, OverflowError, ValueError) as error:
        sys.exit(f'Cannot run with the requested limits: {error}')
