#!/usr/bin/env python3
"""Run LevelDB 1.23 C++ ownership tests against the staged runtime."""

import argparse
import json
import os
import platform
import subprocess
import tempfile
from pathlib import Path

from check_leveldb_providers import SDK_HEADERS, WINDOWS_UCRT_LEVELDB
from check_native_extlib import sha256


BINDING = Path(__file__).resolve().parents[1] / 'lib/bindings/kv_native'
LINUX_LEVELDB = '206b839f3af990d8afd4c5471d9ac0cb7b99bea881cab6f3035ab7e27db52e88'
CASES = ('batch_status', 'cache', 'db_status', 'memory', 'policies', 'table_dependencies', 'observe', 'logging')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ('package-root', 'sdk-headers', 'runtime-include'):
        parser.add_argument('--' + flag, type=Path, required=True)
    parser.add_argument('--case', action='append', choices=CASES)
    parser.add_argument('--timeout', type=int, default=300)
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error('--timeout must be positive')
    sdk = args.sdk_headers.resolve(strict=True)
    runtime = args.runtime_include.resolve(strict=True)
    native = args.package_root.resolve(strict=True) / 'leveldb/native'
    windows = platform.system() == 'Windows'
    for name, expected in SDK_HEADERS.items():
        if sha256(sdk / 'leveldb' / name) != expected:
            parser.error(f'{name} does not match the pinned LevelDB 1.23 SDK')
    libraries = (['libleveldb.dll', 'libstdc++-6.dll', 'libgcc_s_seh-1.dll', 'libwinpthread-1.dll']
                 if windows else ['libleveldb.so.1d', 'libsnappy.so.1'])
    hashes = {name: sha256(native / name) for name in libraries}
    if hashes[libraries[0]] != (WINDOWS_UCRT_LEVELDB if windows else LINUX_LEVELDB):
        parser.error('LevelDB binary differs from the pinned SDK')

    env = os.environ.copy()
    if windows:
        # Like stage_kv_extlib, avoid linking the compiler's static C++ runtime.
        # Objects returned by LevelDB can be destroyed in the test executable.
        compiler = ['gcc', '-mcrtdll=ucrt']
        links = [native / name for name in libraries[:3]]
        env['PATH'] = os.pathsep.join((str(native), env.get('PATH', '')))
    else:
        compiler = ['g++', '-fsanitize=address,undefined', '-fno-omit-frame-pointer']
        links = [native / name for name in libraries] + ['-ldl', '-pthread']
        env.update(LD_LIBRARY_PATH=str(native), ASAN_OPTIONS='detect_leaks=1', UBSAN_OPTIONS='halt_on_error=1')
    flags = ['-std=c++11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
             '-isystem', sdk, '-isystem', runtime]
    results = {}
    with tempfile.TemporaryDirectory(prefix='leveldb-native-') as directory:
        work = Path(directory)
        for name in dict.fromkeys(args.case or CASES):
            src = BINDING / 'test' / f'leveldb_{name}.cc'
            exe = work / (name + ('.exe' if windows else ''))
            subprocess.run([*compiler, *flags, src, *links, '-o', exe],
                           cwd=work, check=True, timeout=args.timeout)
            run = subprocess.run([exe], cwd=work, env=env, check=True, timeout=args.timeout,
                                 stdout=subprocess.PIPE, text=True)
            output = run.stdout.strip()
            if not output.endswith(' ok'):
                raise RuntimeError(f'{name} did not report success: {output}')
            results[name] = {'sourceSha256': sha256(src), 'output': output}
            print(output, flush=True)
    if args.receipt:
        record = {'platform': 'win_x64' if windows else 'linux_x64', 'cases': results,
                  'adapterSha256': sha256(BINDING / 'native/leveldb_sst.cc'),
                  'adapterIncludes': {p.name: sha256(p) for p in sorted((BINDING / 'native').glob('leveldb_*.inc'))},
                  'nativeSha256': hashes, 'sanitizedAdapter': not windows,
                  'sanitizedVendor': False}
        args.receipt.write_text(json.dumps(record, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
