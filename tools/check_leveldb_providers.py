"""Verify native LevelDB 1.23 callback providers in JIT and standalone AOT."""

import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile

from check_native_extlib import check_output, run, sha256


SDK_HEADERS = {
    'cache.h': 'a01b46d759c9bdb71f26fd70ed725ed627f00caac76b22a092c3327445dc7d32',
    'env.h': '7679523b84a83010e1810cd2185bf083a433afcf875274d67a5a832896296f8f',
    'db.h': 'e0d5c78895ae329b5382e8c9c32809e5c32868d5a5e929f922b6f5f64f057af5',
    'iterator.h': 'e6d53d3d2dae5cb8bfd859c0044ca527ea70ba3e5d95fd62fb2f282644fe9b9b',
    'options.h': 'e21573bd1a639d5b9916da941195eb49c8d785b0c4b5fa3725c573b1450ee261',
    'slice.h': '941e054875d25ec001ad8442f01e46b0835dd16dfebe495ce87f7be27826bf84',
    'status.h': '9620ded7cf53e5cd4911c89c0012e7124ee6de789b3858e02b113cdaee787114',
}
SUCCESS = 'leveldb native providers ok'
WINDOWS_UCRT_LEVELDB = 'b87f5f303792f54fc84073526afac29f0abdd02867edc8fb4387b12ea26520a9'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', required=True, type=Path)
    parser.add_argument('--package-root', required=True, type=Path)
    parser.add_argument('--sdk-headers', required=True, type=Path)
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--timeout', type=int, default=90)
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error('--timeout must be positive')
    cli = args.cli.resolve(strict=True)
    package_root = args.package_root.resolve(strict=True)
    package = package_root / 'leveldb'
    sdk = args.sdk_headers.resolve(strict=True)
    for name, expected in SDK_HEADERS.items():
        if sha256(sdk / 'leveldb' / name) != expected:
            parser.error(f'{name} does not match the pinned LevelDB 1.23 SDK')

    windows = platform.system() == 'Windows'
    vendor = 'libleveldb.dll' if windows else 'libleveldb.so.1d'
    manifest = package / 'xlang.package.json'
    metadata = json.loads(manifest.read_text(encoding='utf-8'))
    bridge = package / 'native' / metadata['native']['loadName']
    if sha256(bridge) != metadata['native']['sha256']:
        raise ValueError('Native bridge does not match its manifest')
    vendor_hash = sha256(package / 'native' / vendor)
    if windows and vendor_hash != WINDOWS_UCRT_LEVELDB:
        parser.error('The native provider fixture requires the pinned Windows UCRT LevelDB DLL')
    test = package / 'test'
    source = test / 'leveldb_providers.xl'
    fixture_source = source.with_suffix('.cc')
    fixture_header = source.with_suffix('.h')
    native = sorted((package / 'native').iterdir())
    environ = os.environ.copy()
    environ['XLANG_PACKAGE_PATH'] = str(package_root)

    with tempfile.TemporaryDirectory(prefix='xlang-leveldb-providers-') as directory:
        work = Path(directory)
        for library in native:
            shutil.copy2(library, work)
        fixture = work / ('xlang_leveldb_providers.dll' if windows else 'libxlang_leveldb_providers.so')
        # LevelDB may allocate the string filled by DB::GetProperty. Its
        # destructor must run against the same C++ runtime and Windows CRT.
        runtimes = [work / name for name in ('libstdc++-6.dll', 'libgcc_s_seh-1.dll')] if windows else []
        flags = (['-DXL_LEVELDB_FIXTURE_BUILD', '-mcrtdll=ucrt'] if windows else
                 ['-fPIC', '-Wl,-z,defs', '-Wl,--disable-new-dtags,-rpath,$ORIGIN',
                  f'-Wl,-rpath-link,{work}'])
        subprocess.run(['gcc' if windows else 'g++', '-std=c++11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared',
                        *flags, '-I', str(package / 'include'), '-isystem', str(sdk),
                        str(fixture_source), str(work / vendor), *map(str, runtimes), '-o', str(fixture)],
                       check=True, timeout=args.timeout)
        options = ['--inc-path', test, '--loadlib', fixture]
        executable = work / ('leveldb_providers.exe' if windows else 'leveldb_providers')
        if windows:
            environ['PATH'] = os.pathsep.join((str(work), environ.get('PATH', '')))
        environ['XLANG_KV_PATH'] = str(work / 'jit-db')
        run([cli, 'check', source], environ, cli.parent, timeout=args.timeout)
        check_output([cli, 'run', source, *options], environ, cli.parent, SUCCESS, args.timeout)
        run([cli, 'build', source, *options, '--link', fixture, '-o', executable],
            environ, cli.parent, timeout=args.timeout)
        deploy = environ.copy()
        del deploy['XLANG_PACKAGE_PATH']
        deploy['XLANG_KV_PATH'] = str(work / 'aot-db')
        deploy['PATH' if windows else 'LD_LIBRARY_PATH'] = str(work)
        check_output([executable], deploy, work, SUCCESS, args.timeout)
        report = {
            'platform': metadata['native']['platform'],
            'backend_version': metadata['native']['version'],
            'manifest_sha256': sha256(manifest),
            'bridge_sha256': sha256(bridge),
            'leveldb_sha256': vendor_hash,
            'compiler_sha256': sha256(cli),
            'fixture_sha256': sha256(fixture),
            'cpp_runtime_sha256': {path.name: sha256(path) for path in runtimes},
            'input_sha256': {item.name: sha256(item) for item in (source, fixture_source, fixture_header)},
            'sdk_header_sha256': SDK_HEADERS,
            'check': True,
            'jit': True,
            'aot': True,
        }
    result = json.dumps(report, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(result, encoding='utf-8')
    print(result, end='')


if __name__ == '__main__':
    main()
