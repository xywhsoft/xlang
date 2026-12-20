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


def check(sdk, includes, compiler, target, catalog):
    """Use the SDK's own typedefs and calling convention. No server connection is required."""
    source = '\n'.join(p.read_text(encoding='utf-8') for p in sorted((MYSQL / 'src').glob('*.xl')))
    bridge = '\n'.join((MYSQL / 'native' / file).read_text(encoding='utf-8')
                       for file in ('mysql_binding.c', 'mysql_statement.inc', 'mysql_bulk.inc', 'mysql_results.inc',
                                    'mysql_async.inc', 'mysql_async_statement.inc', 'mysql_charset.inc',
                                    'mysql_local_input.inc', 'mysql_attributes.inc'))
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
    for name, value in constants.items():
        if name == 'MYSQL_TYPE_VECTOR' and name not in enums:
            unavailable.append(name)
            continue
        lines.append(f'_Static_assert({name} == {value}, "{name}");')
    subprocess.run([compiler, '-std=c11', '-x', 'c', '-fsyntax-only', '-I', sdk, *options, '-'],
                   input='\n'.join(lines) + '\n', text=True, check=True)

    calls = set(re.findall(r'\b((?:mysql|mariadb)_\w+)\s*\(', bridge))
    if 'mysql_library_init' in calls:
        calls.remove('mysql_library_init')
        calls.add('mysql_server_init')
    unknown = calls - functions.keys()
    if unknown:
        raise ValueError(f'Unrecognized native calls: {sorted(unknown)}')
    return {
        'scope': 'mysql.h and included SDK headers. Native references include helpers, not a parity ratio.',
        'header_sha256': {name: hashlib.sha256((sdk / name).read_bytes()).hexdigest()
                          for name in ('mysql.h', 'mariadb_com.h', 'mariadb_stmt.h')},
        'function_declarations': len(functions),
        'direct_signatures_checked': {name: functions[name] for name in sorted(checked)},
        'constants_checked': len(constants) - len(unavailable),
        'constants_absent_in_sdk': unavailable,
        'native_references': sorted(calls),
        'declarations_without_reference': sorted(functions.keys() - calls - checked),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk-root', type=Path, required=True, help='Directory containing mysql.h')
    parser.add_argument('-I', dest='includes', type=Path, action='append', default=[])
    parser.add_argument('--compiler', default='clang')
    parser.add_argument('--target')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='xl-mysql-audit-') as temp:
        report = check(args.sdk_root.resolve(strict=True), args.includes, args.compiler, args.target,
                       Path(temp) / 'catalog.json')
    args.output.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(f"Checked {len(report['direct_signatures_checked'])} signatures and "
          f"{report['constants_checked']} constants in {args.sdk_root}")


if __name__ == '__main__':
    main()
