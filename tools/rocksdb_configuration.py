"""Generate direct, type-checked RocksDB option calls from the pinned target c.h."""

import re


# Opaque handles have uniform ownership. Only scalar accessor signatures are inferred.
FAMILIES = {
    'options': 'Options',
    'compactoptions': 'CompactOptions',
    'wait_for_compact_options': 'WaitForCompactOptions',
    'fifo_compaction_options': 'FifoCompactionOptions',
    'universal_compaction_options': 'UniversalCompactionOptions',
}
SCALARS = {'int': 'c_int', 'unsigned int': 'c_uint', 'uint32_t': 'c_uint', 'int64_t': 'int64',
           'uint64_t': 'uint64', 'size_t': 'c_size', 'unsigned char': 'c_uchar', 'double': 'c_double'}
ENUMS = ('no_compression', 'level_compaction', 'similar_size_compaction_stop_style',
         'statistics_level_disable_all', 'tolerate_corrupted_tail_records_recovery')


def camel(name):
    first, *rest = name.lower().split('_')
    return first + ''.join(w.capitalize() for w in rest)


def constants(header):
    for body in re.findall(r'enum\s*\{([^}]+)\}', header):
        if not any(re.search(r'\brocksdb_' + first + r'\s*=', body) for first in ENUMS):
            continue
        values = {}
        for line in body.split(','):
            if not line.strip():
                continue
            name, value = map(str.strip, line.split('='))
            values[name] = int(value) if value.isdigit() else values[value]
            yield f'export const c_int {name[8:].upper()} = {values[name]}'


def performance(header, template):
    """Generate only the level and metric enums exposed by this target's C API."""
    declarations = []
    metrics = []
    for first, prefix in [('uninitialized', 'PERF_'), ('user_key_comparison_count', 'METRIC_')]:
        body = re.search(r'enum\s*\{\s*(rocksdb_' + first + r'\s*=[^}]+)\}', header)[1]
        for index, entry in enumerate(body.strip().rstrip(',').split(',')):
            item = re.fullmatch(r'rocksdb_(\w+)(?:\s*=\s*(\d+))?', entry.strip())
            # Both pinned headers reserve two unnamed IDs before the sentinel.
            if item and item[1] == 'total_metric_count' and int(item[2]) == index + 2:
                declarations.append(f'export const c_int PERF_TOTAL_METRIC_COUNT = {item[2]}')
                declarations.append(f'export const c_int PERF_METRIC_COUNT = {index}')
                break
            if not item or (item[2] is not None and int(item[2]) != index):
                raise ValueError(f'Unexpected RocksDB performance enum: {entry}')
            name = item[1]
            if prefix == 'METRIC_':
                metrics.append(name)
            declarations.append(f'export const c_int {prefix}{name.upper()} = {index}')
    if len(metrics) not in (77, 83) or not declarations[-1].startswith('export const c_int PERF_METRIC_COUNT ='):
        raise ValueError('Unexpected RocksDB metric inventory')
    entries = ',\n        '.join(f'"{metric}"' for metric in metrics)
    return template.replace('@PERF_CONSTANTS@', '\n'.join(declarations)).replace('@PERF_NAMES@', entries)


def platform_source(template, windows):
    return re.sub(r'^@WINDOWS_ONLY@\n(.*?)^@END_WINDOWS@\n', r'\1' if windows else '',
                  template, flags=re.M | re.S)


def generate(header, template, test, windows, statistics):
    template = platform_source(template, windows)
    header = re.sub(r'/\*.*?\*/|//[^\n]*', '', header, flags=re.S)
    api = {name: (ret.strip(), ' '.join(args.split())) for ret, name, args in
           re.findall(r'ROCKSDB_LIBRARY_API\s+([\w\s*]+?)(rocksdb_\w+)\s*\(([^();]*)\)\s*;', header)}
    declarations, classes, checks = [], [], []
    for prefix, cls in FAMILIES.items():
        base = 'rocksdb_' + prefix + '_'
        opaque = '_' + cls + 'Native'
        native = f'rocksdb_{prefix}_t*'
        declarations.append(f'extern "{native}" class {opaque} @header("rocksdb/c.h") @lifetime("caller")\n'
                            '    native point handle\nend')
        variable = camel(prefix)
        checks.append(f'    auto {variable} = rocksdb.{cls}()')
        if cls == 'Options':
            checks.append('    options.enableStatistics()')
        methods = []
        bound = set()

        def declare(fn, args, ret=''):
            name = base + fn
            if name not in api or name in bound:
                raise ValueError(name)
            bound.add(name)
            symbol = '_' + cls + '_' + camel(fn)
            result = f' as {ret}' if ret else ''
            declarations.append(f'extern "{name}" @header("rocksdb/c.h") @no_raise '
                                f'func {symbol}({args}){result}')
            return symbol

        init = declare('create', '', opaque + '?')
        release = declare('destroy', opaque + ' handle')
        for name, (ret, args) in sorted(api.items()):
            if not name.startswith(base + 'get_') or ret not in SCALARS:
                continue
            field = name[len(base + 'get_'):]
            getter = declare('get_' + field, opaque + ' handle', SCALARS[ret])
            setter = 'set_' + field if field != 'compaction_readahead_size' else field
            result, params = api[base + setter]
            first, arg, *extra = params.split(', ')
            if result != 'void' or first.split()[0] != args.split()[0] or not args.startswith(native):
                raise ValueError(name)
            arg_type = next(t for k, t in SCALARS.items() if arg == k or arg.startswith(k + ' '))
            is_bool = (ret == 'unsigned char' and field != 'bottommost_level_compaction') or field == 'use_fsync'
            if extra and (extra != ['unsigned char'] or field != 'bottommost_compression_options_use_zstd_dict_trainer'):
                raise ValueError(name)
            enabled = ', c_uchar enabled' if extra else ''
            write = declare(setter, f'{opaque} handle, {arg_type} value{enabled}')
            public = camel(field)
            set_method = 'set' + public[0].upper() + public[1:]
            value = f'{arg_type}(value)' if is_bool else 'value'
            option = ', bool enabled = true' if extra else ''
            passed = ', c_uchar(enabled)' if extra else ''
            suffix = ' != 0' if is_bool else ''
            get_type = 'bool' if is_bool else SCALARS[ret]
            set_type = 'bool' if is_bool else arg_type
            methods.append(f'    func {set_method}({set_type} value{option})\n'
                           f'        {write}(self._handle(), {value}{passed})\n    end\n\n'
                           f'    func {public}() as {get_type}\n'
                           f'        return {getter}(self._handle()){suffix}\n    end')
            if is_bool:
                samples = ('true', 'false')
            else:
                sample = {'c_double': '0.375', 'uint64': '4294967317', 'int64': '-1',
                          'c_size': '123456', 'c_uint': '13'}.get(arg_type, '1')
                if field in ('statistics_level', 'num_levels', 'max_write_buffer_number'):
                    sample = '4'
                if field in ('wal_compression', 'bottommost_level_compaction'):
                    sample = '0'
                samples = (f'{arg_type}({sample})',)
            for sample in samples:
                checks.append(f'    {variable}.{set_method}({sample})')
                checks.append(f'    assert {variable}.{public}() == {sample}')
        if cls != 'Options':
            unbound = {name for name in api if name.startswith(base)} - bound
            if unbound - {'rocksdb_compactoptions_set_full_history_ts_low'}:
                raise ValueError(sorted(unbound))
        checks.append(f'    {variable}.close()')
        blocks = '\n\n'.join(methods)
        extras = ''
        owner = ''
        init_owner = ''
        release_owner = ''
        if cls == 'Options':
            template, extras = template.split('@OPTIONS_METHODS@')
            owner = '\n    private point storageEnvironment\n    private point sharedFilter'
            init_owner = '\n        self.storageEnvironment = null\n        self.sharedFilter = null'
            release_owner = ('\n        _environmentClose(self.storageEnvironment)\n        self.storageEnvironment = null'
                             '\n        _sharedRelease(self.sharedFilter)\n        self.sharedFilter = null')
        classes.append(f"""export class {cls}
    private {opaque}? handle{owner}

    create(){init_owner}
        self.handle = {init}()
        if self.handle == null then throw RuntimeError "Unable to allocate RocksDB {cls}" end
    end

    destroy()
        self.close()
    end

    func close()
        {opaque}? old = self.handle
        self.handle = null
        if old != null then {release}(old) end{release_owner}
    end

    func _handle() as {opaque}
        {opaque}? result = self.handle
        if result == null then throw RuntimeError "RocksDB {cls} is closed" end
        return result
    end

{blocks}
{extras}end""")
    ids = []
    metrics = statistics['11.1.1' if windows else '9.11.2']
    for key in ('TICKER', 'HISTOGRAM'):
        ids.extend(f'export const c_uint {key}_{name} = {i}' for i, name in enumerate(metrics[key]))
        ids.append(f'export const c_uint {key}_ENUM_MAX = {len(metrics[key])}')
    source = '\n'.join([*constants(header), *ids, *declarations, template, *classes])
    if windows:
        minimum = ('extern "rocksdb_options_add_compact_on_deletion_collector_factory_min_file_size" '
                   '@header("rocksdb/c.h") @no_raise func _collectMin(_OptionsNative settings, '
                   'c_size window, c_size count, c_double ratio, uint64 minimum)\n')
        source = minimum + source.replace('@MINIMUM@', '''
    func addCompactOnDeletionMinFileSize(c_size window, c_size count, c_double ratio, uint64 minimum)
        _collectMin(self._handle(), window, count, ratio, minimum)
    end
''')
        test = test.replace('@MINIMUM@', '    opts.addCompactOnDeletionMinFileSize(100, 50, 0.5, 4096)')
    else:
        source = source.replace('@MINIMUM@', '')
        test = test.replace('@MINIMUM@', '')
    return source + '\n', test.replace('@ACCESSORS@', '\n'.join(checks))
