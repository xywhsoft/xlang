"""Check MySQL direct declarations and constants against one pinned x64 SDK."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
MYSQL = ROOT / 'lib/bindings/mysql'
DIRECT = re.compile(r'(?:export )?extern "(mysql_\w+)" @no_raise func \w+\(([^)]*)\) as (\w+)$', re.M)
C_TYPES = {'c_uint': 'unsigned int', 'c_ulong': 'unsigned long', 'c_char': 'char',
           'c_int': 'int', 'point': 'MYSQL *', 'string': 'const char *'}


DYNAMIC_TYPES = {
    'DYN_NULL': 'DYN_COL_NULL', 'DYN_INT': 'DYN_COL_INT', 'DYN_UINT': 'DYN_COL_UINT',
    'DYN_DOUBLE': 'DYN_COL_DOUBLE', 'DYN_STRING': 'DYN_COL_STRING', 'DYN_DATETIME': 'DYN_COL_DATETIME',
    'DYN_DATE': 'DYN_COL_DATE', 'DYN_TIME': 'DYN_COL_TIME', 'DYN_COLUMNS': 'DYN_COL_DYNCOL',
    'DYN_TRUNCATED': 'ER_DYNCOL_TRUNCATED',
}


REPLICATION_OPTIONS = {
    'mariadb_rpl_init_ex': 'MARIADB_RPL * (STDCALL *)(MYSQL *, unsigned int)',
    'mariadb_rpl_close': 'void (STDCALL *)(MARIADB_RPL *)',
    'mariadb_rpl_errno': 'uint32_t (STDCALL *)(MARIADB_RPL *)',
    'mariadb_rpl_error': 'const char * (STDCALL *)(MARIADB_RPL *)',
    'mariadb_rpl_optionsv': 'int (STDCALL *)(MARIADB_RPL *, enum mariadb_rpl_option, ...)',
    'mariadb_rpl_open': 'int (STDCALL *)(MARIADB_RPL *)',
    'mariadb_rpl_fetch': 'MARIADB_RPL_EVENT * (STDCALL *)(MARIADB_RPL *, MARIADB_RPL_EVENT *)',
    'mariadb_rpl_extract_rows': ('MARIADB_RPL_ROW * (STDCALL *)(MARIADB_RPL *, MARIADB_RPL_EVENT *, '
                                 'MARIADB_RPL_EVENT *)'),
    'mariadb_free_rpl_event': 'void (STDCALL *)(MARIADB_RPL_EVENT *)',
    'mariadb_rpl_get_optionsv': 'int (STDCALL *)(MARIADB_RPL *, enum mariadb_rpl_option, ...)',
}


def replication_exports(exports):
    source = '\n'.join((MYSQL / 'native' / file).read_text(encoding='utf-8')
                       for file in ('mysql_binlog.inc', 'mysql_replication_rows.inc'))
    calls = set(re.findall(r'\b(mariadb_(?:free_rpl_event|rpl_\w+))\s*\(', source))
    if calls != REPLICATION_OPTIONS.keys():
        raise ValueError(f'Unchecked replication references: {sorted(calls ^ REPLICATION_OPTIONS.keys())}')
    present = {name for name in exports if name.startswith('mariadb_rpl_') or name == 'mariadb_free_rpl_event'}
    if missing := calls - present:
        raise ValueError(f'Missing replication exports: {sorted(missing)}')
    return {'referenced': sorted(calls), 'unmapped': sorted(present - calls)}


def dynamic_exports(exports, windows):
    # mariadb_dyncol.h is separate from the main mysql.h inventory.
    source = (MYSQL / 'native/mysql_dynamic.inc').read_text(encoding='utf-8')
    expected = set(re.findall(r'\b(mariadb_dyncol_\w+)\s*\(', source)) if windows else set()
    # The SDK implements init as a memset macro, with no dynamic symbol.
    expected.discard('mariadb_dyncol_init')
    present = {name for name in exports if name.startswith('mariadb_dyncol_')}
    if expected != present:
        raise ValueError(f'Unexpected dynamic column API: {sorted(present ^ expected)}')
    return {'supported': windows, 'exports': sorted(present)}


PLUGIN_KINDS = {
    'MYSQL_CLIENT_AUTHENTICATION_PLUGIN', 'MARIADB_CLIENT_REMOTEIO_PLUGIN',
    'MARIADB_CLIENT_PVIO_PLUGIN', 'MARIADB_CLIENT_TRACE_PLUGIN',
    'MARIADB_CLIENT_CONNECTION_PLUGIN', 'MARIADB_CLIENT_COMPRESSION_PLUGIN',
}


def plugin_constants(header, constants):
    # The Debian development package omits private dependencies of client_plugin.h.
    # Match its numeric definitions directly on both platforms.
    found = {}
    for name in sorted(PLUGIN_KINDS):
        values = re.findall(r'^[ \t]*#define[ \t]+' + name + r'[ \t]+(\d+)[ \t]*(?:/\*.*?\*/)?[ \t]*$', header, re.M)
        if len(values) != 1 or constants.get(name) != values[0]:
            raise ValueError(f'Unexpected client plugin constant {name}')
        found[name] = int(values[0])
    return found


def check(sdk, includes, compiler, target, catalog):
    """Use the SDK's own typedefs and calling convention. No server connection is required."""
    source = '\n'.join(p.read_text(encoding='utf-8') for p in sorted((MYSQL / 'src').glob('*.xl')))
    bridge = '\n'.join((MYSQL / 'native' / file).read_text(encoding='utf-8')
                       for file in ('mysql_binding.c', 'mysql_statement.inc', 'mysql_bulk.inc', 'mysql_results.inc',
                                    'mysql_async.inc', 'mysql_async_statement.inc', 'mysql_charset.inc',
                                    'mysql_local_input.inc', 'mysql_attributes.inc', 'mysql_plugins.inc',
                                    'mysql_plugin_table.inc'))
    options = [value for path in includes for value in ('-I', str(path))]
    if target:
        options.append(f'--target={target}')
    subprocess.run([sys.executable, Path(__file__).with_name('catalog_extlib_header.py'),
                    '--sdk-root', sdk, '--header', 'mysql.h', '--public-root', '.',
                    '--compiler', compiler, *options, '--output', catalog], check=True)
    declarations = json.loads(catalog.read_text(encoding='utf-8'))['declarations']
    functions = {d['name']: d['type'] for d in declarations if d['kind'] == 'FunctionDecl'}
    enums = {d['name'].split('::')[-1] for d in declarations if d['kind'] == 'EnumConstantDecl'}
    direct = set(re.findall(r'extern "(mysql_\w+)"', source))
    lines = ['#include <mysql.h>', '_Static_assert(sizeof(void *) == 8, "requires x64");']
    # Match the generated @header checks under each target ABI. An int64_t
    # return is not interchangeable with long long on all x64 targets.
    tls_open = ('void *(*)(const char *, unsigned int, const char *, const char *, const char *, '
                'const char *, unsigned int, void *, const char *, const char *, const char *, '
                'const char *, const char *)')
    bridge_signatures = {
        'xl_mysql_plugin_register': 'void *(*)(const char *, int, const char *)',
        'xl_mysql_plugin_open': 'void *(*)(const char *, int, const char *, int, const char *)',
        'xl_mysql_plugin_close': 'void (*)(void *)',
        'xl_mysql_plugin_status': 'int (*)(void *)',
        'xl_mysql_plugin_number': 'unsigned int (*)(void *, int)',
        'xl_mysql_plugin_text': 'const char *(*)(void *, int)',
        'xl_mysql_local_file_policy': 'int (*)(void *, int)',
        'xl_mysql_local_chunk': 'int (*)(void *, const char *, size_t)',
        'xl_mysql_load_local_stream': ('void *(*)(void *, const char *, size_t, const char *, '
                                       'int (*)(void *, void *, int), void *)'),
        'xl_mysql_replica_new': 'void *(*)(void)',
        'xl_mysql_replica_close': 'void (*)(void *)',
        'xl_mysql_replica_set': 'int (*)(void *, const char *, unsigned, unsigned, unsigned, int)',
        'xl_mysql_replica_get': 'int (*)(void *, unsigned long *, unsigned *, unsigned *, unsigned *)',
        'xl_mysql_replica_name': 'const char *(*)(void *)',
        'xl_mysql_replica_errno': 'unsigned (*)(void *)',
        'xl_mysql_replica_error': 'const char *(*)(void *)',
        'xl_mysql_replica_ready': 'int (*)(void *)',
        'xl_mysql_replica_start': 'int (*)(void *, const char *, unsigned, unsigned, unsigned, void **)',
        'xl_mysql_replica_filter': 'void *(*)(const char *, const char *)',
        'xl_mysql_replica_clear': 'void (*)(void *)',
        'xl_mysql_replica_dispose': 'void (*)(void *)',
        'xl_mysql_replica_read': ('int (*)(void *, void *, unsigned *, unsigned *, unsigned *, '
                                  'unsigned *, unsigned *, unsigned *, uint64_t *)'),
        'xl_mysql_replica_image': 'int (*)(void *, unsigned *, uint64_t *)',
        'xl_mysql_replica_value': ('int (*)(void *, unsigned, unsigned *, uint64_t *, int64_t *, '
                                   'double *, void **, size_t *)'),
        'xl_mysql_replica_next': ('int (*)(void *, unsigned *, unsigned *, unsigned *, unsigned *, '
                                  'unsigned *, unsigned *, uint64_t *)'),
        'xl_mysql_binlog_header': ('int (*)(const char *, size_t, size_t, unsigned *, unsigned *, '
                                   'unsigned *, unsigned *, unsigned *, uint64_t *)'),
        'xl_mysql_binlog_verify': 'int (*)(const char *, size_t, size_t, int, unsigned *)',
        'xl_mysql_open_tls': tls_open,
        'xl_mysql_async_open_tls': tls_open,
        'xl_mysql_change_user': 'int (*)(void *, const char *, const char *, const char *)',
        'xl_mysql_async_change_user': 'int (*)(void *, const char *, const char *, const char *)',
        'xl_mysql_reconnect': 'int (*)(void *)',
        'xl_mysql_async_timeout_seconds': 'int64_t (*)(void *)',
        'xl_mysql_field_length': ('int (*)(const char *, size_t, size_t, int, size_t *, '
                                  'uint64_t *, unsigned long *, void **)'),
        'xl_mysql_thread_enter': 'int (*)(void)',
        'xl_mysql_thread_leave': 'void (*)(void)',
        'xl_mysql_thread_depth': 'int (*)(void)',
        'xl_mysql_driver_info': 'int (*)(int *, int *, unsigned long *, unsigned long *)',
        'xl_mysql_metrics': ('int (*)(void *, unsigned int *, unsigned long *, unsigned long *, '
                             'unsigned long *, size_t *, size_t *)'),
    }
    lines.append('#include "mysql_binding_abi.h"')
    for name, signature in bridge_signatures.items():
        if f'extern "{name}"' not in source:
            raise ValueError(f'Missing MySQL bridge binding for {name}')
        lines.append(f'_Static_assert(__builtin_types_compatible_p(__typeof__(&{name}), '
                     f'{signature}), "{name}");')
    checked = set()
    for name, params, result in DIRECT.findall(source):
        if name in checked or name not in functions:
            raise ValueError(f'Unexpected direct declaration for {name}')
        arguments = ', '.join(C_TYPES[param.strip().split()[0]] for param in params.split(',') if param)
        returns = C_TYPES[result]
        if result == 'string' and functions[name].startswith('char *'):
            returns = 'char *'
        signature = f'{returns} (STDCALL *)({arguments or "void"})'
        lines.append(f'_Static_assert(__builtin_types_compatible_p(__typeof__(&{name}), '
                     f'{signature}), "{name}");')
        checked.add(name)
    if not checked or checked != direct:
        raise ValueError(f'Unchecked direct MySQL calls: {sorted(direct - checked)}')

    constants = dict(re.findall(r'^export const int (\w+) = (\d+)$', source, re.M))
    if not constants or len(constants) != len(re.findall(r'^export const ', source, re.M)):
        raise ValueError('Missing, duplicate or unrecognized MySQL constants')
    unavailable = []
    if {name for name in constants if name.startswith('DYN_')} != DYNAMIC_TYPES.keys():
        raise ValueError('Unexpected dynamic column constants')
    lines.extend(['#ifdef _WIN32', '#include <ma_config.h>', 'typedef unsigned int uint;',
                  '#include <mariadb_dyncol.h>', '#endif'])
    lines.append('#include <mariadb_rpl.h>')
    for name, signature in REPLICATION_OPTIONS.items():
        lines.append(f'_Static_assert(__builtin_types_compatible_p(__typeof__(&{name}), '
                     f'{signature}), "{name}");')
    plugin_header = sdk / 'mysql/client_plugin.h'
    kinds = plugin_constants(plugin_header.read_text(encoding='utf-8'), constants)
    for name, value in constants.items():
        if name in kinds:
            continue
        if name in DYNAMIC_TYPES:
            lines.extend(['#ifdef _WIN32',
                          f'_Static_assert({DYNAMIC_TYPES[name]} == {value}, "{name}");', '#endif'])
            continue
        if name == 'MYSQL_TYPE_VECTOR' and name not in enums:
            unavailable.append(name)
            continue
        sdk_name = name.removeprefix('BINLOG_')
        lines.append(f'_Static_assert({sdk_name} == {value}, "{name}");')
    subprocess.run([compiler, '-std=c11', '-x', 'c', '-fsyntax-only', '-I', MYSQL / 'include',
                    '-I', sdk, *options, '-'],
                   input='\n'.join(lines) + '\n', text=True, check=True)

    calls = set(re.findall(r'\b((?:mysql|mariadb)_\w+)\s*\(', bridge))
    if 'mysql_library_init' in calls:
        calls.remove('mysql_library_init')
        calls.add('mysql_server_init')
    if not {'mysql_client_find_plugin', 'mysql_load_plugin', 'mysql_load_plugin_v',
            'mysql_client_register_plugin'} <= calls:
        raise ValueError('Missing a client plugin lookup, loader or registration call')
    unknown = calls - functions.keys()
    if unknown:
        raise ValueError(f'Unrecognized native calls: {sorted(unknown)}')
    return {
        'scope': 'mysql.h and included SDK headers. Native references include helpers, not a parity ratio.',
        'header_sha256': {name: hashlib.sha256((sdk / name).read_bytes()).hexdigest()
                          for name in ('mysql.h', 'mariadb_com.h', 'mariadb_stmt.h', 'mariadb_rpl.h')},
        'function_declarations': len(functions),
        'bridge_signatures_checked': bridge_signatures,
        'direct_signatures_checked': {name: functions[name] for name in sorted(checked)},
        'constants_checked': len(constants) - len(unavailable) - len(DYNAMIC_TYPES),
        'replication_signatures_checked': REPLICATION_OPTIONS,
        'client_plugin_constants': kinds,
        'client_plugin_header_sha256': hashlib.sha256(plugin_header.read_bytes()).hexdigest(),
        'dynamic_constants_windows_only': DYNAMIC_TYPES,
        'constants_absent_in_sdk': unavailable,
        'native_references': sorted(calls),
        'declarations_without_reference': sorted(functions.keys() - calls - checked),
    }


def exported_names(listing, windows):
    """Read the PE name table or default-version defined ELF symbols from GNU objdump."""
    if windows:
        marker = '[Ordinal/Name Pointer] Table'
        if 'file format pei-x86-64' not in listing or marker not in listing:
            raise ValueError('Expected the x86-64 PE export table')
        table = listing.split(marker, 1)[1].split('\n\n', 1)[0]
        names = set(re.findall(
            r'^\s*\[\s*\d+\]\s+(?:\+base\[\s*\d+\]\s+[0-9a-fA-F]+\s+)?(\w+)\s*$', table, re.M))
    else:
        if 'file format elf64-x86-64' not in listing:
            raise ValueError('Expected an x86-64 ELF dynamic symbol table')
        names = set()
        for line in listing.splitlines():
            fields = line.split()
            if (len(fields) in (6, 7) and fields[1] in ('g', 'w') and fields[2] in ('DF', 'DO')
                    and fields[3].startswith('.') and not fields[-2].startswith('(')):
                names.add(fields[-1])
    if not names:
        raise ValueError('No named Connector/C exports found')
    return names


def compare_exports(report, exports):
    referenced = set(report['native_references']) | set(report['direct_signatures_checked'])
    other = set(report['declarations_without_reference'])
    if referenced & other or len(referenced | other) != report['function_declarations']:
        raise ValueError('Header declaration inventory is inconsistent')
    missing = referenced - exports
    if missing:
        raise ValueError(f'Connector/C lacks referenced symbols: {sorted(missing)}')
    return {
        'referenced_and_exported': sorted(referenced),
        'exported_without_reference': sorted(exports & other),
        'declared_without_export': sorted(other - exports),
        # This includes data and functions declared by separate SDK headers.
        'other_named_exports': sorted(exports - other - referenced),
    }


def check_library(report, library, objdump, target):
    data = library.read_bytes()
    windows = data.startswith(b'MZ')
    if not windows and not data.startswith(b'\x7fELF'):
        raise ValueError('Expected a PE or ELF Connector/C library')
    if target and (('windows' in target or 'mingw' in target) != windows):
        raise ValueError('Connector/C does not match the header target')
    listing = subprocess.check_output([objdump, '-p' if windows else '-T', library.resolve()],
                                      text=True, errors='replace')
    exports = exported_names(listing, windows)
    result = compare_exports(report, exports)
    result['replication'] = replication_exports(exports)
    result['dynamic_columns'] = dynamic_exports(exports, windows)
    result.update(platform='win_x64' if windows else 'linux_x64',
                  sha256=hashlib.sha256(data).hexdigest())
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk-root', type=Path, required=True, help='Directory containing mysql.h')
    parser.add_argument('-I', dest='includes', type=Path, action='append', default=[])
    parser.add_argument('--compiler', default='clang')
    parser.add_argument('--target')
    parser.add_argument('--library', type=Path, help='Also compare the matching Connector/C runtime exports')
    parser.add_argument('--objdump', default='objdump')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='xl-mysql-audit-') as temp:
        report = check(args.sdk_root.resolve(strict=True), args.includes, args.compiler, args.target,
                       Path(temp) / 'catalog.json')
    if args.library:
        report['runtime_symbols'] = check_library(report, args.library, args.objdump, args.target)
    args.output.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(f"Checked {len(report['direct_signatures_checked'])} signatures and "
          f"{report['constants_checked']} constants in {args.sdk_root}")


if __name__ == '__main__':
    main()
