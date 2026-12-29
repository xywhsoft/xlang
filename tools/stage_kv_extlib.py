"""Stage LevelDB or RocksDB from a matching SDK and native library."""

import argparse
import hashlib
import json
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile


REPO = Path(__file__).resolve().parents[1]
BINDING = REPO / 'lib/bindings/kv_native'
LEVELDB_CXX_HEADERS = (
    'cache.h', 'comparator.h', 'db.h', 'dumpfile.h', 'env.h', 'export.h', 'filter_policy.h',
    'iterator.h', 'options.h', 'slice.h', 'status.h', 'table.h', 'table_builder.h', 'write_batch.h',
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=('leveldb', 'rocksdb'))
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--library', type=Path, required=True)
    parser.add_argument('--headers', type=Path, required=True)
    parser.add_argument('--runtime-include', type=Path, help='matching xlang runtime include directory')
    parser.add_argument('--license', type=Path, required=True)
    parser.add_argument('--native-version', required=True)
    parser.add_argument('--dependency', type=Path, action='append', default=[])
    parser.add_argument('--notice', type=Path, action='append', default=[])
    args = parser.parse_args()
    host = platform.system()
    if host not in ('Windows', 'Linux') or platform.machine().lower() not in ('x86_64', 'amd64'):
        parser.error('Expected Windows x64 or Linux x86_64')
    windows = host == 'Windows'
    leveldb = args.engine == 'leveldb'
    platform_name = 'win_x64' if windows else 'linux_x64'
    bridge = f'xlang_{args.engine}.dll' if windows else f'libxlang_{args.engine}.so'
    sst = 'xlang_leveldb_sst.dll' if windows else 'libxlang_leveldb_sst.so'
    destination = args.package_root.resolve() / args.engine
    if destination.exists():
        parser.error(f'Use a fresh package root: {destination} already exists')
    library = args.library.absolute()
    native_files = [library, *(path.absolute() for path in args.dependency)]
    headers = args.headers.resolve(strict=True)
    public_headers = [headers / args.engine / 'c.h']
    if leveldb:
        public_headers.extend(headers / 'leveldb' / name for name in LEVELDB_CXX_HEADERS)
    runtime_include = (args.runtime_include or REPO / 'release' / platform_name / 'include').resolve()
    if not (runtime_include / '__xl_runtime/xrt_decl.h').is_file():
        parser.error(f'Missing xlang runtime declarations in {runtime_include}')
    for required in [*native_files, *public_headers, args.license, *args.notice]:
        if not required.is_file():
            parser.error(f'Missing SDK file: {required}')
    if leveldb:
        # db/c.cc's private C handle layout is only verified for these two binaries.
        expected = ('b87f5f303792f54fc84073526afac29f0abdd02867edc8fb4387b12ea26520a9' if windows else
                    '206b839f3af990d8afd4c5471d9ac0cb7b99bea881cab6f3035ab7e27db52e88')
        if hashlib.sha256(library.read_bytes()).hexdigest() != expected:
            parser.error('The LevelDB bridge requires the pinned 1.23 binary for native C handle access')
    if not leveldb:
        expected = ('5ccf0734b2a821826458c2ccb312d40dc02cfa0f504e96ba9dcdc2e557338765' if windows else
                    '64df7b64f82a768b49d5ca203eefd2101f3eacb68c0b9d44db459f403ca1c4ac')
        if hashlib.sha256(public_headers[0].read_bytes().replace(b'\r\n', b'\n')).hexdigest() != expected:
            parser.error('Expected the pinned RocksDB C API for this target (Windows 11.1.1, Linux 9.11.2)')
        # Collector factories share the C++ owner's lifetime across C handles.
        # Both options layouts must match their pinned db/c.cc implementations.
        sdk = headers / 'rocksdb'
        digest = hashlib.sha256()
        for path in sorted(sdk.rglob('*.h'), key=lambda f: f.as_posix()):
            digest.update(path.relative_to(sdk).as_posix().encode() + b'\0' + hashlib.sha256(path.read_bytes()).digest())
        cpp_hash, runtime_hash = (
            ('489361eb98c48aff3880ff39d4991f47f88a38474d266587f5e85e2263abf514',
             '71b71d0ca05fcc5a345d9a2ecdd1b10e1804bbbc98e29744e215eff7adddd686') if windows else
            ('cbd85caf549c71dd5e021351b95d5adf1cde504c8d248132eff42fc57e6d53e5',
             '3cf46ff1237f9ab6b540fbdda694d4e1dedd9015146c857092cde0145bd91942'))
        if digest.hexdigest() != cpp_hash or hashlib.sha256(library.read_bytes()).hexdigest() != runtime_hash:
            parser.error('Expected the matched RocksDB C++ SDK and runtime library')
    bridge_names = {bridge, sst} if leveldb else {bridge}
    if len({*bridge_names, *(path.name for path in native_files)}) != len(native_files) + len(bridge_names):
        parser.error('Duplicate runtime file name')

    native = destination / 'native'
    native.mkdir(parents=True)
    for file in native_files:
        shutil.copy2(file, native / file.name)
    options = (['-DXL_KV_BUILD_DLL', '-static-libgcc'] if windows else
               ['-fPIC', '-Wl,-z,defs', '-Wl,--disable-new-dtags,-rpath,$ORIGIN',
                f'-Wl,-rpath-link,{native}'])
    native_sources = [BINDING / 'native/kv_binding.c']
    if leveldb:
        native_sources.append(BINDING / 'native/leveldb_dependencies.c')
    else:
        options.extend(('-DXL_KV_ROCKSDB', '-DXL_ROCKSDB_IMPORT_BRIDGE', '-DXL_ROCKSDB_TRANSACTION_METRICS'))
        if not windows:
            options.append('-pthread')
        if windows:
            # librocksdb frees Wait's response with UCRT free(). The final
            # bridge link must match the C++ objects' allocator as well.
            options.extend(('-DXL_ROCKSDB_COLUMN_EXPORT', '-mcrtdll=ucrt', '-no-pthread'))
    with tempfile.TemporaryDirectory(prefix='xl-kv-') as directory:
        runtime = ['-ldl'] if leveldb and not windows else []
        if not leveldb:
            # Windows 11.1.1 options.h requires C++20. Linux 9.11.2 uses C++17.
            flags = ['-DXL_KV_BUILD_DLL', '-mcrtdll=ucrt'] if windows else ['-fPIC', '-pthread']
            for component in ('events', 'filter', 'import', 'merge', 'service', 'transaction_metrics'):
                obj = Path(directory) / f'{component}.o'
                dialect = '-std=c++20' if windows and component in ('service', 'transaction_metrics') else '-std=c++17'
                subprocess.run(['gcc' if windows else 'g++', dialect, '-O2', '-Wall', '-Wextra', '-Werror',
                                *flags, '-isystem', str(headers), '-isystem', str(runtime_include),
                                '-c', str(BINDING / f'native/rocksdb_{component}.cc'), '-o', str(obj)], check=True)
                native_sources.append(obj)
            runtime = ([str(native / 'libstdc++-6.dll'), str(native / 'libwinpthread-1.dll')] if windows else ['-lstdc++'])
        subprocess.run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared',
                        *options, '-isystem', str(headers), '-isystem', str(runtime_include), *map(str, native_sources),
                        str(native / library.name), *runtime, '-o', str(native / bridge)], check=True)
    if leveldb:
        cxx_flags = (['-DXL_LEVELDB_SST_BUILD', '-mcrtdll=ucrt'] if windows else options)
        cxx_link = [str(native / library.name)]
        if windows:
            for runtime in ('libstdc++-6.dll', 'libgcc_s_seh-1.dll'):
                if not (native / runtime).is_file():
                    parser.error(f'Missing matched LevelDB C++ runtime: {runtime}')
                cxx_link.append(str(native / runtime))
        else:
            cxx_link.append('-ldl')
        # The .cc suffix selects C++. On Windows avoid g++ implicitly linking a
        # static libstdc++ ahead of LevelDB's matched UCRT runtime DLL.
        subprocess.run(['gcc' if windows else 'g++', '-std=c++11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared',
                        *cxx_flags, '-isystem', str(headers), '-isystem', str(runtime_include),
                        str(BINDING / 'native/leveldb_sst.cc'),
                        *cxx_link, '-o', str(native / sst)], check=True)

    files = {'src/database.xl.in': 'src/database.xl', 'examples/basic.xl.in': 'examples/basic.xl',
             'test/boundaries.xl.in': 'test/boundaries.xl', 'README.md': 'README.md',
             'include/kv_binding_abi.h.in': f'include/{args.engine}_binding_abi.h'}
    methods = ''
    if leveldb:
        files.update({name: name for name in ('src/leveldb_advanced.xl', 'src/leveldb_admin.xl',
                                               'src/leveldb_dependencies.xl', 'include/leveldb_dependencies_abi.h',
                                               'src/leveldb_sst.xl', 'src/leveldb_slice.xl', 'include/leveldb_sst_abi.h',
                                               'include/leveldb_advanced_abi.h', 'include/leveldb_admin_abi.h',
                                               'examples/snapshot.xl', 'test/leveldb_resources.xl',
                                               'examples/maintenance.xl', 'test/leveldb_admin.xl',
                                               'examples/dependencies.xl', 'test/leveldb_providers.xl',
                                               'test/leveldb_providers.h', 'test/leveldb_providers.cc',
                                               'examples/table.xl', 'test/leveldb_sst.xl',
                                               'src/leveldb_env.xl', 'examples/environment.xl',
                                               'test/leveldb_env.xl', 'examples/iterators.xl',
                                               'test/leveldb_iterators.xl', 'examples/background.xl',
                                               'test/leveldb_background.xl', 'test/leveldb_tasks.xl',
                                               'examples/receiving_log.xl', 'test/leveldb_shared_log.xl',
                                               'examples/inventory_note.xl', 'test/leveldb_file_status.xl',
                                               'test/leveldb_file_status_errors.xl',
                                               'examples/stock_review.xl', 'test/leveldb_write_guard.xl',
                                               'examples/batch_budget.xl',
                                               'test/leveldb_batch_status.xl', 'src/leveldb_cache.xl',
                                               'examples/response_cache.xl', 'test/leveldb_cache.xl',
                                               'examples/preview.xl', 'test/leveldb_memory.xl',
                                               'examples/catalog_filter.xl', 'test/leveldb_policies.xl',
                                               'examples/tenant_keys.xl', 'test/leveldb_slices.xl',
                                               'examples/optional_note.xl', 'test/leveldb_db_status.xl',
                                               'examples/stock_handoff.xl', 'test/leveldb_observe.xl',
                                               'test/leveldb_observe_lifetime.xl',
                                               'examples/inventory_audit.xl', 'test/leveldb_read_only.xl',
                                               'test/leveldb_read_only_files.xl',
                                               'examples/warehouse_cache.xl', 'test/leveldb_blocks.xl',
                                               'test/leveldb_blocks_lifetime.xl',
                                               'examples/index_route.xl', 'test/leveldb_separators.xl',
                                               'examples/price_table.xl', 'test/leveldb_table_dependencies.xl',
                                               'examples/restock_table.xl', 'test/leveldb_table_status.xl',
                                               'test/leveldb_read_into.xl', 'examples/join_labels.xl',
                                               'test/leveldb_partial_reads.xl', 'examples/recover_records.xl',
                                               'test/leveldb_append_views.xl', 'examples/shipment_journal.xl',
                                               'test/leveldb_batch_views.xl', 'examples/scan_manifest.xl',
                                               'test/leveldb_database_views.xl', 'examples/decode_manifest.xl',
                                               'test/leveldb_cache_views.xl', 'examples/bin_lookup.xl',
                                               'test/leveldb_table_views.xl', 'examples/shelf_index.xl',
                                               'test/leveldb_iterator_prefix.xl', 'test/leveldb_iterator_wrap.xl',
                                               'examples/bin_audit.xl', 'examples/dispatch_trace.xl',
                                               'test/leveldb_memory_log.xl', 'test/leveldb_log_compaction.xl',
                                               'test/leveldb_table_status_errors.xl',
                                               'examples/start_catalog.xl', 'test/leveldb_open_status.xl',
                                               'test/leveldb_manage_status.xl')})
        methods = (BINDING / 'src/leveldb_methods.xl.in').read_text(encoding='utf-8').rstrip()
    else:
        files.update({name: name for name in ('src/rocksdb_columns.xl', 'src/rocksdb_resources.xl',
                                               'src/rocksdb_recovery.xl', 'include/rocksdb_recovery_abi.h',
                                               'src/rocksdb_wal.xl', 'examples/wal_replay.xl',
                                               'examples/closing_stock.xl', 'test/rocksdb_admin.xl',
                                               'test/rocksdb_range_files.xl',
                                               'test/rocksdb_create_families.xl', 'test/rocksdb_partial_families.xl',
                                               'examples/warehouse_scan.xl', 'test/rocksdb_delimited_prefix.xl',
                                               'test/rocksdb_prefix_scan.xl',
                                               'examples/dispatch_book.xl',
                                               'test/rocksdb_merge_native.cc', 'test/rocksdb_merge_values.xl',
                                               'test/rocksdb_merge_lifetime.xl', 'examples/parcel_route.xl',
                                               'src/rocksdb_merge.xl', 'include/rocksdb_merge_abi.h',
                                               'src/rocksdb_filter.xl', 'include/rocksdb_filter_abi.h',
                                               'examples/prune_catalog.xl', 'test/rocksdb_filter_native.cc',
                                               'examples/route_cleanup.xl', 'test/rocksdb_factory.xl',
                                               'test/rocksdb_factory_errors.xl',
                                               'examples/label_archive.xl', 'test/rocksdb_filter_levels.xl',
                                               'test/rocksdb_filter_level_errors.xl',
                                               'test/rocksdb_filter.xl', 'test/rocksdb_filter_lifetime.xl',
                                               'src/rocksdb_service.xl', 'include/rocksdb_service_abi.h',
                                               'examples/stop_indexer.xl', 'test/rocksdb_cancel_background.xl',
                                               'test/rocksdb_cancel_transactions.xl',
                                               'examples/retire_labels.xl', 'test/rocksdb_shared_filter.xl',
                                               'test/rocksdb_shared_worker.xl', 'test/rocksdb_shared_columns.xl',
                                               'examples/archive_routes.xl', 'test/rocksdb_worker_environment.xl',
                                               'examples/compact_tracking.xl', 'test/rocksdb_worker_policy.xl',
                                               'examples/audit_compaction.xl', 'test/rocksdb_worker_listener.xl',
                                               'examples/short_codes.xl', 'test/rocksdb_length_order.xl',
                                               'test/rocksdb_worker_order.xl',
                                               'examples/compact_stock.xl', 'test/rocksdb_worker_settings.xl',
                                               'test/rocksdb_collectors.xl', 'examples/retire_bins.xl',
                                               'test/rocksdb_worker_rejection.xl',
                                               'examples/recover_stock.xl', 'test/rocksdb_trim.xl',
                                               'test/rocksdb_trim_errors.xl',
                                               'examples/compaction_plan.xl', 'test/rocksdb_service_native.cc',
                                               'test/rocksdb_service_worker.xl',
                                               'test/rocksdb_service.xl', 'test/rocksdb_service_timeout.xl',
                                               'src/rocksdb_events.xl', 'include/rocksdb_events_abi.h',
                                               'examples/flush_health.xl', 'test/rocksdb_reset_rule.xl',
                                               'test/rocksdb_reset_lifetime.xl',
                                               'examples/stock_events.xl', 'test/rocksdb_events_native.cc',
                                               'test/rocksdb_events.xl', 'test/rocksdb_event_lifetime.xl',
                                               'src/rocksdb_log.xl', 'include/rocksdb_log_abi.h', 'test/rocksdb_log_native.c',
                                               'examples/import_log.xl', 'test/rocksdb_log.xl', 'test/rocksdb_log_lifetime.xl',
                                               'examples/label_buffer.xl', 'test/rocksdb_buffer.xl', 'test/rocksdb_buffer_transactions.xl',
                                               'examples/check_buffers.xl', 'test/rocksdb_saved.xl',
                                               'test/rocksdb_saved_errors.xl', 'examples/read_cost.xl', 'test/rocksdb_performance.xl',
                                               'test/rocksdb_perf_errors.xl',
                                               'test/rocksdb_wal.xl', 'test/rocksdb_wal_columns.xl',
                                               'examples/read_replica.xl', 'test/rocksdb_secondary.xl',
                                               'test/rocksdb_secondary_columns.xl', 'test/rocksdb_ttl_columns.xl',
                                               'include/rocksdb_files_abi.h',
                                               'examples/recovery.xl', 'test/rocksdb_recovery.xl',
                                               'test/rocksdb_recovery_native.c',
                                               'src/rocksdb_transactions.xl', 'include/rocksdb_transactions_abi.h',
                                               'test/rocksdb_lock_owners.xl', 'test/rocksdb_lock_limits.xl',
                                               'examples/dock_locks.xl',
                                               'test/rocksdb_undo_read.xl', 'test/rocksdb_undo_errors.xl',
                                               'examples/choose_dock.xl',
                                               'test/rocksdb_txn_snapshots.xl', 'test/rocksdb_txn_snapshot_errors.xl',
                                               'test/rocksdb_database_entities.xl', 'test/rocksdb_database_entity_errors.xl',
                                               'test/rocksdb_stored_entities.xl', 'examples/inbound_labels.xl',
                                               'test/rocksdb_entities.xl', 'test/rocksdb_entity_errors.xl',
                                               'test/rocksdb_entity_conflicts.xl', 'examples/parcel_record.xl',
                                               'examples/shift_inventory.xl',
                                               'test/rocksdb_txn_modes.xl', 'test/rocksdb_txn_conflicts.xl',
                                               'examples/gate_refresh.xl',
                                               'test/rocksdb_txn_log.xl', 'test/rocksdb_txn_log_errors.xl',
                                               'examples/dispatch_seal.xl',
                                               'test/rocksdb_txn_metrics.xl', 'test/rocksdb_txn_states.xl',
                                               'examples/dispatch_changes.xl',
                                               'examples/transactions.xl', 'test/rocksdb_transactions.xl',
                                               'src/rocksdb_reads.xl', 'include/rocksdb_reads_abi.h',
                                               'test/rocksdb_prepare.xl', 'test/rocksdb_reads.xl',
                                               'test/rocksdb_transactions_native.c',
                                               'test/rocksdb_restart.xl', 'test/rocksdb_replay.xl',
                                               'test/rocksdb_merge.xl',
                                               'src/rocksdb_indexed.xl', 'include/rocksdb_indexed_abi.h',
                                               'test/rocksdb_indexed.xl',
                                               'examples/indexed.xl', 'test/rocksdb_records.xl',
                                               'test/rocksdb_comparator.xl', 'test/rocksdb_indexed_native.c',
                                               'src/rocksdb_sst.xl', 'include/rocksdb_sst_abi.h',
                                               'examples/ingest.xl', 'test/rocksdb_sst.xl',
                                               'test/rocksdb_ingest.xl', 'test/rocksdb_sst_comparator.xl',
                                               'test/rocksdb_timestamps.xl', 'test/rocksdb_sst_errors.xl',
                                               'test/rocksdb_sst_native.c',
                                               'include/rocksdb_columns_abi.h', 'examples/column_families.xl',
                                               'test/rocksdb_columns.xl', 'test/rocksdb_columns_native.c')})
        methods = (BINDING / 'src/rocksdb_methods.xl.in').read_text(encoding='utf-8').rstrip()
        files['src/rocksdb_files.xl.in'] = 'src/rocksdb_files.xl'
        files['src/rocksdb_options.xl.in'] = 'src/rocksdb_options.xl'
        files['include/rocksdb_options_abi.h'] = 'include/rocksdb_options_abi.h'
        files['include/rocksdb_configuration_abi.h'] = 'include/rocksdb_configuration_abi.h'
        files['include/rocksdb_storage_abi.h'] = 'include/rocksdb_storage_abi.h'
        files['include/rocksdb_batch_abi.h'] = 'include/rocksdb_batch_abi.h'
        files['examples/batches.xl'] = 'examples/batches.xl'
        batch_tests = ('test/rocksdb_batches.xl', 'test/rocksdb_batch_limits.xl', 'test/rocksdb_batch_timestamps.xl')
        files.update({name: name for name in (*batch_tests, 'test/rocksdb_batch_native.c')})
        files['examples/cache.xl'] = 'examples/cache.xl'
        files['test/rocksdb_cache.xl'] = 'test/rocksdb_cache.xl'
        files.update({name: name for name in ('test/rocksdb_storage_paths.xl', 'test/rocksdb_storage_lifetime.xl',
                                               'test/rocksdb_storage_limits.xl')})
        files['src/rocksdb_maintenance.xl'] = 'src/rocksdb_maintenance.xl'
        files.update({name: name for name in ('examples/tuning.xl', 'test/rocksdb_statistics.xl',
                                               'test/rocksdb_maintenance.xl', 'test/rocksdb_history_low.xl')})
        files['examples/scan.xl'] = 'examples/scan.xl'
        files['test/rocksdb_options_native.c'] = 'test/rocksdb_options_native.c'
        files['test/rocksdb_configuration_native.c'] = 'test/rocksdb_configuration_native.c'
        files['test/rocksdb_storage_native.c'] = 'test/rocksdb_storage_native.c'
        files.update({name: name for name in ('test/rocksdb_options.xl', 'test/rocksdb_write_settings.xl',
                                               'test/rocksdb_history.xl', 'test/rocksdb_iterators.xl',
                                               'test/rocksdb_pin_batch.xl', 'test/rocksdb_tiers.xl')})
        if not windows:
            files['test/rocksdb_legacy_read.xl'] = 'test/rocksdb_legacy_read.xl'
        methods += (BINDING / 'src/rocksdb_import_methods.xl.in').read_text(encoding='utf-8').rstrip()
        files.update({name: name for name in ('src/rocksdb_import.xl', 'test/rocksdb_import.xl',
                                               'test/rocksdb_import_retry.xl', 'examples/archive_picks.xl')})
        if windows:
            methods += (BINDING / 'src/rocksdb_indexed_pin_methods.xl.in').read_text(encoding='utf-8').rstrip()
            files['test/rocksdb_import_native.cc'] = 'test/rocksdb_import_native.cc'
            files['src/rocksdb_indexed_pin.xl'] = 'src/rocksdb_indexed_pin.xl'
            files['test/rocksdb_indexed_pins.xl'] = 'test/rocksdb_indexed_pins.xl'
            files['src/rocksdb_sst_manager.xl'] = 'src/rocksdb_sst_manager.xl'
            files['test/rocksdb_sst_manager.xl'] = 'test/rocksdb_sst_manager.xl'
    for template, staged in files.items():
        path = destination / staged
        path.parent.mkdir(parents=True, exist_ok=True)
        text = (BINDING / template).read_text(encoding='utf-8')
        if template == 'src/database.xl.in':
            text = text.replace('\n@ENGINE_METHODS@', methods)
        if template == 'src/rocksdb_options.xl.in':
            # Array record ABI checks require the SDK's actual struct tag.
            if windows:
                text = text.replace('XlRocksScanKey', 'rocksdb_slice_t')
            decl = ('extern "xl_rocksdb_read_managed" @header("rocksdb_options_abi.h") @no_raise '
                    'func _readManaged(point settings, c_int enabled)')
            method = ('\n    func setManaged(bool enabled)\n'
                      '        _readManaged(self.writable(), c_int(enabled))\n    end')
            text = text.replace('@MANAGED_DECL@', '' if windows else decl)
            text = text.replace('@MANAGED_METHOD@', '' if windows else method)
        path.write_text(text.replace('@ENGINE@', args.engine).replace('@UPPER@', args.engine.upper()),
                        encoding='utf-8', newline='\n')
    include = destination / 'include' / args.engine
    include.mkdir()
    for header in public_headers:
        shutil.copy2(header, include / header.name)
    with (destination / 'README.md').open('a', encoding='utf-8', newline='\n') as readme:
        readme.write((BINDING / f'{args.engine}.md').read_text(encoding='utf-8'))
    shutil.copy2(args.license, destination / f'LICENSE.{args.engine}')
    if args.notice:
        if len({file.name for file in args.notice}) != len(args.notice):
            parser.error('Use distinct notice-file names')
        notices = destination / 'notices'
        notices.mkdir()
        for file in args.notice:
            shutil.copy2(file, notices / file.name)
    hashes = {path.name: hashlib.sha256(path.read_bytes()).hexdigest() for path in sorted(native.iterdir())}
    sources = ['src/database.xl']
    tests = ['test/boundaries.xl']
    links = [f'native/{bridge}']
    if leveldb:
        sources.extend(('src/leveldb_advanced.xl', 'src/leveldb_admin.xl', 'src/leveldb_dependencies.xl'))
        tests.extend(('test/leveldb_resources.xl', 'test/leveldb_admin.xl', 'test/leveldb_providers.xl'))
        sources.extend(('src/leveldb_slice.xl', 'src/leveldb_sst.xl', 'src/leveldb_env.xl', 'src/leveldb_cache.xl'))
        tests.extend(('examples/basic.xl', 'examples/background.xl', 'examples/dependencies.xl',
                      'examples/environment.xl', 'examples/iterators.xl', 'examples/maintenance.xl',
                      'examples/snapshot.xl', 'examples/table.xl'))
        tests.extend(('test/leveldb_sst.xl', 'test/leveldb_env.xl', 'test/leveldb_iterators.xl',
                      'test/leveldb_background.xl', 'test/leveldb_tasks.xl',
                      'examples/receiving_log.xl', 'test/leveldb_shared_log.xl',
                      'examples/inventory_note.xl', 'test/leveldb_file_status.xl',
                      'test/leveldb_file_status_errors.xl',
                      'examples/stock_review.xl', 'test/leveldb_write_guard.xl',
                      'examples/batch_budget.xl', 'test/leveldb_batch_status.xl',
                      'examples/response_cache.xl', 'test/leveldb_cache.xl', 'examples/preview.xl',
                      'test/leveldb_memory.xl', 'examples/catalog_filter.xl', 'test/leveldb_policies.xl',
                      'examples/tenant_keys.xl', 'test/leveldb_slices.xl',
                      'examples/optional_note.xl', 'test/leveldb_db_status.xl',
                      'examples/stock_handoff.xl', 'test/leveldb_observe.xl',
                      'test/leveldb_observe_lifetime.xl',
                      'examples/inventory_audit.xl', 'test/leveldb_read_only.xl',
                      'test/leveldb_read_only_files.xl',
                      'examples/warehouse_cache.xl', 'test/leveldb_blocks.xl',
                      'test/leveldb_blocks_lifetime.xl',
                      'examples/index_route.xl', 'test/leveldb_separators.xl',
                      'examples/price_table.xl', 'test/leveldb_table_dependencies.xl',
                      'examples/restock_table.xl', 'test/leveldb_table_status.xl',
                      'test/leveldb_read_into.xl', 'examples/join_labels.xl',
                      'test/leveldb_partial_reads.xl', 'examples/recover_records.xl',
                      'test/leveldb_append_views.xl', 'examples/shipment_journal.xl',
                      'test/leveldb_batch_views.xl', 'examples/scan_manifest.xl',
                      'test/leveldb_database_views.xl', 'examples/decode_manifest.xl',
                      'test/leveldb_cache_views.xl', 'examples/bin_lookup.xl',
                      'test/leveldb_table_views.xl', 'examples/shelf_index.xl',
                      'test/leveldb_iterator_prefix.xl', 'test/leveldb_iterator_wrap.xl',
                      'examples/bin_audit.xl', 'examples/dispatch_trace.xl',
                      'test/leveldb_memory_log.xl', 'test/leveldb_log_compaction.xl',
                      'test/leveldb_table_status_errors.xl',
                      'examples/start_catalog.xl', 'test/leveldb_open_status.xl', 'test/leveldb_manage_status.xl'))
        links.extend((f'native/{library.name}', f'native/{sst}'))
    else:
        sources.extend(('src/rocksdb_columns.xl', 'src/rocksdb_resources.xl', 'src/rocksdb_recovery.xl', 'src/rocksdb_wal.xl'))
        tests.extend(('test/rocksdb_columns.xl', 'test/rocksdb_recovery.xl',
                      'test/rocksdb_wal.xl', 'test/rocksdb_wal_columns.xl',
                      'test/rocksdb_secondary.xl', 'test/rocksdb_secondary_columns.xl', 'test/rocksdb_ttl_columns.xl'))
        sources.extend(('src/rocksdb_files.xl', 'src/rocksdb_transactions.xl', 'src/rocksdb_reads.xl'))
        tests.extend(('test/rocksdb_lock_owners.xl', 'test/rocksdb_lock_limits.xl', 'examples/dock_locks.xl'))
        tests.extend(('test/rocksdb_undo_read.xl', 'test/rocksdb_undo_errors.xl', 'examples/choose_dock.xl'))
        tests.extend(('test/rocksdb_database_entities.xl', 'test/rocksdb_database_entity_errors.xl',
                      'test/rocksdb_stored_entities.xl', 'examples/inbound_labels.xl'))
        tests.extend(('test/rocksdb_entities.xl', 'test/rocksdb_entity_errors.xl',
                      'test/rocksdb_entity_conflicts.xl', 'examples/parcel_record.xl'))
        tests.extend(('test/rocksdb_txn_snapshots.xl', 'test/rocksdb_txn_snapshot_errors.xl',
                      'examples/shift_inventory.xl'))
        tests.extend(('test/rocksdb_txn_modes.xl', 'test/rocksdb_txn_conflicts.xl', 'examples/gate_refresh.xl'))
        tests.extend(('test/rocksdb_txn_log.xl', 'test/rocksdb_txn_log_errors.xl', 'examples/dispatch_seal.xl'))
        tests.extend(('test/rocksdb_txn_metrics.xl', 'test/rocksdb_txn_states.xl', 'examples/dispatch_changes.xl'))
        tests.extend(('test/rocksdb_transactions.xl', 'test/rocksdb_prepare.xl', 'test/rocksdb_reads.xl'))
        tests.extend(('test/rocksdb_restart.xl', 'test/rocksdb_replay.xl', 'test/rocksdb_merge.xl'))
        sources.append('src/rocksdb_indexed.xl')
        sources.append('src/rocksdb_sst.xl')
        sources.append('src/rocksdb_options.xl')
        from rocksdb_configuration import generate, performance, platform_source
        perf = performance(public_headers[0].read_text(encoding='utf-8'),
                           (BINDING / 'src/rocksdb_performance.xl.in').read_text(encoding='utf-8'))
        (destination / 'src/rocksdb_performance.xl').write_text(perf, encoding='utf-8', newline='\n')
        sources.append('src/rocksdb_performance.xl')
        sources.append('src/rocksdb_merge.xl')
        tests.extend(('examples/warehouse_scan.xl', 'test/rocksdb_delimited_prefix.xl', 'test/rocksdb_prefix_scan.xl'))
        tests.extend(('examples/dispatch_book.xl', 'test/rocksdb_create_families.xl', 'test/rocksdb_partial_families.xl'))
        tests.extend(('examples/parcel_route.xl', 'test/rocksdb_merge_values.xl', 'test/rocksdb_merge_lifetime.xl'))
        sources.append('src/rocksdb_filter.xl')
        tests.extend(('examples/closing_stock.xl', 'test/rocksdb_admin.xl', 'test/rocksdb_range_files.xl'))
        tests.extend(('examples/route_cleanup.xl', 'test/rocksdb_factory.xl', 'test/rocksdb_factory_errors.xl'))
        tests.extend(('examples/label_archive.xl', 'test/rocksdb_filter_levels.xl',
                      'test/rocksdb_filter_level_errors.xl'))
        tests.extend(('examples/prune_catalog.xl', 'test/rocksdb_filter.xl', 'test/rocksdb_filter_lifetime.xl'))
        sources.append('src/rocksdb_service.xl')
        tests.extend(('examples/stop_indexer.xl', 'test/rocksdb_cancel_background.xl',
                      'test/rocksdb_cancel_transactions.xl'))
        tests.extend(('examples/retire_labels.xl', 'test/rocksdb_shared_filter.xl',
                      'test/rocksdb_shared_worker.xl', 'test/rocksdb_shared_columns.xl'))
        tests.extend(('examples/archive_routes.xl', 'test/rocksdb_worker_environment.xl'))
        tests.extend(('examples/compact_tracking.xl', 'test/rocksdb_worker_policy.xl'))
        tests.extend(('examples/audit_compaction.xl', 'test/rocksdb_worker_listener.xl'))
        tests.extend(('examples/short_codes.xl', 'test/rocksdb_length_order.xl', 'test/rocksdb_worker_order.xl'))
        tests.extend(('examples/compact_stock.xl', 'test/rocksdb_worker_settings.xl', 'test/rocksdb_worker_rejection.xl'))
        tests.extend(('test/rocksdb_collectors.xl', 'examples/retire_bins.xl'))
        tests.append('test/rocksdb_service_worker.xl')
        tests.extend(('examples/recover_stock.xl', 'test/rocksdb_trim.xl', 'test/rocksdb_trim_errors.xl'))
        tests.extend(('examples/compaction_plan.xl', 'test/rocksdb_service.xl', 'test/rocksdb_service_timeout.xl'))
        sources.append('src/rocksdb_events.xl')
        tests.extend(('examples/flush_health.xl', 'test/rocksdb_reset_rule.xl', 'test/rocksdb_reset_lifetime.xl'))
        tests.extend(('examples/stock_events.xl', 'test/rocksdb_events.xl', 'test/rocksdb_event_lifetime.xl'))
        sources.append('src/rocksdb_log.xl')
        tests.extend(('examples/import_log.xl', 'test/rocksdb_log.xl', 'test/rocksdb_log_lifetime.xl'))
        tests.extend(('examples/label_buffer.xl', 'test/rocksdb_buffer.xl', 'test/rocksdb_buffer_transactions.xl'))
        tests.extend(('examples/check_buffers.xl', 'test/rocksdb_saved.xl', 'test/rocksdb_saved_errors.xl'))
        tests.extend(('examples/read_cost.xl', 'test/rocksdb_performance.xl', 'test/rocksdb_perf_errors.xl'))
        storage = platform_source((BINDING / 'src/rocksdb_storage.xl.in').read_text(encoding='utf-8'), windows)
        (destination / 'src/rocksdb_storage.xl').write_text(storage, encoding='utf-8', newline='\n')
        sources.append('src/rocksdb_storage.xl')
        tables = platform_source((BINDING / 'test/rocksdb_tables.xl.in').read_text(encoding='utf-8'), windows)
        (destination / 'test/rocksdb_tables.xl').write_text(tables, encoding='utf-8', newline='\n')
        tests.extend(('test/rocksdb_cache.xl', 'test/rocksdb_tables.xl'))
        tests.extend(('test/rocksdb_storage_paths.xl', 'test/rocksdb_storage_lifetime.xl',
                      'test/rocksdb_storage_limits.xl'))
        tests.extend(batch_tests)
        config, accessors = generate(public_headers[0].read_text(encoding='utf-8'),
                                     (BINDING / 'src/rocksdb_configuration.xl.in').read_text(encoding='utf-8'),
                                     (BINDING / 'test/rocksdb_configuration.xl.in').read_text(encoding='utf-8'),
                                     windows, json.loads((BINDING / 'rocksdb_statistics.json').read_text(encoding='utf-8')))
        (destination / 'src/rocksdb_configuration.xl').write_text(config, encoding='utf-8', newline='\n')
        (destination / 'test/rocksdb_configuration.xl').write_text(accessors, encoding='utf-8', newline='\n')
        sources.append('src/rocksdb_configuration.xl')
        sources.append('src/rocksdb_maintenance.xl')
        tests.append('test/rocksdb_configuration.xl')
        tests.extend(('test/rocksdb_statistics.xl', 'test/rocksdb_maintenance.xl', 'test/rocksdb_history_low.xl'))
        tests.extend(('test/rocksdb_options.xl', 'test/rocksdb_write_settings.xl',
                      'test/rocksdb_history.xl', 'test/rocksdb_iterators.xl', 'test/rocksdb_pin_batch.xl',
                      'test/rocksdb_tiers.xl'))
        if not windows:
            tests.append('test/rocksdb_legacy_read.xl')
        tests.extend(('test/rocksdb_sst.xl', 'test/rocksdb_ingest.xl', 'test/rocksdb_sst_comparator.xl',
                      'test/rocksdb_timestamps.xl', 'test/rocksdb_sst_errors.xl'))
        tests.extend(('test/rocksdb_indexed.xl', 'test/rocksdb_records.xl', 'test/rocksdb_comparator.xl'))
        sources.append('src/rocksdb_import.xl')
        tests.extend(('test/rocksdb_import.xl', 'test/rocksdb_import_retry.xl', 'examples/archive_picks.xl'))
        if windows:
            sources.append('src/rocksdb_indexed_pin.xl')
            tests.append('test/rocksdb_indexed_pins.xl')
            sources.append('src/rocksdb_sst_manager.xl')
            tests.append('test/rocksdb_sst_manager.xl')
        links.append(f'native/{library.name}')
    manifest = {
        'format': 'xlang-package-1', 'name': args.engine, 'version': '2.33.0' if leveldb else '2.44.0',
        'abiVersion': '1', 'kind': 'demo6-extlib',
        'artifact': {'kind': 'source', 'xlSources': sources,
                     'includeDirs': ['include'], 'xrtModules': []},
        'coverage': {'mode': 'suite', 'tests': tests},
        'links': links, 'loadlibs': links, 'dependencies': [],
        'native': {'singleton': False, 'loadName': bridge, 'version': args.native_version,
                   'linkage': 'dynamic', 'platform': platform_name, 'sha256': hashes[bridge]},
    }
    (destination / 'xlang.package.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'package': str(destination), 'runtime_sha256': hashes}, indent=2))


if __name__ == '__main__':
    main()
