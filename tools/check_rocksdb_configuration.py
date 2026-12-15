"""Cross-check installed RocksDB options against the exact c.h and statistics.h enums."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

from catalog_rocksdb_statistics import inventory


def verify(root, statistics, compiler):
    package = root / 'rocksdb'
    manifest = json.loads((package / 'xlang.package.json').read_text(encoding='utf-8'))
    windows = manifest['native']['platform'] == 'win_x64'
    version = '11.1.1' if windows else '9.11.2'
    metrics = inventory(statistics, version)
    header = package / 'include/rocksdb/c.h'
    config = package / 'src/rocksdb_configuration.xl'
    source = config.read_text(encoding='utf-8')
    sdk = statistics.read_text(encoding='utf-8')
    code = ['#include <type_traits>', '#include <cstdint>', '#include <rocksdb/c.h>']
    # These two C++ enums are not included in c.h. Compile their original declarations,
    # so numbering is checked independently of the JSON used at staging time.
    for name in ('Tickers', 'Histograms'):
        code.append(re.search(r'enum ' + name + r'\s*:\s*uint32_t\s*\{[^}]+\};', sdk)[0])
    constants = re.findall(r'^export const c_(?:u?int) (\w+) = (\d+)$', source, re.M)
    expected = 24 + sum(len(metrics[group]) + 1 for group in ('TICKER', 'HISTOGRAM'))
    if len(constants) != expected or len(dict(constants)) != expected:
        raise ValueError(f'Unexpected constant inventory: {len(constants)} vs {expected}')
    for key, value in constants:
        prefix, _, member = key.partition('_')
        if prefix in ('TICKER', 'HISTOGRAM'):
            if member == 'ENUM_MAX':
                member = key
        else:
            member = 'rocksdb_' + key.lower()
        code.append(f'static_assert({member} == {value}, "{key}");')

    types = {'c_size': 'size_t', 'c_int': 'int', 'c_uint': 'unsigned int', 'c_double': 'double',
             'c_char': 'char', 'c_uchar': 'unsigned char', 'uint64': 'uint64_t', 'int64': 'int64_t'}
    for native, handle in re.findall(r'extern "(rocksdb_\w+_t\*)" class (\w+)', source):
        types[handle] = native
    symbols = {}
    pattern = (r'^extern "(rocksdb_\w+)" @header\("rocksdb/c.h"\) @no_raise (.*?)func (\w+)\(([^)]*)\)'
               r'(?: as ([\w?]+))?$')
    for name, annotation, local, args, ret in re.findall(pattern, source, re.M):
        arguments = [part.split()[0] for part in args.split(',') if part]
        if annotation:
            if (name != 'rocksdb_options_set_compression_per_level' or
                    arguments[1:] != ['array<c_int>', 'int'] or
                    '@c_array_input(1,0,"const int*","value")' not in annotation or
                    '@c_array_group(1,1,1,"size_t",2)' not in annotation):
                raise ValueError(name)
            signature = [types[arguments[0]], 'const int*', 'size_t']
        else:
            signature = [types[arg] for arg in arguments]
        result = types[ret.rstrip('?')] if ret else 'void'
        pointer = f'{result} (*)({", ".join(signature)})'
        code.append(f'static_assert(std::is_same_v<decltype(&{name}), {pointer}>, "{name}");')
        if local in symbols:
            raise ValueError(f'Duplicate declaration {local}')
        symbols[local] = name
    if len(symbols) != (298 if windows else 291):
        raise ValueError('Unexpected number of direct configuration functions')

    methods = {}
    for cls, body in re.findall(r'^export class (\w+)\n(.*?)^end$', source, re.M | re.S):
        for method, args, block in re.findall(r'^    (?:private )?(?:func )?(\w+)\((.*?)\)(.*?)^    end$',
                                              body, re.M | re.S):
            for called in set(re.findall(r'\b(_\w+)\(', block)) & symbols.keys():
                if method == 'create' and args:
                    method = 'copy'
                methods[symbols[called]] = f'{cls}.{method}'
    if set(methods) != set(symbols.values()):
        raise ValueError(f'Calls without a public mapping: {sorted(set(symbols.values()) - set(methods))}')

    unit = '\n'.join(code) + '\n'
    subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsyntax-only',
                    '-I', str(package / 'include'), '-x', 'c++', '-'], input=unit.encode(), check=True)
    return {'version': version, 'headerSha256': hashlib.sha256(header.read_bytes()).hexdigest(),
            'statisticsSha256': metrics['sha256'], 'configurationSha256': hashlib.sha256(config.read_bytes()).hexdigest(),
            'unitSha256': hashlib.sha256(unit.encode()).hexdigest(), 'signatures': len(methods),
            'constants': len(constants), 'tickers': len(metrics['TICKER']), 'histograms': len(metrics['HISTOGRAM']),
            'mapping': dict(sorted(methods.items()))}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--statistics', type=Path, required=True)
    parser.add_argument('--compiler', default='g++')
    parser.add_argument('--receipt', type=Path, required=True)
    args = parser.parse_args()
    result = verify(args.package_root, args.statistics, args.compiler)
    args.receipt.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8', newline='\n')
    print(f'{result["version"]}: {result["signatures"]} signatures and {result["constants"]} constants verified')
