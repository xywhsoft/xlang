"""Compare a staged RocksDB package with its pinned C header and linked binaries."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess


TARGETS = {
    'win_x64': ('RocksDB 11.1.1', 'librocksdb.dll', 1049,
                '5ccf0734b2a821826458c2ccb312d40dc02cfa0f504e96ba9dcdc2e557338765'),
    'linux_x64': ('RocksDB 9.11.2', 'librocksdb.so.9.11', 883,
                  '64df7b64f82a768b49d5ca203eefd2101f3eacb68c0b9d44db459f403ca1c4ac'),
}


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def public_names(header):
    text = re.sub(r'/\*.*?\*/|//[^\n]*', '', header, flags=re.S)
    names = re.findall(r'\bextern\s+ROCKSDB_LIBRARY_API\s+[\w\s*]+?\b(\w+)\s*\(', text)
    if len(set(names)) != len(names) or len(names) != len(re.findall(r'\bextern\s+ROCKSDB_LIBRARY_API\b', text)):
        raise ValueError('Duplicate or unrecognized RocksDB public declaration')
    return set(names)


def symbols(file, objdump, windows, imports):
    data = subprocess.check_output([objdump, '-p' if windows else '-T', str(file)]).decode('utf-8', 'replace').replace('\r\n', '\n')
    if windows:
        table, _, exports = data.partition('The Export Tables')
        data = table if imports else exports
    else:
        data = '\n'.join(row for row in data.splitlines() if ('*UND*' in row) == imports)
    result = set(re.findall(r'\b((?:DEPRECATED_)?rocksdb_\w+)[ \t]*$', data, re.M))
    if not result:
        raise ValueError(f'Could not read RocksDB symbols from {file}')
    return result


def check_perf(package, cc, implementation):
    path = package / 'src/rocksdb_performance.xl'
    if not path.is_file():
        return None
    source = path.read_text(encoding='utf-8')
    exported = re.findall(r'^export const c_int (\w+) = (\d+)$', source, re.M)
    constants = {name: int(value) for name, value in exported}
    names = sorted((value, key[7:].lower()) for key, value in constants.items() if key.startswith('METRIC_'))
    displays = re.findall(r'"(\w+)"', source.split('array<string> names = [', 1)[1].split(']', 1)[0])
    if (names != list(enumerate(displays)) or len(names) != constants['PERF_METRIC_COUNT']
            or len(names) + 2 != constants['PERF_TOTAL_METRIC_COUNT'] or len(names) + 8 != len(exported)):
        raise ValueError('Inconsistent generated RocksDB performance names or IDs')
    checks = ['#include <rocksdb/c.h>']
    for key, value in exported:
        if key == 'PERF_METRIC_COUNT':
            continue
        symbol = 'rocksdb_' + key.split('_', 1)[1].lower()
        checks.append(f'_Static_assert({symbol} == {value}, "{symbol}");')
    subprocess.run([cc, '-std=c11', '-isystem', str(package / 'include'), '-fsyntax-only', '-x', 'c', '-'],
                   input='\n'.join(checks) + '\n', check=True, text=True)
    result = {'metrics': len(names), 'sdkSentinel': constants['PERF_TOTAL_METRIC_COUNT'],
              'compiledConstantChecks': len(checks) - 1, 'sourceSha256': digest(path)}
    if implementation:
        code = implementation.read_text(encoding='utf-8')
        start = code.index('uint64_t rocksdb_perfcontext_metric(')
        body = code[start:code.index('\n}', start)]
        cases = re.findall(r'case rocksdb_(\w+):\s*return rep->(\w+);', body)
        if sorted(cases) != sorted((name, name) for name in displays):
            raise ValueError('Inconsistent C API selectors and native PerfContext fields')
        result.update(checkedNativeFields=len(cases), implementationSha256=digest(implementation))
    return result


# The two published c.h files describe functions that cannot be used directly.
# Classify gaps without changing either the numerator or the denominator.
_IMPLEMENTATIONS = {
    'win_x64': '3e513ee412f140da8aa7d7a6d8fc92b69bb03a774829532073e9610673399b13',
    'linux_x64': 'ab620ea34ad084c86b254f70a35411618c13ab29747d204cb78363979578ffa4',
}


def review_gaps(platform, text, declarations, available, linked, implementation_hash):
    reasons = {}
    for name in sorted(declarations - linked):
        if name not in available:
            reasons[name] = 'missing-export'
        elif re.search(r'// DO NOT USE - ' + re.escape(name) + r' is not yet supported\b', text):
            reasons[name] = 'unsupported-by-sdk'
        else:
            reasons[name] = 'unreviewed'

    # These observations rely on the actual implementation, not just the
    # existence of identically named functions in other RocksDB releases.
    if implementation_hash != _IMPLEMENTATIONS[platform]:
        return reasons

    def mark(name, reason):
        if reasons.get(name) == 'unreviewed':
            reasons[name] = reason

    if 'rocksdb_livefiles_add' in linked:
        mark('rocksdb_livefile_destroy', 'livefiles-add-consumes-entry')
    if 'rocksdb_options_set_compaction_filter_factory' in linked:
        mark('rocksdb_compactionfilterfactory_destroy', 'options-own-filter-factory')

    # Older adapters have no factory provider. Newer ones retain the
    # shared owner via the pinned C++ options wrapper in rocksdb_service.cc.
    if not re.search(r'rocksdb_table_properties_collector_factory_t\s*\*\s*rocksdb_\w+\s*\(', text):
        for name in ('rocksdb_table_properties_collector_factory_destroy',
                     'rocksdb_options_add_table_properties_collector_factory',
                     'rocksdb_compaction_service_options_override_add_table_properties_collector_factory'):
            mark(name, 'no-public-c-factory-source')

    mark('rocksdb_reset_status', 'background-error-observer-only')
    mark('rocksdb_comparator_with_ts_create', 'custom-timestamp-comparator-pending')
    mark('rocksdb_compaction_service_options_override_set_comparator', 'worker-comparator-pending')
    return reasons


def check_transaction_metrics(package, platform, implementation):
    source = (package / 'src/rocksdb_transactions.xl').read_text(encoding='utf-8')
    names = ('STARTED', 'AWAITING_PREPARE', 'PREPARED', 'AWAITING_COMMIT',
             'COMMITTED', 'AWAITING_ROLLBACK', 'ROLLED_BACK', 'LOCKS_STOLEN')
    states = re.findall(r'^export const int TXN_(\w+) = (\d+)$', source, re.M)
    if states != [(name, str(i)) for i, name in enumerate(names)]:
        raise ValueError('Unexpected RocksDB transaction states')
    result = {'states': len(states), 'checkedHandleLayout': False}
    if implementation:
        code = implementation.read_text(encoding='utf-8')
        layout = r'struct rocksdb_transaction_t\s*\{\s*Transaction\s*\*\s*rep\s*;\s*\};'
        if digest(implementation) != _IMPLEMENTATIONS[platform] or len(re.findall(layout, code)) != 1:
            raise ValueError('Expected the pinned RocksDB transaction handle layout in db/c.cc')
        if 'func _txdbLocks(' in source:
            database = r'struct rocksdb_transactiondb_t\s*\{\s*TransactionDB\s*\*\s*rep\s*;\s*\};'
            if len(re.findall(database, code)) != 1:
                raise ValueError('Expected the pinned RocksDB transaction database layout in db/c.cc')
            result['checkedDatabaseLayout'] = True
        if 'func _txnUndoRead(' in source:
            column = (r'struct rocksdb_column_family_handle_t\s*\{\s*ColumnFamilyHandle\s*\*\s*rep\s*;'
                      r'\s*bool\s+immortal\s*;\s*(?:/\*[^*]*\*/\s*)?\};')
            if len(re.findall(column, code)) != 1:
                raise ValueError('Expected the pinned RocksDB column handle layout in db/c.cc')
            result['checkedColumnLayout'] = True
        if 'func _txnEntity(' in source or 'func _dbGetEntity(' in source:
            read_options = (r'struct rocksdb_readoptions_t\s*\{\s*ReadOptions\s+rep\s*;'
                            r'(?:\s*//[^\n]*)?\s*Slice\s+upper_bound\s*;\s*Slice\s+lower_bound\s*;'
                            r'\s*Slice\s+timestamp\s*;\s*Slice\s+iter_start_ts\s*;\s*\};')
            if len(re.findall(read_options, code)) != 1:
                raise ValueError('Expected the pinned RocksDB read options layout in db/c.cc')
            result['checkedReadOptionsLayout'] = True
        if 'func _dbGetEntity(' in source or 'func _dbPutEntity(' in source:
            handle = r'struct rocksdb_t\s*\{\s*DB\s*\*\s*rep\s*;\s*\};'
            if len(re.findall(handle, code)) != 1:
                raise ValueError('Expected the pinned RocksDB database handle layout in db/c.cc')
            result['checkedBaseDatabaseLayout'] = True
        if 'func _dbPutEntity(' in source:
            options = r'struct rocksdb_writeoptions_t\s*\{\s*WriteOptions\s+rep\s*;\s*\};'
            if len(re.findall(options, code)) != 1:
                raise ValueError('Expected the pinned RocksDB write options layout in db/c.cc')
            result['checkedWriteOptionsLayout'] = True
        result['checkedHandleLayout'] = True
    return result


def verify(root, objdump='objdump', cc='gcc', implementation=None):
    package = root / 'rocksdb'
    manifest_path = package / 'xlang.package.json'
    manifest = json.loads(manifest_path.read_bytes())
    native = manifest['native']
    platform = native['platform']
    version, library, expected, checksum = TARGETS[platform]
    sdk = package / 'native' / library
    bridge = package / 'native' / native['loadName']
    header = package / 'include/rocksdb/c.h'
    text = header.read_text(encoding='utf-8')
    if native['version'] != version or hashlib.sha256(text.encode()).hexdigest() != checksum:
        raise ValueError('Mismatched SDK version or header')
    if digest(bridge) != native['sha256']:
        raise ValueError('The RocksDB adapter does not match the manifest')
    declarations = public_names(text)
    if len(declarations) != expected:
        raise ValueError(f'Expected {expected} declarations, got {len(declarations)}')
    windows = platform == 'win_x64'
    available = symbols(sdk, objdump, windows, False)
    imports = symbols(bridge, objdump, windows, True)
    sources = {f: package / f for f in manifest['artifact']['xlSources']}
    direct = {name for path in sources.values() for name in re.findall(
        r'^\s*extern "((?:DEPRECATED_)?rocksdb_\w+)"', path.read_text(encoding='utf-8'), re.M)}
    if (imports | direct) - available:
        raise ValueError(f'Unresolved RocksDB calls: {sorted((imports | direct) - available)}')
    if direct - declarations:
        raise ValueError(f'Unrecognized direct declarations: {sorted(direct - declarations)}')
    linked = declarations & (imports | direct)
    performance = check_perf(package, cc, implementation)
    if 'test/rocksdb_txn_metrics.xl' in manifest['coverage']['tests']:
        performance['transaction'] = check_transaction_metrics(package, platform, implementation)
    gaps = review_gaps(platform, text, declarations, available, linked, performance.get('implementationSha256'))
    return {'platform': platform, 'sdk': version, 'packageVersion': manifest['version'],
            'manifestSha256': digest(manifest_path), 'headerSha256': digest(header),
            'vendorSha256': digest(sdk), 'adapterSha256': digest(bridge),
            'sourceSha256': {name: digest(path) for name, path in sources.items()},
            'publicCount': len(declarations), 'linkedCount': len(linked),
            'directDeclarations': sorted(direct), 'adapterImports': sorted(imports & declarations),
            'missingExports': sorted(declarations - available),
            'withoutDirectReference': sorted(declarations - linked),
            'referenceReview': gaps, 'performance': performance,
            'scope': 'Static evidence only. Reviewed gaps remain outside linkedCount. Delegation, equivalent behavior, '
                     'callback lifetimes and runtime branch coverage require separate verification.'}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--objdump', default='objdump')
    parser.add_argument('--cc', default='gcc')
    parser.add_argument('--implementation', type=Path, help='Check metric selectors and transaction handle layout against the matching db/c.cc')
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    result = verify(args.package_root, args.objdump, args.cc, args.implementation)
    report = json.dumps(result, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(report, encoding='utf-8')
    print(report, end='')
