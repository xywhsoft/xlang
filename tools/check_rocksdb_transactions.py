"""Trace RocksDB transaction and optional indexed batch C calls made by the xlang suite.

The regular candidate is never instrumented. Use after check_native_extlib.py
with the same package root and runtime, and compare both sets of evidence.
"""

import argparse
import collections
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'lib/bindings/kv_native/native'
TRACE = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <rocksdb/c.h>

static void record_transaction_call(const char *symbol)
{
    const char *path = getenv("XLANG_KV_PATH");
    const char *mode = path && strstr(path, "-jit-db") ? "jit" :
                       path && strstr(path, "-aot-db") ? "aot" : NULL;
    const char *log = getenv("XLANG_ROCKSDB_TRACE");
    if (!mode || !log) abort();
    FILE *out = fopen(log, "ab");
    if (!out || fprintf(out, "%s %s\n", mode, symbol) < 0 || fclose(out)) abort();
}
'''


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=90)
    parser.add_argument('--include-indexed', action='store_true')
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    src = args.package_root.resolve(strict=True) / 'rocksdb'
    header = src / 'include/rocksdb/c.h'
    declarations = re.sub(r'/\*.*?\*/|//[^\n]*', '', header.read_text(encoding='utf-8'), flags=re.S)
    names = sorted(set(re.findall(r'\b(rocksdb_(?:transaction|optimistic)\w+)\s*\(', declarations)))
    if len(names) != 94:
        raise RuntimeError(f'Unexpected transaction API inventory ({len(names)}). Review the SDK change.')
    windows = os.name == 'nt'
    indexed = {}
    if args.include_indexed:
        api = set(re.findall(r'\b(rocksdb_(?:writebatch_wi_\w+|write_writebatch_wi))\s*\(', declarations))
        sdk = src / 'native' / ('librocksdb.dll' if windows else 'librocksdb.so.9.11')
        command = ['objdump', '-p'] if windows else ['nm', '-D', '--defined-only']
        symbols = subprocess.check_output([*command, str(sdk)], timeout=args.timeout).decode('utf-8', 'replace')
        exports = set(re.findall(r'\b(rocksdb_(?:writebatch_wi_\w+|write_writebatch_wi))\s*$', symbols, re.M))
        unsupported = {'rocksdb_writebatch_wi_delete_range' + suffix for suffix in ('', '_cf', 'v', 'v_cf')}
        warnings = set(re.findall(r'DO NOT USE - (rocksdb_writebatch_wi_\w+) is not yet supported',
                                  header.read_text(encoding='utf-8')))
        if (len(api) != (41 if windows else 37) or api - exports != {'rocksdb_writebatch_wi_create_from'}
                or exports - api or warnings != unsupported or not unsupported <= exports):
            raise RuntimeError('Unexpected indexed batch declarations or exports. Review the SDK change.')
        indexed = {'declared': len(api), 'unexported': sorted(api - exports),
                   'unsupportedBySdk': sorted(unsupported), 'traced': len(exports - unsupported)}
        names.extend(sorted(exports - unsupported))
    with tempfile.TemporaryDirectory(prefix='xlang-rocksdb-trace-') as directory:
        work = Path(directory).resolve()
        pkg = work / 'rocksdb'
        shutil.copytree(src, pkg)
        manifest = pkg / 'xlang.package.json'
        metadata = json.loads(manifest.read_text(encoding='utf-8'))
        native = pkg / 'native'
        bridge = native / metadata['native']['loadName']
        candidate = digest(bridge)
        if metadata['native']['sha256'] != candidate:
            raise RuntimeError('Invalid candidate bridge hash')
        # All macros expand after the public declarations. Each argument is
        # evaluated once, and the compiler still checks the actual C signature.
        probe = work / 'trace.c'
        calls = ''.join(f'#define {n}(...) (record_transaction_call("{n}"), {n}(__VA_ARGS__))\n'
                        for n in names)
        probe.write_text(TRACE + calls + '#include "kv_binding.c"\n', encoding='utf-8', newline='\n')
        library = native / ('librocksdb.dll' if windows else 'librocksdb.so.9.11')
        flags = (['-DXL_KV_BUILD_DLL', '-DXL_ROCKSDB_COLUMN_EXPORT', '-static-libgcc'] if windows else
                 ['-fPIC', '-Wl,-z,defs', '-Wl,--disable-new-dtags,-rpath,$ORIGIN',
                  f'-Wl,-rpath-link,{native}'])
        subprocess.run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared',
                        '-DXL_KV_ROCKSDB', *flags, '-I', str(NATIVE), '-isystem', str(pkg / 'include'),
                        '-isystem', str(cli.parent / 'include'), str(probe), str(library),
                        *([] if windows else ['-lstdc++']), '-o', str(bridge)],
                       check=True, timeout=args.timeout)
        metadata['native']['sha256'] = digest(bridge)
        manifest.write_text(json.dumps(metadata, indent=2) + '\n', encoding='utf-8', newline='\n')
        trace = work / 'calls.log'
        result = work / 'result.json'
        subprocess.run([sys.executable, str(ROOT / 'tools/check_native_extlib.py'), 'rocksdb',
                        '--cli', str(cli), '--package-root', str(work), '--receipt', str(result),
                        '--timeout', str(args.timeout)], env={**os.environ, 'XLANG_ROCKSDB_TRACE': str(trace)},
                       stdout=subprocess.DEVNULL, check=True)
        counts = {mode: collections.Counter() for mode in ('jit', 'aot')}
        for line in trace.read_text(encoding='ascii').splitlines():
            mode, name = line.split()
            if name not in names:
                raise RuntimeError(f'Unexpected function {name}')
            counts[mode][name] += 1
        missing = {mode: sorted(set(names) - set(seen)) for mode, seen in counts.items()}
        checks = json.loads(result.read_text(encoding='utf-8'))
        report = {'platform': checks['platform'], 'backend': checks['backend_version'],
                  'headerSha256': digest(header), 'candidateSha256': candidate,
                  'traceBridgeSha256': digest(bridge), 'runtimeSha256': checks['runtime_sha256'],
                  'sourceSha256': checks['source_sha256'], 'results': checks['results'],
                  'declared': len(names) + sum(len(indexed.get(key, [])) for key in ('unexported', 'unsupportedBySdk')),
                  'calls': {name: {mode: seen[name] for mode, seen in counts.items()} for name in names},
                  'missing': missing}
        if indexed:
            report['indexed'] = indexed
        args.receipt.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8', newline='\n')
        for mode, seen in counts.items():
            print(f'{mode}: {len(seen)}/{len(names)} targeted functions, {sum(seen.values())} calls')
        if any(missing.values()):
            raise RuntimeError(f'Unexercised RocksDB calls: {missing}')
        if digest(src / 'native' / bridge.name) != candidate:
            raise RuntimeError('Candidate changed during tracing')


if __name__ == '__main__':
    main()
