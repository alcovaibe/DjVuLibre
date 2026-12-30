"""Probe public headers from the repository root, optionally enforcing the results."""
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--check', action='store_true', help='fail on API regressions')
args = parser.parse_args()

def try_hdr(standard, inc, body=''):
    cxx = '++' in standard
    compiler = os.environ.get('CXX', 'g++') if cxx else os.environ.get('CC', 'gcc')
    cmd = shlex.split(compiler) + [
        '-fsyntax-only',
        '-std=' + standard,
        '-pedantic-errors',
        '-I.',
        '-x',
        'c++' if cxx else 'c',
        '-']
    src = ''.join(('#include <libdjvu/' + f + '.h>\n' for f in inc))
    src += body + '\n'
    c = subprocess.run(cmd, cwd=Path(__file__).resolve().parents[2],
                       input=src, text=True, capture_output=True)
    return dict(cmd=' '.join(cmd), src=src, rc=c.returncode, diagnostics=c.stderr[:800])
tests = {}
for standard in ('c99', 'c11', 'c17', 'c23', 'c++11', 'c++17', 'c++20', 'c++23'):
    for idx, inc in enumerate((['ddjvuapi', 'miniexp'], ['miniexp', 'ddjvuapi'], ['ddjvuapi'], ['miniexp'])):
        tests[standard + '-' + str(idx)] = try_hdr(standard, inc)
tests['api-version'] = try_hdr('c11',
    ['ddjvuapi', 'miniexp'],
    '_Static_assert(DDJVUAPI_VERSION >= 24, "version below 24");')
tests['api-pair'] = try_hdr('c11',
    ['ddjvuapi', 'miniexp'],
    'size_t test(void) {const char *r=0; return miniexp_to_lstr(miniexp_lstring(3,"abc"),&r);}')
for idx, inc in enumerate((['ddjvuapi', 'miniexp'], ['miniexp', 'ddjvuapi'])):
    tests['miniexp-io-' + str(idx)] = try_hdr('c11',
        inc,
        'void test(miniexp_io_t *io) { miniexp_io_set_input(io, stdin); }')
tests['callback-type'] = try_hdr('c11',
    ['ddjvuapi', 'miniexp'],
    'typedef void (*setter_t)(ddjvu_context_t *, ddjvu_message_callback_t, void *);\n'
    '_Static_assert(_Generic(&ddjvu_message_set_callback, setter_t: 1, default: 0), "callback setter type");')
tests['callback-prototype'] = try_hdr('c11',
    ['ddjvuapi', 'miniexp'],
    'void test(ddjvu_context_t *ctx) { ddjvu_message_set_callback(ctx, NULL, NULL); }')
print(json.dumps(tests, indent=2, ensure_ascii=False))
if args.check:
    failed = [name for name, result in tests.items() if result['rc'] != 0]
    if failed:
        sys.exit('Failed header probes: ' + ', '.join(failed))
    print(f'PASS: {len(tests)} header probes', file=sys.stderr)
