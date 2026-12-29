"""Review LevelDB 1.23 public C++ declarations from two catalog_extlib_header runs."""

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path


# Routes describe the available surface, not behavioral coverage. Keep partial
# routes and abstract interfaces visible instead of treating a virtual call as
# support for arbitrary user implementations.
ROUTES = {
    'Cache': 'LruCache accepts bytes or Slice subranges for insert, lookup and erase. CacheEntry pins copied data. CacheDeleter borrows the retired key and value. Cache.observe() and Cache.withProvider() wrap the engine block cache via leveldb::Cache. The factory returns a fresh owned C++ implementation and borrows its delegate.',
    'Comparator': 'Comparator supports bytewise, C callbacks and CppComparatorProvider. C++ implementations supply both key shortening methods.',
    'DB': 'Database and Snapshot accept bytes or Slice keys. Writes accept complete byte strings or two Slice fields. OpenOptions, getStatus, putStatus, removeStatus and writeStatus preserve typed DB results. Open, repair and destroy expose typed statuses. openWithProvider accepts a matched C++ DB subclass over a retained delegate. writeGuard rejects Put, Delete and Write.',
    'Range': 'Range, Range.fromSlices, Database.approximateRanges and Database.approximateSizes.',
    'Env': 'Environment, dependent files and background work. File factories also expose typed openStatus results. withProvider installs a native Env factory and retains its delegate. readOnly rejects file mutations.',
    'EnvWrapper': 'Environment.observe, target and activity. The wrapper records each public forwarding operation.',
    'FileLock': 'Environment.lockFile, lockFileStatus and FileLock.release.',
    'FilterPolicy': 'FilterPolicy, FilterProvider and CppFilterProvider expose createFilter and keyMayMatch. Only the C provider requires a nonempty key set.',
    'Iterator': 'Iterator, cleanup registration, TableIterator and NativeIterator.seek with bytes or Slice, empty/error factories, CppIteratorProvider decorators and counted prefix filtering.',
    'Logger': 'Logger.writeLine uses a literal %s with Logv. FileLogger.openStatus preserves errors. MemoryLogger collects counted Logv output with sequence numbers, truncation and eviction counters. LoggerProvider '
              'instances can be shared with OpenOptions.setLogger. Raw variadic formatting is not public.',
    'RandomAccessFile': 'RandomAccessFile.openStatus, read, readInto and close. keepPartial preserves a valid prefix with a non-OK status.',
    'SequentialFile': 'SequentialFile.openStatus, read, readInto, skip and close. keepPartial preserves a valid prefix with a non-OK status.',
    'WritableFile': 'WritableFile.openStatus, append, appendFrom, Slice.appendTo, flush, sync and close. File writes preserve status even for partial writes.',
    'Options': 'OpenOptions, settings snapshots, reuse_logs and dependency setters.',
    'ReadOptions': 'ReadOptions and Snapshot references.',
    'WriteOptions': 'WriteOptions.setSync.',
    'Slice': 'Slice retains bytes and exposes counted subviews. Use view() for independent cursors, data() for a byte copy. BatchSlice is borrowed in callbacks.',
    'Status': 'Status, status factories and typed classifications. Native assignment maps to value snapshots.',
    'Table': 'Table.openStatus preserves Table::Open errors. Table over RandomAccessFile, TableIterator, approximateOffsetOf with bytes or Slice and retained options dependencies.',
    'TableBuilder': 'TableBuilder.openStatus, add with bytes or Slice pairs, TableOptions, retained OpenOptions providers and rejection of conflicting filter or cache options.',
    'WriteBatch': 'WriteBatch including put and remove with bytes or Slice arguments, assign, approximateSize, append and visitStatus.',
    'WriteBatch::Handler': 'BatchVisitor with synchronous borrowed views.',
    'CompressionType': 'NO_COMPRESSION and SNAPPY_COMPRESSION.',
}

FREE = {
    'NewLRUCache': 'Cache', 'BytewiseComparator': 'Comparator', 'DestroyDB': 'DB', 'RepairDB': 'DB',
    'kMajorVersion': 'DB', 'kMinorVersion': 'DB', 'DumpFile': 'Env', 'Log': 'Logger',
    'ReadFileToString': 'Env', 'WriteStringToFile': 'Env', 'NewMemEnv': 'Env',
    'NewBloomFilterPolicy': 'FilterPolicy', 'NewEmptyIterator': 'Iterator',
    'NewErrorIterator': 'Iterator', 'operator!=': 'Slice', 'operator==': 'Slice',
}

KINDS = {'CXXMethodDecl', 'CXXConstructorDecl', 'CXXDestructorDecl', 'FieldDecl', 'FunctionDecl',
         'VarDecl', 'EnumConstantDecl', 'TypeAliasDecl'}


def catalog(path, platform):
    raw = path.read_bytes()
    data = json.loads(raw)
    records = {}
    for item in data['declarations']:
        if item['kind'] not in KINDS:
            continue
        name = item['name'].removeprefix('leveldb::')
        group = name.rpartition('::')[0] or FREE.get(name)
        if group not in ROUTES:
            raise ValueError(f'Unclassified SDK declaration {name}')
        # Retain overloads, but compare va_list by semantic role across ABIs.
        signature = item.get('type', '')
        identity = (name, item['kind'], 'va_list' if name == 'Logger::Logv' else signature)
        if identity in records:
            raise ValueError(f'Duplicate SDK declaration {identity}')
        records[identity] = {'group': group, 'name': name, 'kind': item['kind'], 'type': signature,
                             'header': item['header'], 'pureVirtual': item.get('pure', False)}
    counts = Counter(item['kind'] for item in records.values())
    if counts['CXXMethodDecl'] != 131 or counts['FunctionDecl'] != (13 if platform == 'win_x64' else 14):
        raise ValueError(f'Expected the pinned LevelDB 1.23 C++ headers, found {counts}')
    return {'catalogSha256': hashlib.sha256(raw).hexdigest(), 'headerSha256': data['headers'],
            'declarationsByKind': dict(counts)}, records


def inventory(windows, linux):
    win, first = catalog(windows, 'win_x64')
    lin, second = catalog(linux, 'linux_x64')
    if first.keys() - second.keys() or second.keys() - first.keys() != {
            ('NewMemEnv', 'FunctionDecl', 'Env *(Env *)')}:
        raise ValueError('Unexpected platform-specific public signatures')
    groups = {name: {'route': text, 'declarations': []} for name, text in ROUTES.items()}
    for identity, item in sorted(second.items()):
        entry = dict(item)
        group = entry.pop('group')
        if identity not in first:
            entry['headerPlatforms'] = ['linux_x64']
        elif first[identity]['type'] != item['type']:
            entry['type'] = {'win_x64': first[identity]['type'], 'linux_x64': item['type']}
        groups[group]['declarations'].append(entry)
    return {'win_x64': win, 'linux_x64': lin, 'groups': groups,
            'scope': 'Public declarations by group, excluding private, protected, implicit and deleted '
                     'members. Counts do not establish implementation or semantic parity. The Windows SDK '
                     'omits the memenv header. The adapter uses the declaration from the pinned source.'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ('windows', 'linux', 'output'):
        parser.add_argument('--' + flag, type=Path, required=True)
    args = parser.parse_args()
    data = inventory(args.windows, args.linux)
    args.output.write_text(json.dumps(data, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    for platform in ('win_x64', 'linux_x64'):
        print(platform, data[platform]['declarationsByKind'])


if __name__ == '__main__':
    main()
