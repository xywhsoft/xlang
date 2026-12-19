"""Trace RocksDB transaction, indexed batch, SST and configured I/O calls made by the xlang suite.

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


SST_GROUPS = {
    'external': (r'sstfilewriter_\w+|envoptions_\w+|ingestexternalfileoptions_\w+|ingest_external_file(?:_cf)?', 25),
    'metadata': (r'get_column_family_metadata(?:_cf)?|(?:column_family|level|sst_file)_metadata_\w+', 19),
    'timestamps': (r'(?:put|delete|singledelete|get|multi_get)(?:_cf)?_with_ts|readoptions_set_timestamp', 11),
    'settings': (r'get_options_from_string|options_create_copy|options_set_comparator', 3),
    'manager': (r'sst_file_manager_\w+|options_set_sst_file_manager', 13),
}


def sst_inventory(src, declarations, symbols, windows):
    groups = {}
    direct = set()
    if windows:
        source = (src / 'src/rocksdb_sst_manager.xl').read_text(encoding='utf-8')
        direct = set(re.findall(r'extern "(rocksdb_sst_file_manager_\w+)" @header\("rocksdb/c.h"\)', source))
        if len(direct) != 10:
            raise RuntimeError('Unexpected direct SST manager bindings')
    traced = set()
    for group, (pattern, count) in SST_GROUPS.items():
        name = rf'\b(rocksdb_(?:{pattern}))'
        public = set(re.findall(name + r'\s*\(', declarations))
        exports = set(re.findall(name + r'\s*$', symbols, re.M))
        expected = 0 if group == 'manager' and not windows else count
        if len(public) != expected or exports != public:
            raise RuntimeError(f'Unexpected SST {group} declarations or exports ({len(public)}, {len(exports)})')
        groups[group] = sorted(public)
        traced.update(public - direct)
    if not direct <= set(groups['manager']):
        raise RuntimeError('SST manager binding absent from SDK')
    return {'groups': groups, 'directBindings': sorted(direct), 'traced': len(traced)}, sorted(traced)


def option_inventory(src, declarations, symbols, windows):
    groups = {}
    for name, pattern, expected in (
        ('read', r'readoptions_\w+', 36 if windows else 37),
        ('write', r'writeoptions_\w+', 14),
        ('iterators', r'iter_\w+|create_iterators?|create_iterator_cf', 19 if windows else 16),
        ('batchAndProbe', r'key_may_exist(?:_cf)?|batched_multi_get_cf(?:_slice)?', 4 if windows else 3),
        ('singleDelete', r'singledelete(?:_cf)?', 2),
    ):
        symbol = rf'\b(rocksdb_(?:{pattern}))'
        public = set(re.findall(symbol + r'\s*\(', declarations))
        exports = set(re.findall(symbol + r'\s*$', symbols, re.M))
        if len(public) != expected or exports != public:
            raise RuntimeError(f'Unexpected {name} API inventory ({len(public)}, {len(exports)})')
        groups[name] = sorted(public)
    source = (src / 'src/rocksdb_options.xl').read_text(encoding='utf-8')
    direct = set(re.findall(r'extern "(rocksdb_(?:read|write)options_\w+)" @header\("rocksdb/c.h"\)', source))
    if len(direct) != 42 or not set(groups['write']) <= direct or not direct <= set(groups['write'] + groups['read']):
        raise RuntimeError('Unexpected direct option bindings')
    # All read accessors are also called during copy-on-write. Only three
    # write accessors participate in the bridge's default database setup.
    direct_only = set(groups['write']) - {'rocksdb_writeoptions_create', 'rocksdb_writeoptions_destroy',
                                          'rocksdb_writeoptions_set_sync'}
    traced = set().union(*groups.values()) - direct_only
    return {'groups': groups, 'directBindings': sorted(direct), 'directOnly': sorted(direct_only),
            'traced': len(traced)}, traced


def configuration_inventory(src, declarations, symbols, windows):
    """Keep directly linked option calls separate from C adapter counters."""
    source = (src / 'src/rocksdb_configuration.xl').read_text(encoding='utf-8')
    direct = set(re.findall(r'extern "(rocksdb_\w+)" @header\("rocksdb/c.h"\)', source))
    adapters = {'rocksdb_' + name for name in (
        'options_create_copy get_options_from_string options_set_max_bytes_for_level_multiplier_additional '
        'options_statistics_get_string options_set_prefix_extractor options_set_db_log_dir options_set_wal_dir '
        'slicetransform_create_fixed_prefix slicetransform_create_noop open_for_read_only open_with_ttl '
        'property_value property_value_cf property_int property_int_cf set_options set_options_cf '
        'compact_range compact_range_cf compact_range_opt compact_range_cf_opt suggest_compact_range '
        'suggest_compact_range_cf compactoptions_set_full_history_ts_low wait_for_compact '
        'wait_for_compact_options_get_close_db get_full_history_ts_low increase_full_history_ts_low'
    ).split()}
    declared = set(re.findall(r'\b(rocksdb_\w+)\s*\(', declarations))
    exports = set(re.findall(r'\b(rocksdb_\w+)\s*$', symbols, re.M))
    expected = 298 if windows else 291
    if len(direct) != expected or (direct | adapters) - (declared & exports):
        raise RuntimeError('Unexpected RocksDB configuration declarations or exports')
    groups = {}
    for group in ('options', 'compactoptions', 'fifo_compaction_options', 'universal_compaction_options',
                  'wait_for_compact_options', 'statistics_histogram_data'):
        public = {name for name in declared if name.startswith(f'rocksdb_{group}_')}
        missing = public - direct - adapters
        if len(missing) != ((21 if windows else 15) if group == 'options' else 0):
            raise RuntimeError(f'Unexpected configuration inventory for {group}: {sorted(missing)}')
        groups[group] = {'declared': len(public), 'outsideGroup': sorted(missing)}
    return {'groups': groups, 'directBindings': sorted(direct), 'adapterCalls': sorted(adapters)}, adapters


def storage_inventory(src, declarations, symbols, windows):
    patterns = {
        'cache': r'(?:cache|lru_cache_options|hyper_clock_cache_options)_\w+',
        'tables': r'(?:block_based_options|cuckoo_options|filterpolicy)_\w+',
        'buffersAndRate': r'(?:write_buffer_manager|ratelimiter)_\w+',
        'memory': r'(?:memory_consumers|approximate_memory_usage)_\w+|memory_allocator_destroy|jemalloc_nodump_allocator_create',
        'pathsAndSizes': r'dbpath_\w+|approximate_sizes(?:_cf(?:_with_flags)?)?',
        'factories': r'file_checksum_gen_\w+|sst_partitioner_\w+',
        'options': (r'options_set_(?:env|blob_cache|row_cache|block_based_table_factory|cuckoo_table_factory|'
                    r'write_buffer_manager|ratelimiter|db_paths|cf_paths|file_checksum_gen_factory|sst_partitioner_factory)'),
    }
    source = (src / 'src/rocksdb_storage.xl').read_text(encoding='utf-8')
    direct = set(re.findall(r'extern "(rocksdb_\w+)" @header\("rocksdb/c.h"\)', source))
    groups = {}
    for group, pattern in patterns.items():
        name = rf'\b(rocksdb_(?:{pattern}))'
        public = set(re.findall(name + r'\s*\(', declarations))
        exported = set(re.findall(name + r'\s*$', symbols, re.M))
        # Ubuntu also exports the two local implementation helpers from c.cc.
        # Neither is part of the SDK's public header.
        internal = ({'rocksdb_filterpolicy_create_bloom_format', 'rocksdb_filterpolicy_create_ribbon_format'}
                    if group == 'tables' and not windows else set())
        if public & internal or public | internal != exported:
            raise RuntimeError(f'Unexpected storage exports: {sorted(public ^ exported)}')
        groups[group] = sorted(public)
    inventory = set().union(*groups.values())
    adapters = inventory - direct
    if len(direct) != (102 if windows else 93) or not direct <= inventory or len(adapters) != 10:
        raise RuntimeError(f'Unexpected storage inventory: {sorted(inventory ^ direct)}')
    return {'groups': groups, 'directBindings': sorted(direct), 'adapterCalls': sorted(adapters)}, adapters


def public_references(src, metadata, declarations, symbols, windows, timeout):
    """Measure name coverage separately from traced calls and ABI checks."""
    declared = set(re.findall(r'\b(rocksdb_\w+)\s*\(', declarations))
    exports = set(re.findall(r'\b(rocksdb_\w+)\s*$', symbols, re.M))
    bridge = src / 'native' / metadata['native']['loadName']
    command = ['objdump', '-p'] if windows else ['nm', '-D', '--undefined-only']
    imports = subprocess.check_output([*command, str(bridge)], timeout=timeout).decode('utf-8', 'replace')
    native = set(re.findall(r'\b(rocksdb_\w+)\s*$', imports, re.M))
    direct = set()
    for name in metadata['artifact']['xlSources']:
        source = (src / name).read_text(encoding='utf-8')
        direct.update(re.findall(r'^\s*(?:export\s+)?extern\s+"(rocksdb_\w+)"', source, re.M))
    missing = (native | direct) - exports
    if missing:
        raise RuntimeError(f'RocksDB references missing from the runtime: {sorted(missing)}')
    public = declared & exports
    return {'headerFunctionNames': len(declared), 'runtimeExportsMatchedToHeader': len(public),
            'bridgeImports': len(native), 'directDeclarations': len(direct), 'both': len(native & direct),
            'publicNamesReferenced': len(public & (native | direct)),
            'publicNamesWithoutReference': sorted(public - (native | direct)),
            'declaredNotExported': sorted(declared - exports)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=90)
    parser.add_argument('--include-indexed', action='store_true')
    parser.add_argument('--include-batches', action='store_true',
                        help='Trace all ordinary WriteBatch operations in the pinned C header')
    parser.add_argument('--include-storage', action='store_true',
                        help='Check table, cache, buffer manager, storage and memory use APIs')
    parser.add_argument('--include-configuration', action='store_true',
                        help='Check database configuration, statistics and compaction imports and adapters')
    parser.add_argument('--include-options', action='store_true',
                        help='Trace read/write options, iterators, batched pins, probes and single deletions')
    parser.add_argument('--include-sst', action='store_true',
                        help='Trace SST, metadata and timestamp adapters. List direct xlang declarations separately.')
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
    if (args.include_indexed or args.include_sst or args.include_options or args.include_configuration
            or args.include_storage or args.include_batches):
        sdk = src / 'native' / ('librocksdb.dll' if windows else 'librocksdb.so.9.11')
        command = ['objdump', '-p'] if windows else ['nm', '-D', '--defined-only']
        symbols = subprocess.check_output([*command, str(sdk)], timeout=args.timeout).decode('utf-8', 'replace')
    batches = []
    if args.include_batches:
        pattern = r'\b(rocksdb_writebatch_(?!wi_)\w+)'
        public = set(re.findall(pattern + r'\s*\(', declarations))
        exported = set(re.findall(pattern + r'\s*$', symbols, re.M))
        if public != exported or len(public) != (37 if windows else 35):
            raise RuntimeError(f'Unexpected WriteBatch inventory ({len(public)}): {sorted(public ^ exported)}')
        batches = sorted(public)
        names.extend(batches)
    if args.include_indexed:
        api = set(re.findall(r'\b(rocksdb_(?:writebatch_wi_\w+|write_writebatch_wi))\s*\(', declarations))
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
    sst = {}
    if args.include_sst:
        sst, sst_names = sst_inventory(src, declarations, symbols, windows)
        names.extend(sst_names)
    options = {}
    if args.include_options:
        options, adapters = option_inventory(src, declarations, symbols, windows)
        names.extend(sorted(adapters - set(names)))
    configuration = {}
    direct_only = set()
    if args.include_configuration:
        configuration, adapters = configuration_inventory(src, declarations, symbols, windows)
        names.extend(sorted(adapters - set(names)))
        direct_only = set(configuration['directBindings']) - set(names)
    storage = {}
    if args.include_storage:
        storage, adapters = storage_inventory(src, declarations, symbols, windows)
        names.extend(sorted(adapters - set(names)))
        direct_only.update(set(storage['directBindings']) - set(names))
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
                        *([str(native / 'libstdc++-6.dll')] if windows else ['-lstdc++']), '-o', str(bridge)],
                       check=True, timeout=args.timeout)
        metadata['native']['sha256'] = digest(bridge)
        manifest.write_text(json.dumps(metadata, indent=2) + '\n', encoding='utf-8', newline='\n')
        trace = work / 'calls.log'
        result = work / 'result.json'
        subprocess.run([sys.executable, str(ROOT / 'tools/check_native_extlib.py'), 'rocksdb',
                        '--cli', str(cli), '--package-root', str(work), '--receipt', str(result),
                        '--timeout', str(args.timeout),
                        *(['--rocksdb-imports'] if args.include_options or args.include_configuration or args.include_storage else [])],
                       env={**os.environ, 'XLANG_ROCKSDB_TRACE': str(trace)},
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
                  'declared': len(names) + len(sst.get('directBindings', [])) +
                              len(options.get('directOnly', [])) + len(direct_only) +
                              sum(len(indexed.get(key, [])) for key in ('unexported', 'unsupportedBySdk')),
                  'calls': {name: {mode: seen[name] for mode, seen in counts.items()} for name in names},
                  'missing': missing}
        if indexed:
            report['indexed'] = indexed
        if batches:
            report['batches'] = batches
        if sst:
            report['sst'] = sst
        if options:
            imports = checks['option_imports']
            imported = set().union(*(v['imports'] for v in imports.values()))
            if len(imports) != 2 or imported != set(options['directBindings']):
                raise RuntimeError(f'Unexpected standalone option imports: {imported ^ set(options["directBindings"])}')
            options['standalone'] = imports
            report['options'] = options
        if configuration:
            imports = checks['configuration_imports']
            imported = set().union(*(v['imports'] for v in imports.values()))
            expected = set(configuration['directBindings'])
            if len(imports) != 5 or imported != expected:
                raise RuntimeError(f'Unexpected standalone configuration imports: {sorted(imported ^ expected)}')
            configuration['standalone'] = imports
            report['configuration'] = configuration
        if storage:
            imports = checks['storage_imports']
            imported = set().union(*(v['imports'] for v in imports.values()))
            expected = set(storage['directBindings'])
            if len(imports) != 6 or imported != expected:
                raise RuntimeError(f'Unexpected standalone storage imports: {sorted(imported ^ expected)}')
            storage['standalone'] = imports
            report['storage'] = storage
        if sst or options or configuration or storage or batches:
            report['publicReferences'] = public_references(src, metadata, declarations, symbols, windows, args.timeout)
        args.receipt.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8', newline='\n')
        for mode, seen in counts.items():
            print(f'{mode}: {len(seen)}/{len(names)} targeted functions, {sum(seen.values())} calls')
        if any(missing.values()):
            raise RuntimeError(f'Unexercised RocksDB calls: {missing}')
        if digest(src / 'native' / bridge.name) != candidate:
            raise RuntimeError('Candidate changed during tracing')


if __name__ == '__main__':
    main()
