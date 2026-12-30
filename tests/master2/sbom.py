#!/usr/bin/env python3
"""Generate local Syft SBOMs and optionally match known CVEs against a local Grype DB."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]


def run(args, env, log, report=None):
    with log.open('wb') as errors:
        if report is None:
            subprocess.run(args, env=env, stdout=errors, stderr=subprocess.STDOUT, check=True)
        else:
            with report.open('wb') as output:
                subprocess.run(args, env=env, stdout=output, stderr=errors, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('prefix', type=Path, help='trusted staged install or unpacked release')
    parser.add_argument('output', type=Path, help='new report directory outside prefix and checkout')
    parser.add_argument('--codec-prefix', type=Path, help='optional separate staged dependency install')
    parser.add_argument('--scan', action='store_true', help='use local Grype database; no automatic update')
    args = parser.parse_args()
    roots = {'release': args.prefix.resolve()}
    if args.codec_prefix:
        roots['codecs'] = args.codec_prefix.resolve()
    out = args.output.resolve()
    if any(not p.is_dir() or p == Path('/') for p in roots.values()):
        parser.error('select specific trusted install directories')
    if out.exists() or any(out == p or p in out.parents for p in (ROOT, *roots.values())):
        parser.error('use a fresh report directory outside scanned paths and checkout')
    if any(not shutil.which(tool) for tool in (['syft', 'grype'] if args.scan else ['syft'])):
        parser.error('install Syft and, for --scan, Grype')
    out.mkdir(mode=0o700, parents=True)
    env = os.environ.copy()
    env.update(SYFT_CHECK_FOR_APP_UPDATE='false', GRYPE_CHECK_FOR_APP_UPDATE='false',
               GRYPE_DB_AUTO_UPDATE_CHECK='false', GRYPE_EXTERNAL_SOURCES_ENABLE='false')
    summary = {'status': 'failed', 'targets': {}, 'scan_requested': args.scan}
    try:
        run(['syft', 'version'], env, out / 'syft-version.log')
        if args.scan:
            run(['grype', 'version'], env, out / 'grype-version.log')
            run(['grype', 'db', 'status'], env, out / 'grype-db.log')
        for label, root in roots.items():
            native = out / f'{label}.syft.json'
            cdx = out / f'{label}.cdx.json'
            run(['syft', 'scan', f'dir:{root}', '-o', f'syft-json={native}',
                 '-o', f'cyclonedx-json={cdx}'], env, out / f'{label}-syft.log')
            packages = json.loads(native.read_text())['artifacts']
            cyclonedx = json.loads(cdx.read_text())
            if cyclonedx.get('bomFormat') != 'CycloneDX':
                raise ValueError(f'{label}: expected CycloneDX output')
            summary['targets'][label] = {
                'path': str(root), 'catalogued_packages': len(packages),
                'requires_dependency_reconciliation': True}
            if args.scan:
                if not packages:
                    raise ValueError(f'{label}: empty software inventory; reconcile dependencies first')
                report = out / f'{label}.grype.json'
                run(['grype', f'sbom:{native}', '-o', 'json'], env,
                    out / f'{label}-grype.log', report)
                matches = json.loads(report.read_text())['matches']
                summary['targets'][label]['advisory_matches'] = len(matches)
        summary['status'] = 'inventory-generated-review-required'
    finally:
        (out / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(json.dumps(summary, indent=2))


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        sys.exit(f'SBOM preparation failed: {error}')
