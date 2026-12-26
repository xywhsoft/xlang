"""Run the PostgreSQL C ownership and fault-injection fixtures with a staged client."""

import argparse
import json
import os
from pathlib import Path
import platform
import subprocess
import tempfile

from stage_postgresql_extlib import BINDING, sha256, windows_crt, windows_thread_runtime


def check(package, runtime, vendor_failure):
    windows = platform.system() == 'Windows'
    client = package / 'native' / ('libpq.dll' if windows else 'libpq.so.5')
    if vendor_failure and platform.libc_ver()[0] != 'glibc':
        raise ValueError('The vendor allocation fixture requires glibc')
    if not os.environ.get('XLANG_PG_CONNINFO'):
        raise ValueError('Set XLANG_PG_CONNINFO to a disposable test database')
    flags = ['gcc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror',
             '-I', BINDING / 'native', '-isystem', package / 'include', '-isystem', runtime]
    env = os.environ.copy()
    if windows:
        flags.extend(['-static-libgcc', '-Wl,--disable-auto-import', '-mcrtdll=' + windows_crt(client)])
        env['PATH'] = str(client.parent) + os.pathsep + env['PATH']
    else:
        flags.append('-pthread')
        env['LD_LIBRARY_PATH'] = str(client.parent)
    results = {}
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        for case in sorted((BINDING / 'test').glob('*_native.c')):
            name = case.stem.removesuffix('_native')
            # Use the same bridge source, with allocation hooks only in the affected unit.
            bridge = {'credentials': 'credentials', 'oauth': 'oauth', 'stdio': 'stdio',
                      'observer_lifetime': 'observers', 'result_construction': 'observers'}.get(name, 'binding')
            source = BINDING / 'native' / ('pg_' + bridge + '.c')
            exe = root / (name + '.exe')
            options = []
            if windows and name == 'fast_path':
                # The raw SDK test calls the extension without the bridge's dllimport
                # declaration. Provide a function import thunk for that call.
                definition, thunk = root / 'bounded.def', root / 'bounded.a'
                definition.write_text('LIBRARY libpq.dll\nEXPORTS\nPQfnBounded\n', encoding='ascii')
                subprocess.run(['dlltool', '-d', definition, '-l', thunk], check=True, timeout=30)
                options.append(thunk)
            if name == 'parameter_allocation':
                # Intercept this translation unit only. MinGW's UCRT malloc import cannot
                # reliably be redirected using ld --wrap under Windows address randomization.
                header = root / 'parameter_alloc.h'
                header.write_text('#include <stdlib.h>\nvoid *__wrap_malloc(size_t);\n'
                                  '#define malloc __wrap_malloc\n', encoding='ascii')
                obj = root / 'parameters.o'
                subprocess.run([*flags, '-include', header, '-c', source, '-o', obj], timeout=120, check=True)
                source = obj
                options.extend(['-include', 'stdlib.h', '-D__real_malloc=malloc'])
            if name == 'result_construction':
                obj = root / 'observers.o'
                subprocess.run([*flags, '-Dmalloc=xl_pg_test_malloc',
                                '-DPQsetResultAttrs=xl_pg_test_set_result_attrs', '-c', source, '-o', obj],
                               timeout=120, check=True)
                source = obj
                if vendor_failure:
                    options.append('-DXL_PG_VENDOR_ALLOC_FAILURE')
            thread_runtime = windows_thread_runtime(client.parent) if windows else []
            subprocess.run([*flags, case, source, *options, client, *thread_runtime, '-o', exe],
                           timeout=120, check=True)
            args = [case] if name == 'stdio' else []
            subprocess.run([exe, *args], cwd=temp, timeout=150, check=True, env=env)
            results[name] = sha256(case)
    return {'clientSha256': sha256(client), 'glibcVendorAllocationFailure': vendor_failure,
            'gssFixture': bool(os.environ.get('XLANG_PG_GSS_TEST_CONNINFO')), 'passedSha256': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', required=True, type=Path)
    parser.add_argument('--runtime-headers', required=True, type=Path)
    parser.add_argument('--glibc-vendor-failure', action='store_true')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    report = check(args.package_root.resolve() / 'postgresql', args.runtime_headers.resolve(),
                   args.glibc_vendor_failure)
    if args.output:
        args.output.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(f"Verified {len(report['passedSha256'])} native PostgreSQL fixtures")


if __name__ == '__main__':
    main()
