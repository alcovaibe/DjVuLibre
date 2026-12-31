#!/usr/bin/env python3
"""Unit-test security tooling configuration without scans, downloads or real decoder inputs."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent


def module(name):
    spec = importlib.util.spec_from_file_location(name, HERE / (name + '.py'))
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


sanitizers = module('sanitizers')
sbom = module('sbom')
sandbox = module('sandbox-read')


class SecurityTools(unittest.TestCase):
    def test_sanitizer_modes(self):
        for mode, flags in sanitizers.MODES.items():
            with self.subTest(mode=mode), tempfile.TemporaryDirectory() as work:
                output = Path(work) / 'probe'
                with patch.object(sys, 'argv', ['sanitizers', str(output), '--probe',
                                                 '--mode', mode]), \
                        patch.object(sanitizers.shutil, 'which', return_value='/usr/bin/cc'), \
                        patch.object(sanitizers, 'run') as run:
                    sanitizers.main()
                self.assertEqual(len(run.call_args_list), 4)
                for call in run.call_args_list:
                    args, _, env, _ = call.args
                    self.assertIn(flags.split()[0], env['CFLAGS'])
                    self.assertIn(flags.split()[0], env['CXXFLAGS'])
                    self.assertIn(flags.split()[0], env['LDFLAGS'])
                    self.assertIn('detect_leaks=1', env['ASAN_OPTIONS'])
                    self.assertIn('log_path=', env['LSAN_OPTIONS'])
                summary = json.loads((output / 'summary.json').read_text())
                self.assertEqual(summary['status'], 'passed')
                self.assertEqual(summary['scope'], 'toolchain-only')

    def test_numeric_diagnostics_are_fatal(self):
        for mode in ('ubsan', 'asan-ubsan'):
            with self.subTest(mode=mode):
                flags = sanitizers.MODES[mode].split()
                checks = next(f for f in flags if f.startswith('-fsanitize='))
                enabled = checks.split('=', 1)[1].split(',')
                self.assertIn('undefined', enabled)
                self.assertIn('float-cast-overflow', enabled)
                self.assertIn('-fno-sanitize-recover=all', flags)

    def test_sanitizer_report_fails_even_on_zero_exit(self):
        with tempfile.TemporaryDirectory() as work:
            output = Path(work) / 'probe'

            def report(*args):
                (output / 'reports' / 'mock.123').write_text('mock diagnostic')

            with patch.object(sys, 'argv', ['sanitizers', str(output), '--probe']), \
                    patch.object(sanitizers.shutil, 'which', return_value='/usr/bin/cc'), \
                    patch.object(sanitizers, 'run', side_effect=report):
                with self.assertRaises(ValueError):
                    sanitizers.main()
            self.assertEqual(json.loads((output / 'summary.json').read_text())['status'], 'failed')

    def test_sbom_inventory_and_local_scan(self):
        for empty in (False, True):
            with self.subTest(empty=empty), tempfile.TemporaryDirectory() as work:
                root = Path(work) / 'prefix'
                root.mkdir()
                output = Path(work) / 'report'

                def fake_run(args, env, log, report=None):
                    self.assertEqual(env['GRYPE_DB_AUTO_UPDATE_CHECK'], 'false')
                    self.assertEqual(env['GRYPE_EXTERNAL_SOURCES_ENABLE'], 'false')
                    if args[:2] == ['syft', 'scan']:
                        (output / 'release.syft.json').write_text(json.dumps(
                            {'artifacts': [] if empty else [{'name': 'demo'}]}))
                        (output / 'release.cdx.json').write_text('{"bomFormat":"CycloneDX"}')
                    if args[0] == 'grype' and args[1].startswith('sbom:'):
                        report.write_text('{"matches":[]}')

                with patch.object(sys, 'argv', ['sbom', str(root), str(output), '--scan']), \
                        patch.object(sbom.shutil, 'which', return_value='/usr/bin/tool'), \
                        patch.object(sbom, 'run', side_effect=fake_run):
                    if empty:
                        with self.assertRaises(ValueError):
                            sbom.main()
                    else:
                        sbom.main()
                result = json.loads((output / 'summary.json').read_text())
                self.assertEqual(result['targets']['release']['catalogued_packages'], int(not empty))
                self.assertEqual(result['status'], 'failed' if empty else
                                 'inventory-generated-review-required')

    def test_sandbox_command_is_restricted(self):
        prefix, document = Path('/trusted/build'), Path('/local/example.djvu')
        for mode in ('text', 'pgm'):
            cmd = sandbox.command('/usr/bin/bwrap', prefix, document, mode, 2)
            for flag in ('--unshare-user', '--unshare-pid', '--unshare-net',
                         '--disable-userns', '--clearenv', '--die-with-parent'):
                self.assertIn(flag, cmd)
            self.assertNotIn('--share-net', cmd)
            self.assertNotIn('--bind', cmd)
            self.assertNotIn('/home', cmd)
            self.assertIn('/input/document.djvu', cmd)
            self.assertIn('-page=2' if mode == 'pgm' else '--page=2', cmd)
            self.assertEqual(cmd[cmd.index('--cap-drop') + 1], 'ALL')
            self.assertEqual(cmd[cmd.index('--') + 1],
                             '/app/bin/ddjvu' if mode == 'pgm' else '/app/bin/djvutxt')

    def test_sandbox_failure_does_not_fall_back(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            (root / 'bin').mkdir()
            exe = root / 'bin/djvutxt'
            exe.write_text('#!/bin/sh\nexit 0\n')
            exe.chmod(0o700)
            doc = root / 'example.djvu'
            doc.touch()
            with patch.object(sys, 'argv', ['sandbox', str(root), 'text', str(doc)]), \
                    patch.object(sandbox.shutil, 'which', return_value='/usr/bin/bwrap'), \
                    patch.object(sandbox, 'lower_limit'), \
                    patch.object(sandbox.subprocess, 'Popen') as launch:
                launch.return_value.wait.return_value = 1
                self.assertEqual(sandbox.main(), 1)
                launch.assert_called_once()
                self.assertEqual(launch.call_args.args[0][0], '/usr/bin/bwrap')
                self.assertEqual(launch.call_args.kwargs['stdin'], subprocess.DEVNULL)


if __name__ == '__main__':
    unittest.main()
