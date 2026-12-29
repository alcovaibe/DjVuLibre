"""Reproduce API header behavior. Run in DjVuLibre repository root."""
import subprocess, json

def try_hdr(standard, inc, body=''):
    cxx = '++' in standard
    cmd = ['g++' if cxx else 'gcc',
        '-fsyntax-only',
        '-std=' + standard,
        '-pedantic-errors',
        '-I.',
        '-x',
        'c++' if cxx else 'c',
        '-']
    src = ''.join(('#include <libdjvu/' + f + '.h>\n' for f in inc))
    src += body + '\n'
    c = subprocess.run(cmd, input=src, text=True, capture_output=True)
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
tests['callback-comment'] = try_hdr('c11',
    ['ddjvuapi', 'miniexp'],
    'ddjvu_message_callback_t test(ddjvu_context_t *ctx) { return ddjvu_message_set_callback(ctx, NULL, NULL); }')
tests['callback-prototype'] = try_hdr('c11',
    ['ddjvuapi', 'miniexp'],
    'void test(ddjvu_context_t *ctx) { ddjvu_message_set_callback(ctx, NULL, NULL); }')
print(json.dumps(tests, indent=2, ensure_ascii=False))
