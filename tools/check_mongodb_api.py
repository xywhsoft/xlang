"""Check MongoDB C and xlang signatures, BSON values and staged exports on x64."""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
BINDING = ROOT / 'lib/bindings/mongodb'
DECL = re.compile(r'^extern "(\w+)" (.*?)func \w+\(([^)]*)\)(?: as (.+))?$', re.M)
TYPES = {'c_int': 'int', 'c_uint': 'unsigned int', 'int64': 'int64_t', 'c_double': 'double',
         'string': 'const char*', 'bool': 'bool', 'point': 'void*', '_Bson': 'bson_t*',
         '_Iter': 'bson_iter_t*', 'bytes': 'xbytesview', '': 'void'}


def signature(attributes, inputs, result):
    params = [TYPES[x.split()[0].rstrip('?')] for x in inputs.split(',') if x]
    for index in re.findall(r'@c_const\((\d+)\)', attributes):
        params[int(index)] = 'const ' + params[int(index)]
    for index in re.findall(r'@c_span\((\d+),"const char\*","size_t"\)', attributes):
        params.insert(int(index) + 1, 'size_t')
    if '@c_outputs(1,2)' in attributes and result == '(c_uint,c_uint)':
        params.extend(['unsigned int*', 'unsigned int*'])
        result = ''
    returns = 'xstrview' if '@c_result("text_view")' in attributes else TYPES[result.rstrip('?')]
    return f'{returns} (*)({", ".join(params) or "void"})'


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk-root', type=Path, required=True, help='matching installed driver include directory')
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--runtime-include', type=Path, required=True)
    parser.add_argument('--catalog', type=Path, required=True, help='output from catalog_extlib_header.py')
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    package = args.package_root.resolve() / 'mongodb'
    metadata = json.loads((package / 'xlang.package.json').read_text(encoding='utf-8'))
    sdk = args.sdk_root.resolve()
    catalog = json.loads(args.catalog.read_text(encoding='utf-8'))
    for header in ('bson-2.5.10/bson/bson.h', 'mongoc-2.5.10/mongoc/mongoc.h'):
        if sha(sdk / header) != catalog['headers'][header]:
            raise ValueError(f'Catalog does not match {header}')
    names = {item['name'] for item in catalog['declarations'] if item['kind'] == 'FunctionDecl'}
    constants = {item['name'].split('::')[-1] for item in catalog['declarations']
                 if item['kind'] == 'EnumConstantDecl' and item['name'].split('::')[-1].startswith('BSON_TYPE_')}
    sources = [package / path for path in metadata['artifact']['xlSources']]
    source = '\n'.join(path.read_text(encoding='utf-8') for path in sources)
    for path in [*sources, package / 'include/mongodb_binding_abi.h']:
        if sha(path) != sha(BINDING / path.relative_to(package)):
            raise ValueError(f'Staged file differs from source: {path.name}')
    native = package / 'native'
    bridge = ctypes.CDLL(str(native / metadata['native']['loadName']))
    bson = ctypes.CDLL(str(next(native.glob('libbson2.*'))))
    assertions = ['#include "mongodb_binding.c"', '#include "mongodb_operations.c"',
                  '#include "mongodb_bson.c"', '#include "mongodb_gridfs.c"',
                  '_Static_assert(sizeof(void *) == 8, "x64 only");']
    checked = set()
    direct = set()
    for name, attributes, params, result in DECL.findall(source):
        if name in checked:
            raise ValueError(f'Duplicate declaration {name}')
        checked.add(name)
        library = bridge
        if name.startswith('bson_'):
            if name not in names:
                raise ValueError(f'Missing SDK declaration {name}')
            direct.add(name)
            library = bson
        if not hasattr(library, name):
            raise ValueError(f'Missing exported function {name}')
        expected = signature(attributes, params, result)
        assertions.append(f'_Static_assert(__builtin_types_compatible_p(__typeof__(&{name}), {expected}), "{name}");')
    if not checked or checked != set(re.findall(r'^extern "(\w+)" .*?func ', source, re.M)):
        raise ValueError('Incomplete native signature inventory')
    values = dict(re.findall(r'^export const c_uint (BSON_TYPE_\w+) = (\d+)$', source, re.M))
    if not values or constants != set(values):
        raise ValueError(f'BSON type mismatch: {sorted(constants ^ set(values))}')
    for key, value in values.items():
        assertions.append(f'_Static_assert({key} == {value}, "{key}");')
    cmd = ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-fsyntax-only', '-I', BINDING / 'native',
           '-isystem', sdk / 'bson-2.5.10', '-isystem', sdk / 'mongoc-2.5.10',
           '-isystem', args.runtime_include, '-x', 'c', '-']
    if os.name == 'nt':
        cmd.insert(1, '-DXL_SERVICE_BUILD_DLL')
    subprocess.run(cmd, input='\n'.join(assertions) + '\n', text=True, check=True)
    report = dict(platform=metadata['native']['platform'], sdk_catalog_sha256=sha(args.catalog),
                  catalog_function_names=len(names), direct=sorted(direct), bridge=sorted(checked - direct),
                  bson_type_constants=len(values), checked_signatures=len(checked),
                  native_sha256={p.name: sha(p) for p in sorted(native.iterdir())})
    if args.receipt:
        args.receipt.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(f'{len(checked)} signatures and exports, {len(direct)} direct, {len(values)} BSON types')


if __name__ == '__main__':
    main()
