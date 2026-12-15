"""Check a staged RocksDB storage API against its C ABI and pinned C++ SDK enums."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess


# SHA-256 after normalizing line endings to LF. The C++ declarations are not
# part of the installed C SDK. Read the corresponding include/rocksdb files.
HEADERS = {
    '11.1.1': {
        'db.h': 'e11e994994312776bce62ccfb9bd207ea7e91edb6c2a857d55e763a3e53aba04',
        'rate_limiter.h': '3ff4f2eede169cc4c7fc6928bf5cbe9692ef8cb74d207655b2a977f99d5235b8',
        'table.h': '7b1709b58746ae9a3fb7c03b8b390efc4599643a872024a9773bda42d624997d',
        'c.h': '5ccf0734b2a821826458c2ccb312d40dc02cfa0f504e96ba9dcdc2e557338765',
    },
    '9.11.2': {
        'db.h': '43afd774a27cba5bc2839f86a445f1e8ce50204d73ceeac6f7dc52a154530838',
        'rate_limiter.h': '55a0558b22f69ded51d26efc2e7a1e80fc23ac76517e201b453dbcb5b2fadf45',
        'table.h': '125e69dc867dd2aed5a5511f7ca72a60448f9a63d8bd57ca345bb1f1fd508393',
        'c.h': '64df7b64f82a768b49d5ca203eefd2101f3eacb68c0b9d44db459f403ca1c4ac',
    },
}


def check_enums(code, source, headers, header, version):
    for filename, expected in HEADERS[version].items():
        path = header if filename == 'c.h' else headers / filename
        text = path.read_text(encoding='utf-8')
        if hashlib.sha256(text.encode()).hexdigest() != expected:
            raise ValueError(f'Unexpected RocksDB {version} header: {path}')
        pattern = (r'enum (?:class )?(?:ChecksumType|BlockSearchType|IndexType|DataBlockIndexType|'
                   r'SizeApproximationFlags|Mode)\s*[^{;]*\{[^}]+\};')
        code.extend(re.findall(pattern, text))

    members = {
        'INCLUDE_MEMTABLES': 'SizeApproximationFlags::INCLUDE_MEMTABLES',
        'INCLUDE_FILES': 'SizeApproximationFlags::INCLUDE_FILES',
        'RATE_READS_ONLY': 'Mode::kReadsOnly', 'RATE_WRITES_ONLY': 'Mode::kWritesOnly',
        'RATE_ALL_IO': 'Mode::kAllIo', 'CHECKSUM_NONE': 'kNoChecksum', 'CHECKSUM_CRC32C': 'kCRC32c',
        'CHECKSUM_XXHASH': 'kxxHash', 'CHECKSUM_XXHASH64': 'kxxHash64', 'CHECKSUM_XXH3': 'kXXH3',
        'INDEX_BINARY_SEARCH': 'kBinarySearch', 'INDEX_HASH_SEARCH': 'kHashSearch',
        'INDEX_TWO_LEVEL': 'kTwoLevelIndexSearch', 'INDEX_BINARY_FIRST_KEY': 'kBinarySearchWithFirstKey',
        'DATA_BLOCK_BINARY_SEARCH': 'kDataBlockBinarySearch', 'DATA_BLOCK_BINARY_AND_HASH': 'kDataBlockBinaryAndHash',
    }
    for tier in ('fallback', 'none', 'flush_and_similar', 'all'):
        members['PINNING_' + tier.upper()] = f'rocksdb_block_based_k_{tier}_pinning_tier'
    c_members = {
        'INDEX_BINARY_SEARCH': 'index_type_binary_search', 'INDEX_HASH_SEARCH': 'index_type_hash_search',
        'INDEX_TWO_LEVEL': 'index_type_two_level_index_search',
        'DATA_BLOCK_BINARY_SEARCH': 'data_block_index_type_binary_search',
        'DATA_BLOCK_BINARY_AND_HASH': 'data_block_index_type_binary_search_and_hash',
    }
    if version == '11.1.1':
        members.update(INDEX_BLOCK_BINARY='kBinary', INDEX_BLOCK_INTERPOLATION='kInterpolation', INDEX_BLOCK_AUTO='kAuto')
        c_members.update(INDEX_BLOCK_BINARY='index_block_search_type_binary',
                         INDEX_BLOCK_INTERPOLATION='index_block_search_type_interpolation')
    constants = re.findall(r'^export const (c_int|c_char) (\w+) = (\d+)$', source, re.M)
    if len(constants) != len(members) or {name for _, name, _ in constants} != members.keys():
        raise ValueError('Unexpected RocksDB storage constant inventory')
    for kind, name, value in constants:
        if kind != ('c_char' if name.startswith('CHECKSUM_') else 'c_int'):
            raise ValueError(f'Wrong constant type for {name}')
        code.append(f'static_assert(static_cast<int>({members[name]}) == {value}, "{name}");')
        if name in c_members:
            code.append(f'static_assert(rocksdb_block_based_table_{c_members[name]} == {value}, "{name}");')
    return len(constants)


def check_signatures(code, sources, windows):
    types = {'c_size': 'size_t', 'c_int': 'int', 'c_uint': 'unsigned int', 'c_double': 'double',
             'c_char': 'char', 'c_uchar': 'unsigned char', 'uint64': 'uint64_t', 'int64': 'int64_t', 'bool': 'bool'}
    types.update({name: native for native, name in
                  re.findall(r'extern "(rocksdb_\w+_t\*)" class (\w+)', '\n'.join(sources))})
    symbols = {}
    pattern = (r'^extern "(rocksdb_\w+)" @header\("rocksdb/c.h"\) @no_raise (.*?)func (\w+)\(([^)]*)\)'
               r'(?: as ([\w?]+))?$')
    for name, annotation, local, args, ret in re.findall(pattern, sources[0], re.M):
        signature = [types[part.split()[0].rstrip('?')] for part in args.split(',') if part]
        if annotation:
            qualifier = re.fullmatch(r'@c_const\((\d+)\) ', annotation)
            if not qualifier or int(qualifier[1]) >= len(signature):
                raise ValueError(f'Unexpected annotation on {name}')
            index = int(qualifier[1])
            signature[index] = 'const ' + signature[index]
        result = types[ret.rstrip('?')] if ret else 'void'
        pointer = f'{result} (*)({", ".join(signature)})'
        code.append(f'static_assert(std::is_same_v<decltype(&{name}), {pointer}>, "{name}");')
        if local in symbols or name in symbols.values():
            raise ValueError(f'Duplicate storage declaration {name}')
        symbols[local] = name
    if len(symbols) != (102 if windows else 93):
        raise ValueError(f'Unexpected storage function count: {len(symbols)}')
    return symbols


def public_methods(symbols, sources):
    methods = {}

    def record(method, block):
        for called in set(re.findall(r'\b(_\w+)\(', block)) & symbols.keys():
            methods.setdefault(symbols[called], set()).add(method)

    for source in sources:
        for cls, body in re.findall(r'^export class (\w+)\n(.*?)^end$', source, re.M | re.S):
            pattern = r'^    (?:private |static )?(?:func )?(\w+)\(.*?\)(.*?)^    end$'
            for name, block in re.findall(pattern, body, re.M | re.S):
                method = f'{cls}.{name}'
                if method == 'FilterPolicy._moveTo':
                    method = 'BlockBasedTableOptions.setFilterPolicy'
                record(method, block)
        for name, block in re.findall(r'^export func (\w+)\(.*?\)(.*?)^end$', source, re.M | re.S):
            record(name, block)
    missing = set(symbols.values()) - methods.keys()
    if missing:
        raise ValueError(f'Missing public mapping: {sorted(missing)}')
    return {symbol: ' and '.join(sorted(paths)) for symbol, paths in sorted(methods.items())}


def verify(root, headers, compiler):
    package = root / 'rocksdb'
    manifest = json.loads((package / 'xlang.package.json').read_text(encoding='utf-8'))
    platform = manifest['native']['platform']
    version = {'win_x64': '11.1.1', 'linux_x64': '9.11.2'}[platform]
    header = package / 'include/rocksdb/c.h'
    storage = package / 'src/rocksdb_storage.xl'
    sources = [(package / f'src/rocksdb_{part}.xl').read_text(encoding='utf-8')
               for part in ('storage', 'configuration', 'recovery')]
    code = ['#include <type_traits>', '#include <cstdint>', '#include <rocksdb/c.h>']
    constants = check_enums(code, sources[0], headers, header, version)
    symbols = check_signatures(code, sources, platform == 'win_x64')
    mapping = public_methods(symbols, sources[:2])
    unit = '\n'.join(code) + '\n'
    subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsyntax-only',
                    '-I', str(package / 'include'), '-x', 'c++', '-'], input=unit.encode(), check=True)
    return {'version': version, 'headerSha256': hashlib.sha256(header.read_bytes()).hexdigest(),
            'sdkHeadersLfSha256': HEADERS[version], 'storageSha256': hashlib.sha256(storage.read_bytes()).hexdigest(),
            'unitSha256': hashlib.sha256(unit.encode()).hexdigest(), 'signatures': len(mapping),
            'constants': constants, 'mapping': mapping}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--headers', type=Path, required=True, help='Directory containing db.h, table.h and rate_limiter.h')
    parser.add_argument('--compiler', default='g++')
    parser.add_argument('--receipt', type=Path, required=True)
    args = parser.parse_args()
    result = verify(args.package_root, args.headers, args.compiler)
    args.receipt.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8', newline='\n')
    print(f'{result["version"]}: {result["signatures"]} signatures and {result["constants"]} constants verified')
