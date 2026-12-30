#!/usr/bin/env python3
"""Run local quality and security checks on tracked files, without uploads or source edits."""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
TOOLS = {
    'codeql': ['codeql', 'autoreconf', 'make'],
    'clang-tidy': ['clang-tidy', 'run-clang-tidy', 'bear', 'autoreconf', 'make'],
    'lizard': ['lizard'],
    'shellcheck': ['shellcheck'],
}
CHECKS = ('-*,readability-duplicate-include,readability-redundant-declaration,'
          'modernize-use-override,performance-for-range-copy')


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT, text=True)


def run(cwd, log, *args):
    print(f'Running {args[0]} (log: {log.name})', flush=True)
    with log.open('wb') as stream:
        subprocess.run(args, cwd=cwd, stdout=stream, stderr=subprocess.STDOUT, check=True)


def codeql(src, out, jobs):
    db = out / 'database'
    run(src, out / 'codeql-build.log', 'codeql', 'database', 'create', db,
        '--language=cpp', f'--source-root={src}', f'--command=make -j{jobs}',
        f'--threads={jobs}')
    profiles = (
        ('quality', 'tests/master2/quality.qls', 'codeql.log'),
        ('security', 'codeql/cpp-queries:codeql-suites/cpp-security-extended.qls',
         'codeql-security.log'),
    )
    counts = {}
    for name, suite, log in profiles:
        sarif = out / f'{name}.sarif'
        run(src, out / log, 'codeql', 'database', 'analyze', db,
            suite, '--format=sarifv2.1.0', f'--output={sarif}',
            f'--threads={jobs}')
        runs = json.loads(sarif.read_text())['runs']
        if not runs:
            raise ValueError(f'CodeQL returned no runs for {name}')
        counts[name] = dict(Counter(item['ruleId'] for r in runs
                                    for item in r.get('results', [])))
    return counts['quality'], counts['security']


def tidy(src, out, jobs):
    db = out / 'compile_commands.json'
    run(src, out / 'bear.log', 'bear', '--output', db, '--', 'make', f'-j{jobs}')
    files = {str((Path(entry['directory']) / entry['file']).resolve())
             for entry in json.loads(db.read_text())}
    if not files:
        raise ValueError('Bear captured no compilation commands')
    log = out / 'clang-tidy.log'
    run(src, log, 'run-clang-tidy', '-p', out, '-j', str(jobs), '-quiet',
        '-warnings-as-errors=modernize-use-override',
        '-config', json.dumps({'Checks': CHECKS}))
    warnings = re.findall(r'warning: .*?\[([\w.-]+)\]$', log.read_text(), re.M)
    return {'translation_units': len(files), 'diagnostics': dict(Counter(warnings))}


def lizard(src, out):
    report = out / 'complexity.csv'
    with report.open('wb') as stream, (out / 'lizard.log').open('wb') as log:
        subprocess.run(['lizard', '-l', 'cpp', '--csv', 'libdjvu', 'tools', 'xmltools'],
                       cwd=src, stdout=stream, stderr=log, check=True)
    with report.open(newline='') as stream:
        scores = [int(row[1]) for row in csv.reader(stream)]
    return {'functions': len(scores), 'maximum_ccn': max(scores),
            'ccn_above_15': sum(score > 15 for score in scores)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='new directory outside this checkout')
    parser.add_argument('--only', choices=TOOLS, help='run one tool (default: all four)')
    parser.add_argument('-j', '--jobs', type=int, default=2)
    args = parser.parse_args()
    tools = [args.only] if args.only else list(TOOLS)
    out = args.output.resolve()
    if args.jobs < 1:
        parser.error('jobs must be positive')
    if out == ROOT or ROOT in out.parents or out.exists() or ' ' in str(out):
        parser.error('use a new path outside the checkout, without spaces')
    if git('branch', '--show-current').strip() != 'master2':
        parser.error('run from a master2 checkout')
    missing = {exe for tool in tools for exe in TOOLS[tool] if not shutil.which(exe)}
    if missing:
        parser.error('missing programs: ' + ', '.join(sorted(missing)))
    out.mkdir(mode=0o700, parents=True)
    src = out / 'source'
    src.mkdir()
    for path in git('ls-files', '-z').split('\0'):
        if not path:
            continue
        dest = src / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / path, dest, follow_symlinks=False)

    summary = {'commit': git('rev-parse', 'HEAD').strip(),
               'tracked_edits': bool(git('status', '--porcelain', '-uno'))}
    if 'shellcheck' in tools:
        scripts = ['autogen.sh', *sorted((src / 'tests/master2').glob('*.sh'))]
        run(src, out / 'shellcheck.log', 'shellcheck', *scripts)
        summary['shellcheck'] = {'scripts_passed': len(scripts)}
    if 'lizard' in tools:
        summary['lizard'] = lizard(src, out)
    if 'codeql' in tools or 'clang-tidy' in tools:
        run(src, out / 'configure.log', './autogen.sh', f'--prefix={out}/install')
    if 'codeql' in tools:
        summary['codeql'], summary['codeql-security'] = codeql(src, out, args.jobs)
    if 'clang-tidy' in tools:
        if 'codeql' in tools:
            run(src, out / 'clean.log', 'make', 'clean')
        summary['clang-tidy'] = tidy(src, out, args.jobs)
    result = json.dumps(summary, indent=2, sort_keys=True)
    (out / 'summary.json').write_text(result + '\n')
    print(result)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f'Analysis failed: {error}')
