"""Run RocksDB's C and C++ fixtures with the staged Windows x64 UCRT libraries."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


SOURCE = Path(__file__).resolve().parents[1] / 'lib/bindings/kv_native'
FIXTURES = {
    'configuration': ('c', 'read buffers, pin cleanup, descriptors, saved options and close ordering'),
    'columns': ('c', 'column adoption, partial groups and allocation failure'),
    'events': ('cc', 'listener ownership, budgets and real jobs'),
    'filter': ('cc', 'filter allocation, ownership and concurrent decisions'),
    'log': ('c', 'log allocation, four producers, clipping and teardown'),
    'merge': ('cc', 'merge callback ownership and concurrency'),
    'service': ('cc', 'compaction scheduling and worker ownership'),
}
LIBRARIES = ('librocksdb.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll', 'libgcc_s_seh-1.dll')


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def validate_runtime(output, require_cxx):
    imports = sorted(set(re.findall(r'DLL Name:\s*(\S+)', output.lower(), flags=re.I)))
    # The service callback hands an allocation to librocksdb for UCRT free().
    # A successful link against another allocator can still corrupt the heap.
    if 'msvcrt.dll' in imports or not any(
            name.startswith('api-ms-win-crt-heap-') or name == 'ucrtbase.dll' for name in imports):
        raise ValueError('RocksDB fixture must use the packaged UCRT allocator')
    if require_cxx and 'libstdc++-6.dll' not in imports:
        raise ValueError('RocksDB fixture needs the matching shared libstdc++')
    return imports


def dependencies(path, args):
    result = subprocess.run([args.objdump, '-p', path], capture_output=True, check=True, timeout=args.timeout)
    text = result.stdout.decode(errors='replace')
    if 'pei-x86-64' not in text:
        raise ValueError(f'Expected a Windows x64 binary for {path.name}')
    return validate_runtime(text, path.name in ('service.exe', 'xlang_rocksdb.dll'))


def check(args):
    root = args.package_root.resolve() / 'rocksdb'
    native = root / 'native'
    include = root / 'include'
    headers = args.headers.resolve()
    if digest(headers / 'rocksdb/c.h') != digest(include / 'rocksdb/c.h'):
        raise ValueError('SDK C header differs from the staged RocksDB package')
    types = headers / 'rocksdb/types.h'
    status = headers / 'rocksdb/status.h'
    manifest = root / 'xlang.package.json'
    library = native / 'xlang_rocksdb.dll'
    runtime = [native / name for name in LIBRARIES]
    inputs = [manifest, library, *runtime, include / 'rocksdb/c.h']
    hashes = {file: digest(file) for file in inputs}
    report = {'version': json.loads(manifest.read_bytes())['version'], 'platform': 'win_x64',
              'inputs': {file.relative_to(root).as_posix(): value for file, value in hashes.items()},
              'typesSha256': digest(types), 'statusSha256': digest(status),
              'bridgeImports': dependencies(library, args), 'fixtures': {}}
    flags = ['-O2', '-Wall', '-Wextra', '-Werror', '-mcrtdll=ucrt', '-no-pthread',
             '-DXL_ROCKSDB_COLUMN_EXPORT', '-isystem', headers, '-isystem', args.runtime_include.resolve()]
    args.output.mkdir(parents=True, exist_ok=False)
    tests = json.loads(manifest.read_bytes())['coverage']['tests']
    fixtures = FIXTURES.copy()
    if 'test/rocksdb_import_retry.xl' in tests:
        fixtures['import'] = ('cc', 'import entry ownership and retry')
    if 'test/rocksdb_txn_log.xl' in tests:
        fixtures['transactions'] = ('c', 'transaction allocation and release')
    for name, (suffix, expected) in fixtures.items():
        file = SOURCE / 'test' / f'rocksdb_{name}_native.{suffix}'
        staged = root / 'test' / file.name
        if file.read_text(encoding='utf-8') != staged.read_text(encoding='utf-8'):
            raise ValueError(f'Staged fixture differs from development source: {name}')
        with tempfile.TemporaryDirectory(prefix='xl-rocksdb-') as folder:
            work = Path(folder)
            exe = work / f'{name}.exe'
            # gcc uses the .cc suffix to select C++. Invoking g++ here can
            # interpose its own static C++ runtime before the supplied DLLs.
            dialect = '-std=c11' if suffix == 'c' else '-std=c++17'
            if name == 'service' and 'test/rocksdb_collectors.xl' in tests:
                dialect = '-std=c++20'
            extra = []
            if name == 'transactions':
                bridge = SOURCE / 'native/rocksdb_transaction_metrics.cc'
                obj = work / 'transaction_metrics.o'
                subprocess.run([args.cc, '-std=c++20', *flags, '-c', bridge, '-o', obj],
                               check=True, timeout=args.timeout)
                extra = ['-DXL_ROCKSDB_TRANSACTION_METRICS', obj]
                report['transactionBridgeSha256'] = digest(bridge)
                report['transactionHeaderSha256'] = digest(headers / 'rocksdb/utilities/transaction.h')
            subprocess.run([args.cc, dialect, *flags, file, *extra, *runtime, '-o', exe],
                           check=True, timeout=args.timeout)
            imports = dependencies(exe, args)
            env = dict(os.environ, XLANG_KV_PATH=str(work / 'database'), XLANG_KV_COPY=str(work / 'copy'),
                       PATH=str(native) + os.pathsep + os.environ['PATH'])
            log = args.output / f'{name}.log'
            with log.open('xb') as output:
                subprocess.run([exe], env=env, cwd=work, check=True, timeout=args.timeout,
                               stdout=output, stderr=subprocess.STDOUT)
            lines = log.read_text(encoding='utf-8', errors='replace')
            if f'RocksDB {expected} ok' not in lines or (name == 'log' and 'xl-prefix-marker' not in lines):
                raise ValueError(f'Missing success marker in {log}')
            report['fixtures'][name] = {'source': digest(file), 'staged': digest(staged),
                                        'imports': imports, 'log': digest(log), 'passed': True}
        print(f'{name} ok', flush=True)
    if (digest(types) != report['typesSha256'] or digest(status) != report['statusSha256'] or
            hashes != {file: digest(file) for file in inputs}):
        raise ValueError('RocksDB package changed during the checks')
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--headers', type=Path, required=True, help='Matching SDK include root with C++ types')
    parser.add_argument('--runtime-include', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True, help='New directory for logs and receipt')
    parser.add_argument('--cc', default='gcc')
    parser.add_argument('--objdump', default='objdump')
    parser.add_argument('--timeout', type=int, default=300)
    args = parser.parse_args()
    if os.name != 'nt':
        parser.error('This tool validates Windows x64 UCRT builds')
    result = check(args)
    (args.output / 'receipt.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
