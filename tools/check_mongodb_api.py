"""Check MongoDB C and xlang signatures, BSON values and staged exports on x64."""
import argparse
from collections import deque
import ctypes
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BINDING = ROOT / 'lib/bindings/mongodb'
DECL = re.compile(r'^extern "(\w+)" (.*?)func \w+\(([^)]*)\)(?: as (.+))?$', re.M)
TYPES = {'c_int': 'int', 'c_uint': 'unsigned int', 'int64': 'int64_t', 'c_double': 'double',
         'uint64': 'uint64_t', 'c_float': 'float',
         'string': 'const char*', 'bool': 'bool', 'point': 'void*', 'Buffer': 'char*', '_Bson': 'bson_t*',
         '_ArrayNative': 'bson_array_builder_t*', '_Iter': 'bson_iter_t*', 'bytes': 'xbytesview', '_BsonRead': 'XlBsonRead', '_GridWrite': 'XlGridWrite',
         '_BsonVisitor': 'XlBsonVisitor', '_TransactionBody': 'XlTransactionBody',
         '_OidcDispatch': 'XlOidcDispatch', '_StreamDispatch': 'XlStreamDispatch', '': 'void'}


OIDC_IMPORTS = {'mongoc_client_set_oidc_callback', 'mongoc_client_pool_set_oidc_callback'}
OIDC_IMPORTS.update('mongoc_oidc_callback_' + suffix for suffix in (
    'new', 'new_with_user_data', 'destroy', 'get_fn', 'get_user_data', 'set_user_data',
    'params_get_user_data', 'params_get_version', 'params_get_timeout', 'params_get_username',
    'params_cancel_with_timeout'))
OIDC_IMPORTS.update('mongoc_oidc_credential_' + suffix for suffix in (
    'new', 'new_with_expires_in', 'destroy', 'get_access_token', 'get_expires_in'))
OIDC_BRIDGE = {'xl_mongo_client_oidc', 'xl_mongo_pool_oidc'}
OIDC_BRIDGE.update('xl_mongo_oidc_' + suffix for suffix in (
    'credential', 'close', 'token', 'lifetime', 'version', 'deadline', 'username', 'remaining', 'supply', 'busy'))


def oidc_evidence(checked, native):
    missing = (OIDC_BRIDGE - set(checked)) | (OIDC_IMPORTS - set(native))
    if missing:
        raise ValueError(f'Incomplete MongoDB OIDC support: {sorted(missing)}')
    return sorted(OIDC_IMPORTS)


def signature(attributes, inputs, result):
    params = [TYPES[x.split()[0].rstrip('?')] for x in inputs.split(',') if x]
    if 'XlOidcDispatch' in params and (params != ['void*', 'XlOidcDispatch'] or
            '@c_sync_callback(1,-1,-1,"first","mongodb_binding_abi.h")' not in attributes or result != 'c_int'):
        raise ValueError('Invalid MongoDB OIDC callback ABI')
    if 'XlStreamDispatch' in params and (params != ['void*', 'XlStreamDispatch'] or
            '@c_sync_callback(1,-1,-1,"first","mongodb_binding_abi.h")' not in attributes or result != 'c_int'):
        raise ValueError('Invalid MongoDB stream callback ABI')
    view_indices = {int(i) for i in re.findall(r'@c_bytes_view\((\d+)\)', attributes)}
    if view_indices != {i for i, value in enumerate(params) if value == 'xbytesview'}:
        raise ValueError(f'BSON byte view annotation mismatch for {inputs}')
    if (result == 'bytes') != ('@c_result("bytes_view")' in attributes):
        raise ValueError(f'BSON byte result annotation mismatch for {result}')
    if '@c_sync_callback(1,-1,-1,"first","mongodb_binding_abi.h")' in attributes:
        assert params in (['bson_t*', 'XlBsonVisitor'], ['void*', 'XlBsonRead'], ['void*', 'XlStreamDispatch'],
                          ['void*', 'XlOidcDispatch'])
        params.append('void*')
    if '@c_sync_callback(2,-1,0,"first","mongodb_binding_abi.h")' in attributes:
        assert params in (['void*', 'void*', 'XlBsonRead'], ['void*', 'void*', 'XlTransactionBody'])
        params.append('void*')
    if '@c_sync_callback(5,-1,-1,"first","mongodb_binding_abi.h")' in attributes:
        assert params == ['bson_t*', 'bson_array_builder_t*', 'const char*', 'unsigned int',
                          'unsigned int', 'XlBsonVisitor']
        params.append('void*')
    if '@c_sync_callback(3,-1,-1,"first","mongodb_binding_abi.h")' in attributes:
        assert params == ['bson_t*', 'bson_array_builder_t*', 'const char*', 'XlBsonVisitor']
        params.append('void*')
    if '@c_sync_callback(4,-1,-1,"first","mongodb_binding_abi.h")' in attributes:
        assert params in (['void*', 'void*', 'const char*', 'const char*', 'XlBsonRead'],
                          ['bson_t*', 'bson_array_builder_t*', 'const char*', 'bool', 'XlBsonVisitor'])
        params.append('void*')
    if '@c_sync_callback(2,-1,-1,"first","mongodb_binding_abi.h")' in attributes:
        if params in (['void*', 'void*', 'XlGridWrite'], ['void*', 'unsigned int', 'XlGridWrite']):
            assert '@c_callback_span(2,0,"const uint8_t*","int")' in attributes
        else:
            assert params == ['void*', 'void*', 'XlBsonRead']
        params.append('void*')
    for index in re.findall(r'@c_const\((\d+)\)', attributes):
        params[int(index)] = 'const ' + params[int(index)]
    for index in re.findall(r'@c_span\((\d+),"const char\*","size_t"\)', attributes):
        params.insert(int(index) + 1, 'size_t')
    if 'char*' in params:
        spans = re.findall(r'@c_span\((\d+),"char\*","size_t"\)', attributes)
        if params.count('char*') != 1 or spans != [str(params.index('char*'))]:
            raise ValueError('Expected one writable character buffer')
        params.insert(params.index('char*') + 1, 'size_t')
        if result == '(c_int,point,c_uint,c_uint)':
            outputs = ','.join(str(i) for i in range(len(params), len(params) + 3))
            if f'@c_outputs(-1,{outputs})' not in attributes:
                raise ValueError('Invalid reader diagnostic outputs')
            params.extend(['void**', 'unsigned int*', 'unsigned int*'])
            result = 'c_int'
        elif (result != 'c_int' or '@c_outputs' in attributes or
              params[:-2] not in (['const char*'], ['const char*', 'int', 'const char*', 'int64_t', 'double'])
              or params[-2:] != ['char*', 'size_t']):
            raise ValueError('Invalid BSON string buffer arguments')
    if result == '(c_int,point)' and params[:1] == ['const bson_t*']:
        if params != ['const bson_t*', 'int64_t'] or '@c_outputs(-1,2)' not in attributes:
            raise ValueError('Invalid BSON field index output')
        params.append('void**')
        result = 'c_int'
    if result == '(c_int,point)' and params[:1] == ['xbytesview']:
        if params != ['xbytesview', 'bool'] or '@c_outputs(-1,2)' not in attributes:
            raise ValueError('Invalid packed ObjectId result')
        params.append('void**')
        result = 'c_int'
    if result == '(c_int,point)' and params[:2] == ['void*', 'void*']:
        if (params != ['void*', 'void*', 'bool', 'const char*', 'const char*', 'const char*'] or
                '@c_outputs(-1,6)' not in attributes):
            raise ValueError('Invalid TLS client or pool output')
        params.append('void**')
        result = 'c_int'
    if result == '(c_int,point)':
        if (params not in (['const char*', 'int'], ['const char*', 'int', 'const char*', 'int64_t', 'double'])
                or f'@c_outputs(-1,{len(params)})' not in attributes):
            raise ValueError('Invalid owned BSON string output')
        params.append('void**')
        result = 'c_int'
    if result == '(c_int,c_uint,c_uint,point)' and len(params) in (2, 3):
        outputs = ','.join(str(i) for i in range(len(params), len(params) + 3))
        assert f'@c_outputs(-1,{outputs})' in attributes
        params.extend(['unsigned int*', 'unsigned int*', 'void**'])
        result = 'c_int'
    if '@c_outputs(-1,2,3,4,5)' in attributes and result == '(c_int,c_uint,c_uint,c_uint,point)':
        params.extend(['unsigned int*', 'unsigned int*', 'unsigned int*', 'void**'])
        result = 'c_int'
    if '@c_outputs(-1,1)' in attributes and result == '(c_int,int64)':
        params.append('int64_t*')
        result = 'c_int'
    if result == '(c_int,point,int64,int64)':
        if '@c_outputs(-1,2,3,4)' not in attributes or params != ['const char*', 'int']:
            raise ValueError('Invalid BSON archive reader outputs')
        params.extend(['void**', 'int64_t*', 'int64_t*'])
        result = 'c_int'
    if '@c_outputs(-1,2,3)' in attributes and result == '(c_int,int64,int64)':
        params.extend(['int64_t*', 'int64_t*'])
        result = 'c_int'
    if '@c_outputs(2,3)' in attributes and result == '(int64,int64)':
        params.extend(['int64_t*', 'int64_t*'])
        result = ''
    if '@c_outputs(1,2)' in attributes and result == '(int64,c_int)':
        params.extend(['int64_t*', 'int*'])
        result = ''
    if '@c_outputs(1,2)' in attributes and result == '(c_uint,c_uint)':
        params.extend(['unsigned int*', 'unsigned int*'])
        result = ''
    if '@c_outputs(1,2)' in attributes and result == '(point,c_uint)':
        params.extend(['void**', 'unsigned int*'])
        result = ''
    if '@c_outputs(1,2,3)' in attributes and result == '(point,c_uint,c_uint)':
        params.extend(['void**', 'unsigned int*', 'unsigned int*'])
        result = ''
    if '@c_outputs(-1,1,2)' in attributes and result == '(c_int,point,c_uint)':
        params.extend(['void**', 'unsigned int*'])
        result = 'c_int'
    if '@c_outputs(-1,1,2)' in attributes and result == '(c_int,c_uint,c_uint)':
        params.extend(['unsigned int*', 'unsigned int*'])
        result = 'c_int'
    if ('@c_outputs(-1,2,3,4,5,6,7,8)' in attributes
            and result == '(c_int,int64,int64,int64,int64,int64,int64,int64)'):
        params.extend(['int64_t*'] * 7)
        result = 'c_int'
    returns = 'xstrview' if '@c_result("text_view")' in attributes else TYPES[result.rstrip('?')]
    return f'{returns} (*)({", ".join(params) or "void"})'


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def catalog_evidence(declarations, direct, symbols):
    """Partition SDK names by ABI evidence. Inline calls need a separate source audit."""
    groups = {}
    for entry in declarations:
        if entry['kind'] == 'FunctionDecl':
            groups.setdefault(entry['header'], set()).add(entry['name'])
    names = set().union(*groups.values())
    if not direct <= names:
        raise ValueError(f'Undeclared BSON imports: {sorted(direct - names)}')
    # objdump -p on PE and nm --undefined-only on ELF. Only whole catalog
    # identifiers count. An adapter export such as xl_bson_visit is unrelated.
    text = symbols.decode('utf-8', 'replace')
    if 'The Import Tables' in text:
        text = text.split('The Import Tables', 1)[1].split('The Export Tables', 1)[0]
        imported = set()
        driver = False
        for line in text.splitlines():
            if 'DLL Name:' in line:
                driver = line.split('DLL Name:', 1)[1].strip().lower() in ('libmongoc2.dll', 'libbson2.dll')
            elif driver:
                match = re.match(r'^\s*[0-9a-fA-F]+\s+(?:<none>\s+)?[0-9a-fA-F]+\s+([A-Za-z_]\w*)\s*$', line)
                if match:
                    imported.add(match[1])
    else:
        imported = set(re.findall(r'^\s*[Uw]\s+([A-Za-z_]\w*)(?:@\S+)?[ \t]*$', text, re.M))
    linked = names & imported
    if not linked:
        raise ValueError('No driver imports found in the SDK header catalog')
    unresolved = names - (direct | linked)
    return {
        'scope': 'Public header catalog, including helpers. Signature or import evidence only. '
                 'Unresolved names may be inline, macro-backed, deprecated or unavailable.',
        'names': len(names),
        'directOnly': sorted(direct - linked),
        'directAndNative': sorted(direct & linked),
        'nativeOnly': sorted(linked - direct),
        'unresolved': sorted(unresolved),
        'byHeader': {
            header: {'declared': len(items), 'direct': len(items & direct),
                     'nativeOnly': len((items & linked) - direct),
                     'unresolved': len(items & unresolved)}
            for header, items in sorted(groups.items())
        },
    }


def vector_inline_paths(graph, symbols, roots, targets):
    """Require an emitted local symbol and a GCC call path from a checked xlang entry."""
    # The final dump has already discarded the edges. The earlier, initial
    # graph still contains unreachable definitions from included headers.
    section = graph.partition('Optimized Symbol table:')[2].partition('Final Symbol table:')[0]
    if not section:
        raise ValueError('Missing optimized GCC call graph')
    local, exported = set(), set()
    for kind, name in re.findall(r'^[0-9a-fA-F]+[ \t]+([Tt])[ \t]+(\w+)[ \t]*$', symbols, re.M):
        (local if kind == 't' else exported).add(name)
    functions = local | exported
    edges = {}
    caller = None
    for line in section.splitlines():
        if line and not line[0].isspace():
            match = re.match(r'^(\w+)/\d+\s+\(', line)
            caller = match[1] if match and match[1] in functions else None
        elif caller and line.startswith('  Calls:'):
            edges[caller] = set(re.findall(r'(?:^|\s)(\w+)/\d+\b', line[8:])) & functions

    queue = deque(sorted(exported & roots))
    paths = {entry: [entry] for entry in queue}
    while queue:
        caller = queue.popleft()
        for callee in sorted(edges.get(caller, ())):
            if callee not in paths:
                paths[callee] = paths[caller] + [callee]
                queue.append(callee)
    return {name: paths[name] for name in sorted(local & targets & paths.keys())}


# These header routines have internal linkage. Bind each to its own
# width-specific bridge instead of inferring coverage from the symbol list.
ENDIAN_READERS = {
    '__bson_uint16_swap_slow': 'xl_bson_read_u16',
    '__bson_uint32_swap_slow': 'xl_bson_read_u32',
    '__bson_uint64_swap_slow': 'xl_bson_read_u64',
    '__bson_float_swap_slow': 'xl_bson_read_f32',
    '__bson_double_swap_slow': 'xl_bson_read_f64',
}


# The list constructor and lookup both compare fully initialized IDs.
# A checked scalar import alone does not prove a path from the list API.
ID_LIST_READERS = {
    'bson_oid_init_from_string_unsafe': {'xl_bson_ids_new'},
    'bson_oid_compare_unsafe': {'xl_bson_ids_new', 'xl_bson_ids_lower_bound'},
    'bson_oid_equal_unsafe': {'xl_bson_ids_find'},
    'bson_oid_copy_unsafe': {'xl_bson_ids_at'},
    'bson_oid_get_time_t_unsafe': {'xl_bson_ids_time'},
    'bson_oid_hash_unsafe': {'xl_bson_ids_hash'},
}


def verify_id_list(paths):
    for helper, roots in ID_LIST_READERS.items():
        if paths.get(helper) not in ([root, helper] for root in roots):
            raise ValueError(f'Invalid ObjectId list path to {helper}')


# Only the type reader goes through the common iterator positioning guard.
INDEX_READERS = {
    'type': {'kind', 'key', 'integer', 'double', 'bool', 'date', 'parts', 'utf8_size', 'text', 'oid', 'decimal'},
    'key': {'key'},
    'int32': {'integer'},
    'int64': {'date', 'integer', 'parts'},
    'double': {'double'},
    'bool': {'bool'},
    'utf8_len': {'utf8_size'},
    'utf8': {'text'},
    'code': {'text'},
    'oid': {'oid'},
    'decimal128': {'decimal'},
    'time_t': {'parts'},
    'timeval': {'parts'},
}


def verify_index_readers(paths):
    for name, entries in INDEX_READERS.items():
        helper = f'bson_iter_{name}_unsafe'
        tail = ['index_seek', helper] if name == 'type' else [helper]
        if paths.get(helper) not in ([f'xl_bson_index_{entry}', *tail] for entry in entries):
            raise ValueError(f'Invalid field index path to {helper}')


def verify_endian_readers(paths):
    for helper, reader in ENDIAN_READERS.items():
        if paths.get(helper) != [reader, helper]:
            raise ValueError(f'Invalid BSON endian path from {reader} to {helper}')


def inline_call_paths(flags, source, checked, targets):
    # Recompile the actual adapter in isolation to retain the header helpers.
    # None of these local symbols is counted as a DLL or shared object import.
    with tempfile.TemporaryDirectory(prefix='bson-calls-') as directory:
        obj = Path(directory) / 'adapter.o'
        dump = Path(directory) / 'calls.txt'
        subprocess.run([*flags, '-O0', '-fno-inline', f'-fdump-ipa-cgraph={dump}',
                        '-c', source, '-o', obj], env=dict(os.environ, LC_ALL='C'), check=True)
        symbols = subprocess.check_output(['nm', '--defined-only', obj], text=True)
        graph = dump.read_text(encoding='utf-8', errors='replace')
    return vector_inline_paths(graph, symbols, checked, targets)


def vector_inline_evidence(flags, checked, catalog, abi):
    source = BINDING / 'native/mongodb_vector.c'
    targets = {item['name'] for item in catalog['declarations']
               if item['kind'] == 'FunctionDecl' and item['header'] == 'bson-2.5.10/bson/bson-vector.h'}
    pending = set(abi['unresolved'])
    paths = inline_call_paths(flags, source, checked, targets & pending)
    if not paths:
        raise ValueError('No emitted BSON vector helpers reachable from checked entries')
    return {
        'scope': 'Static call paths in a separate unoptimized build of mongodb_vector.c. '
                 'These are neither imports of the packaged library nor proof of runtime behavior.',
        'sourceSha256': sha(source),
        'compilerVersion': subprocess.check_output(['gcc', '-dumpfullversion'], text=True).strip(),
        'paths': paths,
        'unresolvedAfterVectorCalls': sorted(pending - paths.keys()),
    }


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
                  '#include "mongodb_bson.c"', '#include "mongodb_gridfs.c"', '#include "mongodb_bulk.c"',
                  '#include "mongodb_policy.c"', '#include "mongodb_stream.c"', '#include "mongodb_monitor.c"',
                  '#include "mongodb_namespace.c"', '#include "mongodb_modify.c"',
                  '_Static_assert(sizeof(void *) == 8, "x64 only");']
    if 'src/socket.xl' in metadata['artifact']['xlSources']:
        assertions.append('#include "mongodb_socket.c"')
    if 'src/socket_stream.xl' in metadata['artifact']['xlSources']:
        assertions.append('#include "mongodb_net_stream.c"')
    vectors = 'src/vector.xl' in metadata['artifact']['xlSources']
    if vectors:
        assertions.append('#include "mongodb_vector.c"')
        vector_constants = dict(re.findall(r'^export const c_uint (BSON_(?:SUBTYPE_VECTOR|ERROR_VECTOR|VECTOR_\w+)) = (\d+)$', source, re.M))
        if len(vector_constants) != 7:
            raise ValueError('Incomplete BSON vector subtype, header or error constants')
        for key, value in vector_constants.items():
            assertions.append(f'_Static_assert({key} == {value}, "{key}");')
    if 'src/classic_log.xl' in metadata['artifact']['xlSources']:
        classic = dict(re.findall(r'^export const c_int CLASSIC_(\w+) = (\d+)$', source, re.M))
        levels = sdk / 'mongoc-2.5.10/mongoc/mongoc-log.h'
        names_in_header = set(re.findall(r'^\s+MONGOC_LOG_LEVEL_(\w+)\s*,', levels.read_text(encoding='utf-8'), re.M))
        if len(classic) != 7 or set(classic) != names_in_header:
            raise ValueError('Classic log levels differ from the driver')
        for key, value in classic.items():
            assertions.append(f'_Static_assert(MONGOC_LOG_LEVEL_{key} == {value}, "{key}");')
    if 'src/structured_log.xl' in metadata['artifact']['xlSources']:
        header = sdk / 'mongoc-2.5.10/mongoc/mongoc-structured-log.h'
        log_constants = dict(re.findall(r'^export const c_int (LOG_(?:COMPONENT|LEVEL)_\w+) = (\d+)$', source, re.M))
        expected_constants = dict(re.findall(r'MONGOC_STRUCTURED_(LOG_(?:COMPONENT|LEVEL)_\w+)\s*=\s*(\d+)',
                                             header.read_text(encoding='utf-8')))
        if len(log_constants) != 13 or log_constants != expected_constants:
            raise ValueError('Structured log levels or component IDs differ from the driver')
        for key, value in log_constants.items():
            assertions.append(f'_Static_assert(MONGOC_STRUCTURED_{key} == {value}, "{key}");')
    # Compile a second time without the SDK. Its transitive declarations
    # must not hide a missing prototype in the header shipped to xlang.
    standalone = ['#include "mongodb_binding_abi.h"']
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
        assertion = f'_Static_assert(__builtin_types_compatible_p(__typeof__(&{name}), {expected}), "{name}");'
        assertions.append(assertion)
        if '@header("mongodb_binding_abi.h")' in attributes:
            standalone.append(assertion)
    if not checked or checked != set(re.findall(r'^extern "(\w+)" .*?func ', source, re.M)):
        raise ValueError('Incomplete native signature inventory')
    policies = dict(re.findall(r'^export const int (MONGOC_\w+) = (-?\d+)$', source, re.M))
    if 'src/policy.xl' in metadata['artifact']['xlSources']:
        modify_flags = {k for k in policies if k.startswith('MONGOC_FIND_AND_MODIFY_')}
        if 'src/modify.xl' in metadata['artifact']['xlSources'] and len(modify_flags) != 4:
            raise ValueError('Incomplete findAndModify flags')
        write_flags = {k for k in policies if k.startswith(('MONGOC_INSERT_', 'MONGOC_UPDATE_', 'MONGOC_REMOVE_'))}
        if 'xl_mongo_insert_flags' in checked:
            required_flags = {f'MONGOC_{op}_{suffix}' for op, suffixes in (
                ('INSERT', ('NONE', 'CONTINUE_ON_ERROR', 'NO_VALIDATE')),
                ('UPDATE', ('NONE', 'UPSERT', 'MULTI_UPDATE', 'NO_VALIDATE')),
                ('REMOVE', ('NONE', 'SINGLE_REMOVE'))) for suffix in suffixes}
            if write_flags != required_flags:
                raise ValueError('Incomplete MongoDB write flags')
        states = {k for k in policies if k.startswith('MONGOC_TRANSACTION_')}
        if 'src/session.xl' in metadata['artifact']['xlSources'] and states != {
                'MONGOC_TRANSACTION_' + state for state in ('NONE', 'STARTING', 'IN_PROGRESS', 'COMMITTED', 'ABORTED')}:
            raise ValueError('Incomplete MongoDB transaction states')
        if len(policies) - len(modify_flags) - len(write_flags) - len(states) != 11:
            raise ValueError('Incomplete MongoDB policy constants')
        for name, value in policies.items():
            assertions.append(f'_Static_assert({name} == ({value}), "{name}");')
    values = dict(re.findall(r'^export const c_uint (BSON_TYPE_\w+) = (\d+)$', source, re.M))
    context_flags = {}
    if 'xl_bson_id_generate' in checked:
        context_flags = dict(re.findall(r'^export const c_uint (BSON_CONTEXT_\w+) = (\d+)$', source, re.M))
        expected = {item['name'].split('::')[-1] for item in catalog['declarations']
                    if item['kind'] == 'EnumConstantDecl' and item['name'].split('::')[-1].startswith('BSON_CONTEXT_')}
        if len(context_flags) != 5 or set(context_flags) != expected:
            raise ValueError('Incomplete ObjectId context constants')
        for key, value in context_flags.items():
            assertions.append(f'_Static_assert({key} == ({value}), "{key}");')
    validation = {}
    if 'xl_bson_validate_bytes' in checked:
        validation = dict(re.findall(
            r'^export const (?:c_uint|int) (BSON_(?:VALIDATE_\w+|JSON_MODE_\w+|MAX_LEN_UNLIMITED)) = (-?\d+)$',
            source, re.M))
        expected = {item['name'].split('::')[-1] for item in catalog['declarations']
                    if item['kind'] == 'EnumConstantDecl' and
                    item['name'].split('::')[-1].startswith(('BSON_VALIDATE_', 'BSON_JSON_MODE_'))}
        if set(validation) != expected | {'BSON_MAX_LEN_UNLIMITED'} or len(validation) != 11:
            raise ValueError('Missing BSON validation flags or JSON modes')
        for key, value in validation.items():
            assertions.append(f'_Static_assert({key} == ({value}), "{key}");')
    if not values or constants != set(values):
        raise ValueError(f'BSON type mismatch: {sorted(constants ^ set(values))}')
    for key, value in values.items():
        assertions.append(f'_Static_assert({key} == {value}, "{key}");')
    cmd = ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', BINDING / 'native',
           '-isystem', sdk / 'bson-2.5.10', '-isystem', sdk / 'mongoc-2.5.10',
           '-isystem', args.runtime_include]
    if os.name == 'nt':
        cmd.insert(1, '-DXL_SERVICE_BUILD_DLL')
    subprocess.run([*cmd, '-fsyntax-only', '-x', 'c', '-'], input='\n'.join(assertions) + '\n', text=True, check=True)
    subprocess.run(['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-fsyntax-only',
                    '-I', package / 'include', '-isystem', args.runtime_include, '-x', 'c', '-'],
                   input='\n'.join(standalone) + '\n', text=True, check=True)
    report = dict(standaloneHeaderSignatures=len(standalone) - 1, platform=metadata['native']['platform'], sdk_catalog_sha256=sha(args.catalog),
                  catalog_function_names=len(names), direct=sorted(direct), bridge=sorted(checked - direct),
                  validationAndJsonConstants=validation,
                  bson_type_constants=len(values), checked_signatures=len(checked),
                  native_sha256={p.name: sha(p) for p in sorted(native.iterdir())})
    sources = metadata['artifact']['xlSources']
    if vectors or 'src/bulk.xl' in sources or 'src/policy.xl' in sources or 'xl_bson_overwrite_binary' in checked:
        # Cross-check the catalog with the actual DLL/ELF imports, including
        # the setters expanded by the model option macros in the bridge.
        command = ['objdump', '-p'] if os.name == 'nt' else ['nm', '-D', '--undefined-only']
        symbols = subprocess.check_output([*command, native / metadata['native']['loadName']])
        driver = set(re.findall(r'\bmongoc_\w+', symbols.decode('utf-8', 'replace')))
        report['catalogEvidence'] = catalog_evidence(catalog['declarations'], direct, symbols)
    if 'src/object_id.xl' in sources:
        expected = set()
        for family in ('oid', 'context'):
            header = sdk / f'bson-2.5.10/bson/bson-{family}.h'
            expected.update(re.findall(r'BSON_EXPORT\([^)]+\)\s+(bson_(?:oid|context)_\w+)\(', header.read_text(encoding='utf-8')))
        actual = set(re.findall(r'\bbson_(?:oid|context)_\w+', symbols.decode('utf-8', 'replace')))
        if len(expected) != 13 or not expected <= names or actual != expected:
            raise ValueError(f'ObjectId function mismatch: {sorted(actual ^ expected)}')
        report['objectIdImports'] = sorted(actual)
        report['contextFlags'] = context_flags
    if 'src/array_builder.xl' in sources:
        expected = {'bson_array_builder_new', 'bson_array_builder_destroy', 'bson_array_builder_build'}
        expected.update('bson_array_builder_append_' + key for key in (
            'int32', 'int64', 'double', 'bool', 'utf8', 'binary', 'date_time', 'timestamp', 'now_utc',
            'null', 'undefined', 'minkey', 'maxkey', 'regex', 'code', 'code_with_scope', 'symbol',
            'decimal128', 'oid', 'dbpointer', 'document', 'array', 'iter'))
        linked = set(re.findall(r'\bbson_array_builder_\w+', symbols.decode('utf-8', 'replace')))
        missing = expected - ((direct | linked) & names)
        if missing:
            raise ValueError(f'Missing BSON array builder imports: {sorted(missing)}')
        report['typedArrayImports'] = sorted(expected)
    if 'xl_mongo_error_has_label' in checked:
        if 'mongoc_error_has_label' not in names & driver:
            raise ValueError('Missing driver error label lookup')
        report['errorLabelImport'] = 'mongoc_error_has_label'
    if 'src/socket.xl' in sources:
        header = sdk / 'mongoc-2.5.10/mongoc/mongoc-socket.h'
        expected = set(re.findall(r'\b(mongoc_socket_\w+)\(', header.read_text(encoding='utf-8')))
        imports = {name for name in driver if name.startswith('mongoc_socket_')}
        if len(expected) != 17 or not expected <= names or expected != imports:
            raise ValueError(f'Unexpected socket SDK inventory: {sorted(expected ^ imports)}')
        report['socketImports'] = sorted(imports)
    if 'src/socket_stream.xl' in sources:
        expected = {'mongoc_stream_' + suffix for suffix in (
            'socket_new socket_get_socket buffered_new get_base_stream readv writev flush close destroy '
            'poll setsockopt check_closed timed_out should_retry').split()}
        if not expected <= names & driver:
            raise ValueError(f'Missing socket stream imports: {sorted(expected - (names & driver))}')
        report['socketStreamImports'] = sorted(expected)
    if 'xl_mongo_file_open' in checked:
        files = {'mongoc_stream_' + suffix for suffix in (
            'file_new file_new_for_path file_get_fd get_base_stream readv writev flush close failed destroy').split()}
        if not files <= (names & driver):
            raise ValueError(f'Missing MongoDB file stream imports: {sorted(files - (names & driver))}')
        if os.name == 'nt':
            # The UTF-16 path adapter transfers a CRT file descriptor.
            vendor = subprocess.check_output([*command, native / 'libmongoc2.dll'])
            for pe in (symbols, vendor):
                deps = set(re.findall(rb'dll name:\s+(\S+)', pe.lower()))
                if b'msvcrt.dll' not in deps or any(b'ucrt' in dep or b'api-ms-win-crt' in dep for dep in deps):
                    raise ValueError('MongoDB file streams require the matched msvcrt builds')
        report['fileStreamImports'] = sorted(files)
    if 'xl_bson_write_binary' in checked:
        writers = {'bson_append_binary_uninit', 'bson_array_builder_append_binary_uninit'}
        imported = set(re.findall(r'\bbson_\w+', symbols.decode('utf-8', 'replace')))
        if not writers <= (names & imported) or 'xl_bson_binary_chunk' not in checked:
            raise ValueError('Missing BSON binary writer implementation')
        report['binaryWriterImports'] = sorted(writers)
    if 'xl_bson_write_child' in checked:
        nested = {'bson_append_document_begin', 'bson_append_document_end',
                  'bson_append_array_builder_begin', 'bson_append_array_builder_end',
                  'bson_array_builder_append_document_begin', 'bson_array_builder_append_document_end',
                  'bson_array_builder_append_array_builder_begin', 'bson_array_builder_append_array_builder_end',
                  'bson_array_builder_append_value'}
        imported = set(re.findall(r'\bbson_\w+', symbols.decode('utf-8', 'replace')))
        if not nested <= (names & imported):
            raise ValueError(f'Missing nested BSON writer imports: {sorted(nested - (names & imported))}')
        report['nestedWriterImports'] = sorted(nested)
    if 'xl_bson_copy_excluding' in checked:
        copies = {'bson_copy', 'bson_sized_new', 'bson_copy_to_excluding_noinit',
                  'bson_copy_to_excluding_noinit_va', 'bson_iter_init_from_data',
                  'bson_iter_init_find_w_len', 'bson_append_iter'}
        imported = set(re.findall(r'\bbson_\w+', symbols.decode('utf-8', 'replace')))
        if not copies <= (names & imported):
            raise ValueError(f'Missing BSON copy imports: {sorted(copies - (names & imported))}')
        report['copyImports'] = sorted(copies)
    if 'xl_bson_format_into' in checked:
        string_calls = {'bson_strcasecmp', 'bson_strncpy', 'bson_strnlen', 'bson_strndup',
                        'bson_snprintf', 'bson_vsnprintf', 'bson_strdupv_printf'}
        imported = set(re.findall(r'\bbson_\w+', symbols.decode('utf-8', 'replace')))
        if not string_calls <= (names & imported):
            raise ValueError(f'Missing BSON string imports: {sorted(string_calls - (names & imported))}')
        report['stringImports'] = sorted(string_calls)
    if 'xl_bson_utf8_at' in checked:
        utf8 = {'bson_utf8_' + suffix for suffix in
                ('validate', 'escape_for_json', 'get_char', 'next_char', 'from_unichar')}
        imported = set(re.findall(r'\bbson_utf8_\w+', symbols.decode('utf-8', 'replace')))
        if not utf8 <= (names & imported):
            raise ValueError(f'Missing BSON UTF-8 imports: {sorted(utf8 - (names & imported))}')
        report['utf8Imports'] = sorted(utf8)
    if 'xl_bson_append_time' in checked:
        dates = {f'bson_{prefix}append_{suffix}' for prefix in ('', 'array_builder_')
                 for suffix in ('time_t', 'timeval', 'now_utc')}
        dates.update(('bson_iter_time_t', 'bson_iter_timeval'))
        imported = set(re.findall(r'\bbson_\w+', symbols.decode('utf-8', 'replace')))
        missing = dates - ((direct | imported) & names)
        if missing:
            raise ValueError(f'Missing BSON time imports: {sorted(missing)}')
        report['dateTimeImports'] = sorted(dates)
    if 'xl_bson_visit' in checked:
        if 'bson_iter_visit_all' not in names or not re.search(rb'\bbson_iter_visit_all\b', symbols):
            raise ValueError('Missing BSON visitor in the catalog or the native bridge')
        report['visitorImport'] = 'bson_iter_visit_all'
    if 'xl_bson_as_int64' in checked:
        conversions = {'bson_compare', 'bson_iter_as_bool', 'bson_iter_as_double', 'bson_iter_as_int64',
                       'bson_iter_binary_equal', 'bson_iter_binary_subtype'}
        imports = set(re.findall(r'\bbson_\w+', symbols.decode('utf-8', 'replace')))
        missing = conversions - ((direct | imports) & names)
        if missing:
            raise ValueError(f'Missing BSON conversion or comparison functions: {sorted(missing)}')
        report['fieldConversions'] = sorted(conversions)
    if 'xl_bson_overwrite_binary' in checked:
        header = sdk / 'bson-2.5.10/bson/bson-iter.h'
        edits = set(re.findall(r'\b(bson_iter_overwrite_\w+)\(', header.read_text(encoding='utf-8')))
        imports = set(re.findall(r'\bbson_iter_overwrite_\w+', symbols.decode('utf-8', 'replace')))
        if len(edits) != 9 or not edits <= (imports | direct) or not edits <= names:
            raise ValueError(f'Incomplete BSON overwrite coverage: {sorted(edits - imports - direct)}')
        report['overwriteFunctions'] = sorted(edits)
    if vectors:
        # Separate the SDK's inline accessors from shared library exports.
        vector_header = sdk / 'bson-2.5.10/bson/bson-vector.h'
        exported = set(re.findall(r'BSON_EXPORT\([^)]+\)\s+(bson_\w+)\(', vector_header.read_text(encoding='utf-8')))
        exported.update({'bson_append_array_from_vector', 'bson_array_builder_append_array_from_vector'})
        actual = set(re.findall(r'\bbson_\w*vector\w*', symbols.decode('utf-8', 'replace')))
        if len(exported) != 27 or exported != actual or not exported <= names:
            raise ValueError(f'BSON vector import mismatch: {sorted((exported ^ actual) | (exported - names))}')
        report.update(vectorImports=sorted(actual), vectorConstants=vector_constants, vectorHeaderSha256=sha(vector_header))
        report['vectorInlineEvidence'] = vector_inline_evidence(cmd, checked - direct, catalog, report['catalogEvidence'])
    if 'src/numbers.xl' in sources:
        required = {'bson_ascii_strtoll', 'bson_isspace'}
        imported = set(re.findall(r'\bbson_\w+', symbols.decode('utf-8', 'replace')))
        if not required <= (names & imported):
            raise ValueError('Missing BSON numeric imports')
        numeric_source = BINDING / 'native/mongodb_bson.c'
        pending = set(report['vectorInlineEvidence']['unresolvedAfterVectorCalls'])
        targets = {'bson_oid_parse_hex_char', 'bson_next_power_of_two', 'bson_is_power_of_two'}
        roots = {'xl_bson_oid_digit', 'xl_bson_buffer_capacity', 'xl_bson_capacity_exact'}
        binary_readers = set(ENDIAN_READERS.values())
        if binary_readers & checked:
            if not binary_readers <= checked - direct:
                raise ValueError('Incomplete BSON binary view declarations')
            targets.update(ENDIAN_READERS)
            roots.update(binary_readers)
        id_readers = set().union(*ID_LIST_READERS.values())
        if id_readers & checked:
            if not id_readers <= checked - direct:
                raise ValueError('Incomplete ObjectId list declarations')
            targets.update(ID_LIST_READERS)
            roots.update(id_readers)
        indexed = 'src/field_index.xl' in sources
        if indexed:
            index_readers = {f'xl_bson_index_{name}' for name in INDEX_READERS['type']}
            if not index_readers <= checked - direct:
                raise ValueError('Incomplete BSON field index declarations')
            targets.update(f'bson_iter_{name}_unsafe' for name in INDEX_READERS)
            roots.update(index_readers)
        paths = inline_call_paths(cmd, numeric_source, roots & (checked - direct), targets & pending)
        if set(paths) != targets:
            raise ValueError(f'Missing inline BSON numeric paths: {sorted(targets - paths.keys())}')
        if binary_readers & checked:
            verify_endian_readers(paths)
        if id_readers & checked:
            verify_id_list(paths)
        if indexed:
            verify_index_readers(paths)
        report['numericImports'] = sorted(required)
        report['numericInlineEvidence'] = {
            'scope': 'Separate unoptimized build of mongodb_bson.c. Local calls are not DLL imports.',
            'sourceSha256': sha(numeric_source),
            'paths': paths,
            'unresolvedAfterNumericCalls': sorted(pending - paths.keys()),
        }
    if 'xl_bson_extract' in checked:
        required = {'bcon_extract', 'bson_bcone_magic'}
        projection = 'xl_bson_projection_new' in checked
        if projection:
            required.update({'bcon_append', 'bcon_append_ctx', 'bcon_append_ctx_init', 'bcon_append_ctx_va',
                             'bcon_extract_ctx', 'bcon_extract_ctx_init', 'bcon_extract_ctx_va',
                             'bcon_new', 'bson_bcon_magic'})
        evidence = report['catalogEvidence']
        if not required <= set(evidence['nativeOnly'] + evidence['directAndNative']):
            raise ValueError('Missing BSON BCON extraction imports')
        remaining = set(report['numericInlineEvidence']['unresolvedAfterNumericCalls'])
        helpers = {'bcon_ensure_bson_iter_ptr'}
        roots = {'xl_bson_extract'}
        if projection:
            helpers = {name for name in names if name.startswith('bcon_ensure_')}
            if len(helpers) != 24:
                raise ValueError('Unexpected BSON BCON type check inventory')
            roots.update(name for name in checked if name.startswith('xl_bson_projection_'))
        paths = inline_call_paths(cmd, numeric_source, roots, helpers & remaining)
        if helpers != paths.keys():
            raise ValueError(f'Missing BSON BCON type check paths: {sorted(helpers - paths.keys())}')
        report['bconExtraction'] = {
            'scope': 'Fixed BCON operations. Local helper paths from a separate non-inlined build.',
            'imports': sorted(required),
            'headerSha256': sha(sdk / 'bson-2.5.10/bson/bson-bcon.h'),
            'paths': paths,
            'unresolvedAfterExtraction': sorted(remaining - paths.keys()),
        }
        if projection:
            context = {'bcon_extract_va'}
            report['bconExtraction'].update(
                projectionSha256=sha(BINDING / 'native/mongodb_projection.inc'),
                unusedContextExports=sorted(key for key in context if hasattr(bson, key)),
                unavailableContextDeclarations=sorted(key for key in context if not hasattr(bson, key)))
    if 'test/reader_open.xl' in metadata['coverage']['tests']:
        roots = {'xl_bson_reader_file_status', 'xl_json_reader_file_status', 'xl_json_reader_reset'}
        if not roots <= (checked - direct):
            raise ValueError('Missing BSON and JSON file diagnostic adapters')
        evidence = report['catalogEvidence']
        required = {'bson_set_error', 'bson_strerror_r'}
        if not required <= set(evidence['nativeOnly'] + evidence['directAndNative']):
            raise ValueError('Missing BSON file diagnostic imports')
        remaining = set(report['bconExtraction']['unresolvedAfterExtraction'])
        helpers = {'bson_error_clear', 'bson_error_reset'}
        stream_source = BINDING / 'native/mongodb_stream.c'
        paths = inline_call_paths(cmd, stream_source, roots, helpers & remaining)
        if helpers != paths.keys():
            raise ValueError(f'Missing BSON reader error helpers: {sorted(helpers - paths.keys())}')
        report['readerErrorEvidence'] = {
            'paths': paths, 'imports': sorted(required),
            'sourceSha256': sha(stream_source), 'headerSha256': sha(sdk / 'bson-2.5.10/bson/error.h'),
            'unresolvedAfterReaderErrors': sorted(remaining - paths.keys()),
        }
    if 'xl_bson_storage_append' in checked:
        required = {'bson_new_from_buffer', 'bson_concat', 'bson_reinit', 'bson_get_data', 'bson_destroy'}
        evidence = report['catalogEvidence']
        missing = required - set(evidence['nativeOnly'] + evidence['directAndNative'])
        if missing:
            raise ValueError(f'Missing BSON storage imports {sorted(missing)}')
        report['storageImports'] = sorted(required)
    if 'xl_bson_batch_append' in checked:
        required = {'bson_steal', 'bson_copy_to', 'bson_malloc0', 'bson_array_alloc',
                    'bson_aligned_alloc', 'mongoc_collection_insert_many', 'mongoc_collection_count_documents'}
        evidence = report['catalogEvidence']
        missing = required - set(evidence['nativeOnly'] + evidence['directAndNative'])
        if missing:
            raise ValueError(f'Missing native BSON batch imports {sorted(missing)}')
        report['batchImports'] = sorted(required)
    if 'xl_bson_append_fields' in checked:
        required = {'bson_init', 'bson_concat', 'bson_destroy'}
        evidence = report['catalogEvidence']
        missing = required - set(evidence['nativeOnly'] + evidence['directAndNative'])
        if missing:
            raise ValueError(f'Missing staged field imports {sorted(missing)}')
        report['stagedFieldImports'] = sorted(required)
    if 'xl_bson_write_indexed' in checked:
        required = {'bson_append_array_unsafe_begin', 'bson_append_array_end', 'bson_array_builder_append_iter'}
        if not required <= (names & imported):
            raise ValueError('Missing indexed array imports')
        report['indexedArrayImports'] = sorted(required)
    if 'xl_bson_replace_json' in checked:
        required = {'bson_copy_to', 'bson_init_from_json', 'bson_reserve_buffer', 'bson_validate_with_error'}
        if not required <= (names & imported):
            raise ValueError('Missing BSON replacement imports')
        report['replacementImports'] = sorted(required)
    if 'src/grid_store.xl' in sources:
        def grid_files(key):
            return ((key.startswith('mongoc_gridfs_') and not key.startswith('mongoc_gridfs_bucket_'))
                    or key in {'mongoc_stream_gridfs_new', 'mongoc_client_get_gridfs'})

        expected = {key for key in names if grid_files(key)}
        linked = {key for key in driver if grid_files(key)}
        if len(expected) != 38 or linked != expected:
            raise ValueError(f'GridFS file import mismatch: {sorted(expected ^ linked)}')
        report['gridStoreImports'] = sorted(linked)
    if 'xl_grid_upload_id' in checked:
        expected = {key for key in names if key.startswith('mongoc_gridfs_bucket_')}
        linked = {key for key in driver if key.startswith('mongoc_gridfs_bucket_')}
        pending = {'mongoc_gridfs_bucket_' + suffix for suffix in (
            'upload_from_stream', 'upload_from_stream_with_id', 'download_to_stream')}
        if 'xl_grid_upload_from' in checked:
            assert 'xl_grid_download_to' in checked
            pending = set()
        if len(expected) != 12 or expected - pending != linked:
            raise ValueError(f'GridFS bucket import mismatch: {sorted((expected - pending) ^ linked)}')
        report.update(gridfsBucketImports=sorted(linked), gridfsBucketNotImported=sorted(expected - linked))
    if 'src/bulk.xl' in sources:
        imports = {key for key in driver if key.startswith(('mongoc_bulkwrite', 'mongoc_client_bulkwrite'))}
        expected = {key for key in names if key.startswith(('mongoc_bulkwrite', 'mongoc_client_bulkwrite'))}
        if len(expected) != 68 or imports != expected:
            raise ValueError(f'Bulk write inventory difference: {sorted(expected ^ imports)}')
        report['clientBulkWriteImports'] = sorted(imports)
    if 'src/policy.xl' in metadata['artifact']['xlSources']:
        groups = ('mongoc_read_prefs_', 'mongoc_read_concern_', 'mongoc_write_concern_',
                  'mongoc_server_description_')
        expected = {key for key in names if key.startswith(groups)}
        policy_calls = {f'mongoc_client_{operation}_{item}' for operation in ('get', 'set')
                        for item in ('read_prefs', 'read_concern', 'write_concern')}
        policy_calls.update(('mongoc_client_select_server', 'mongoc_client_get_server_description',
                             'mongoc_client_get_server_descriptions', 'mongoc_server_descriptions_destroy_all'))
        if len(expected) != 49 or not policy_calls <= names:
            raise ValueError('Unexpected MongoDB policy SDK inventory')
        missing = (policy_calls | expected) - driver
        if missing:
            raise ValueError(f'Missing policy/server imports: {sorted(missing)}')
        report.update(policyAndServerImports=sorted(policy_calls | expected), policyConstants=policies)
    if 'src/session.xl' in sources:
        group = ('mongoc_client_session_', 'mongoc_transaction_opts_', 'mongoc_session_opts_')
        expected = {key for key in names if key.startswith(group)}
        used = {key for key in driver if key.startswith(group)}
        pending = set() if 'xl_mongo_with_transaction' in checked else {'mongoc_client_session_with_transaction'}
        if len(expected) != 41 or expected - used != pending or used - expected:
            raise ValueError(f'Unexpected session API inventory: {sorted(expected ^ used)}')
        report.update(sessionImports=sorted(used), sessionNotImported=sorted(expected - used))
    if 'xl_mongo_uri_parse' in checked:
        header = sdk / 'mongoc-2.5.10/mongoc/mongoc-uri.h'
        contents = header.read_text(encoding='utf-8')
        expected = set(re.findall(r'\b(mongoc_uri_\w+)\(', contents))
        imports = {key for key in driver if key.startswith('mongoc_uri_')}
        if len(expected) != 51 or not expected <= names or imports != expected:
            raise ValueError(f'Unexpected URI SDK inventory: {sorted(expected ^ imports)}')
        option_names = dict(re.findall(r'^#define (MONGOC_URI_\w+) "([^"]+)"', contents, re.M))
        exposed = dict(re.findall(r'^export const string (MONGOC_URI_\w+) = "([^"]+)"', source, re.M))
        if len(option_names) != 50 or option_names != exposed:
            raise ValueError('MongoDB URI option constants do not match the pinned SDK')
        port = re.search(r'^#define MONGOC_DEFAULT_PORT (\d+)$', contents, re.M)
        if not port or f'export const c_uint MONGOC_DEFAULT_PORT = {port.group(1)}' not in source.splitlines():
            raise ValueError('MongoDB default port differs from SDK')
        report.update(uriImports=sorted(imports), uriOptions=option_names,
                      uriDefaultPort=int(port.group(1)), uriHeaderSha256=sha(header))
    if 'xl_mongo_append_handshake' in checked:
        symbol = 'mongoc_handshake_data_append'
        if symbol not in names or not re.search(rb'\bmongoc_handshake_data_append\b', symbols):
            raise ValueError('MongoDB global metadata must use the process handshake API')
        report['processHandshakeImport'] = symbol
    if 'test/driver_waits.xl' in metadata['coverage']['tests']:
        expected = {'mongoc_client_set_usleep_impl', 'mongoc_usleep_default_impl',
                    'bson_gettimeofday', 'bson_get_monotonic_time'}
        used = set(report['catalogEvidence']['nativeOnly']) | set(report['catalogEvidence']['directAndNative'])
        if not {'xl_mongo_watch_waits', 'xl_mongo_driver_waits'} <= set(checked) or not expected <= used:
            raise ValueError('Incomplete MongoDB driver wait imports')
        report['driverWaitImports'] = sorted(expected)
    if 'test/tls_clients.xl' in metadata['coverage']['tests']:
        methods = {'xl_mongo_uri_tls_open', 'xl_mongo_tls_files', 'xl_mongo_client_uses_tls'}
        imports = {'mongoc_client_set_ssl_opts', 'mongoc_client_pool_set_ssl_opts'}
        if not methods <= set(checked) or not imports <= set(report['catalogEvidence']['nativeOnly']):
            raise ValueError('Incomplete MongoDB TLS client settings')
        report['tlsClientImports'] = sorted(imports)
    if 'test/tls_handshake.xl' in metadata['coverage']['tests']:
        methods = {'xl_mongo_tls_' + word for word in 'open start advance wait message take close release'.split()}
        imports = {'mongoc_ssl_opt_get_default', 'mongoc_stream_get_tls_stream',
                   'mongoc_stream_tls_new_with_hostname', 'mongoc_stream_tls_handshake',
                   'mongoc_stream_tls_handshake_block'}
        if not methods <= set(checked) or not imports <= set(report['catalogEvidence']['nativeOnly']):
            raise ValueError('Incomplete MongoDB TLS stream adapter or missing SDK calls')
        report['tlsStreamImports'] = sorted(imports)
    if 'test/stream_initiator.xl' in metadata['coverage']['tests']:
        hooks = {'xl_mongo_with_initiator', 'xl_mongo_stream_host', 'xl_mongo_stream_timeout',
                 'xl_mongo_stream_take', 'xl_mongo_stream_scope', 'xl_mongo_stream_dialing'}
        if not hooks <= set(checked) or 'mongoc_client_set_stream_initiator' not in report['catalogEvidence']['nativeOnly']:
            raise ValueError('Incomplete MongoDB stream initiator bridge')
        report['streamInitiator'] = sorted(hooks)
    if 'src/oidc.xl' in sources or 'test/oidc.xl' in metadata['coverage']['tests']:
        report['oidcCallbackImports'] = oidc_evidence(checked, report['catalogEvidence']['nativeOnly'])
    if 'test/client_reset.xl' in metadata['coverage']['tests']:
        guards = {'xl_mongo_reset_after_fork', 'xl_mongo_bulk_current', 'xl_mongo_ready'}
        if not guards <= set(checked) or 'mongoc_client_reset' not in report['catalogEvidence']['nativeOnly']:
            raise ValueError('Missing MongoDB client reset or session lifetime checks')
        report['resetAfterFork'] = sorted(guards)
    if 'test/pool_wait.xl' in metadata['coverage']['tests']:
        required = {'mongoc_client_pool_' + name for name in ('pop', 'try_pop', 'push')}
        if not {'xl_mongo_pop', 'xl_mongo_pool_wait_ms'} <= set(checked) or not required <= set(report['catalogEvidence']['nativeOnly']):
            raise ValueError('Incomplete bounded pool checkout or return imports')
        report['poolCheckoutImports'] = sorted(required)
    if 'xl_mongo_set_socket_timeout' in checked:
        symbol = 'mongoc_client_set_sockettimeoutms'
        if symbol not in names or not re.search(rb'\bmongoc_client_set_sockettimeoutms\b', symbols):
            raise ValueError('MongoDB socket timeout override must call the pinned client API')
        report['clientSocketTimeoutImport'] = symbol
    if 'xl_mongo_server_api_new' in checked:
        required = {'mongoc_client_set_server_api', 'mongoc_client_pool_set_server_api',
                    'mongoc_optional_is_set', 'mongoc_optional_value'}
        families = {}
        linked = set(re.findall(r'\b(?:mongoc|bson)_\w+', symbols.decode('utf-8', 'replace')))
        headers = [('mongoc', 'server-api', 10), ('mongoc', 'version-functions', 5),
                   ('bson', 'version-functions', 5)]
        if 'test/api_defaults.xl' in metadata['coverage']['tests']:
            if 'xl_mongo_server_api_derive' not in checked:
                raise ValueError('Missing MongoDB stable API override adapter')
            headers.append(('mongoc', 'optional', 5))
        for lib, family, count in headers:
            header = sdk / f'{lib}-2.5.10/{lib}/{lib}-{family}.h'
            functions = set(re.findall(rf'\b({lib}_\w+)\(', header.read_text(encoding='utf-8')))
            if len(functions) != count:
                raise ValueError(f'Unexpected {header.name} inventory: {sorted(functions)}')
            families[header.name] = {'functions': sorted(functions), 'sha256': sha(header)}
            required.update(functions)
        if not required <= (linked & names):
            raise ValueError(f'Missing MongoDB stable API or version imports: {sorted(required - (linked & names))}')
        report.update(serverApiAndVersions=families, serverApiAndVersionImports=sorted(required))
    if 'xl_mongo_cursor_from_reply' in checked:
        header = sdk / 'mongoc-2.5.10/mongoc/mongoc-cursor.h'
        expected = set(re.findall(r'\b(mongoc_cursor_\w+)\(', header.read_text(encoding='utf-8')))
        aliases = {'mongoc_cursor_get_hint': 'mongoc_cursor_get_server_id',
                   'mongoc_cursor_set_hint': 'mongoc_cursor_set_server_id'}
        imports = {name for name in driver if name.startswith('mongoc_cursor_')}
        if len(expected) != 20 or not expected <= names or expected - aliases.keys() != imports:
            raise ValueError(f'Unexpected cursor SDK inventory: {sorted(expected ^ imports)}')
        library = ctypes.CDLL(str(next(native.glob('libmongoc2.*'))))
        exported = {name for name in expected if hasattr(library, name)}
        if not imports <= exported:
            raise ValueError(f'Unresolved cursor imports: {sorted(imports - exported)}')
        report.update(cursorImports=sorted(imports), cursorExports=sorted(exported),
                      cursorLegacyAliases=aliases, cursorHeaderSha256=sha(header))
    if 'test/cursor_target.xl' in metadata['coverage']['tests']:
        methods = {'xl_mongo_cursor_' + name for name in ('clone', 'server_id', 'set_server_id')}
        targets = {'mongoc_cursor_get_server_id', 'mongoc_cursor_set_server_id', 'mongoc_cursor_clone',
                   'bson_iter_init_find', 'bson_iter_int64'}
        linked = set(report['catalogEvidence']['nativeOnly']) | set(report['catalogEvidence']['directAndNative'])
        if not methods <= set(checked) or not targets <= linked:
            raise ValueError('Incomplete MongoDB cursor target imports')
        report['cursorTargetImports'] = sorted(targets)
    if 'src/classic_log.xl' in sources:
        expected = {key for key in names if key == 'mongoc_log' or key.startswith('mongoc_log_')}
        if len(expected) != 6 or not expected <= driver:
            raise ValueError(f'Check classic log imports: {sorted(expected - driver)}')
        report.update(classicLogImports=sorted(expected), classicLogLevels=classic, classicLogHeaderSha256=sha(levels))
    if 'src/structured_log.xl' in sources:
        expected = {key for key in names if key.startswith('mongoc_structured_log_')}
        actual = {key for key in driver if key.startswith('mongoc_structured_log_')}
        installers = {'mongoc_client_set_structured_log_opts', 'mongoc_client_pool_set_structured_log_opts'}
        if len(expected) != 18 or expected != actual or not installers <= (names & driver):
            raise ValueError(f'Structured log imports differ: {sorted(expected ^ actual)}, '
                             f'missing installers: {sorted(installers - (names & driver))}')
        report.update(structuredLogImports=sorted(actual | installers), structuredLogConstants=log_constants,
                      structuredLogHeaderSha256=sha(sdk / 'mongoc-2.5.10/mongoc/mongoc-structured-log.h'))
    if 'src/monitor.xl' in sources:
        expected = {key for key in names if key.startswith('mongoc_apm_')}
        imports = {key for key in driver if key.startswith('mongoc_apm_')}
        installers = {'mongoc_client_set_apm_callbacks', 'mongoc_client_pool_set_apm_callbacks'}
        if len(expected) != 79 or expected != imports or not installers <= (names & driver):
            raise ValueError(f'Monitoring imports differ: {sorted(expected ^ imports)}, '
                             f'missing installers: {sorted(installers - (names & driver))}')
        report['apmImports'] = sorted(imports | installers)
    if 'xl_mongo_monitor_with_policy' in checked:
        expected = {key for key in names if key.startswith('mongoc_topology_description_')}
        actual = {key for key in driver if key.startswith('mongoc_topology_description_')}
        if len(expected) != 6 or expected != actual:
            raise ValueError(f'Topology description imports differ: {sorted(expected ^ actual)}')
        report['topologyDescriptionImports'] = sorted(actual)
        report['topologyHeaderSha256'] = sha(sdk / 'mongoc-2.5.10/mongoc/mongoc-topology-description.h')
    if 'xl_mongo_driver_setup' in checked:
        required = {f'mongoc_{scope}_{method}' for scope in ('client', 'client_pool')
                    for method in ('set_error_api', 'set_appname', 'append_metadata')}
        if not required <= (names & driver):
            raise ValueError(f'Driver settings imports differ: {sorted(required - (names & driver))}')
        report['driverSettingsImports'] = sorted(required)
    if 'xl_mongo_client_watch' in checked:
        watches = {f'mongoc_{scope}_watch' for scope in ('client', 'database', 'collection')}
        required = watches | {name for name in names if name.startswith('mongoc_change_stream_')}
        if len(required) != 7 or not required <= (names & driver):
            raise ValueError(f'Change stream imports differ: {sorted(required - (names & driver))}')
        report['changeStreamImports'] = sorted(required)
    if 'xl_mongo_client_command' in checked:
        commands = {'mongoc_client_' + name for name in (
            'command_with_opts', 'read_command_with_opts', 'write_command_with_opts',
            'read_write_command_with_opts', 'command_simple', 'command_simple_with_server_id')}
        missing = commands - (driver & names)
        if missing:
            raise ValueError(f'Missing MongoDB client command imports: {sorted(missing)}')
        report['clientCommandImports'] = sorted(commands)
    if 'xl_mongo_database_names' in checked:
        client_catalog = {'mongoc_client_' + name for name in (
            'get_uri', 'get_default_database', 'get_database_names_with_opts',
            'find_databases_with_opts', 'get_handshake_description')}
        missing = client_catalog - (driver & names)
        if missing:
            raise ValueError(f'Missing MongoDB catalog and handshake imports: {sorted(missing)}')
        report['clientCatalogImports'] = sorted(client_catalog)
    if 'src/namespace.xl' in sources:
        groups = ('mongoc_database_', 'mongoc_collection_', 'mongoc_index_model_')
        expected = {key for key in names if key.startswith(groups)}
        imports = {key for key in driver if key.startswith(groups)}
        pending = {f'mongoc_database_{suffix}' for suffix in ('add_user', 'remove_user', 'remove_all_users')}
        if 'xl_mongo_add_user' in checked:
            if not {'xl_mongo_remove_user', 'xl_mongo_remove_all_users'} <= checked:
                raise ValueError('Incomplete MongoDB database user methods')
            pending.clear()
        pending.update(f'mongoc_collection_{suffix}' for suffix in
                       ('insert', 'update', 'remove', 'create_bulk_operation_with_opts'))
        if 'xl_mongo_insert_flags' in checked:
            for op in ('insert', 'update', 'remove'):
                if f'xl_mongo_{op}_flags' not in checked:
                    raise ValueError(f'Missing flag-based {op}')
                pending.remove(f'mongoc_collection_{op}')
            report['writeFlags'] = sorted(write_flags)
        if 'xl_collection_bulk_new' in checked:
            pending.remove('mongoc_collection_create_bulk_operation_with_opts')
            operations = {key for key in names if key.startswith('mongoc_bulk_operation_')}
            linked = {key for key in driver if key.startswith('mongoc_bulk_operation_')}
            if len(operations) != 31 or operations != linked:
                raise ValueError(f'Collection bulk imports differ: {sorted(operations ^ linked)}')
            report['collectionBulkImports'] = sorted(linked)
        if 'src/modify.xl' in sources:
            options = {key for key in names if key.startswith('mongoc_find_and_modify_opts_')}
            linked = {key for key in driver if key.startswith('mongoc_find_and_modify_opts_')}
            if len(options) != 16 or options != linked:
                raise ValueError(f'findAndModify option imports differ: {sorted(options ^ linked)}')
            report.update(findAndModifyImports=sorted(linked), findAndModifyFlags=sorted(modify_flags))
        else:
            pending.update(('mongoc_collection_find_and_modify', 'mongoc_collection_find_and_modify_with_opts'))
        if len(expected) != 69 or expected - pending != imports:
            raise ValueError(f'Namespace import mismatch: {sorted((expected - pending) ^ imports)}')
        report.update(namespaceImports=sorted(imports), namespaceNotImported=sorted(expected - imports))
    if 'src/streams.xl' in sources:
        required = {'bson_' + suffix for suffix in (
            'reader_new_from_data reader_new_from_handle reader_read reader_reset reader_tell reader_destroy '
            'writer_new writer_begin writer_end writer_rollback writer_get_length writer_destroy').split()}
        available = set(re.findall(r'\bbson_(?:reader|writer)_\w+', symbols.decode('utf-8', 'replace')))
        if not required <= (names & available):
            raise ValueError(f'BSON stream import mismatch: {sorted(required - (names & available))}')
        report['streamImports'] = sorted(required)
        if 'xl_bson_reader_switch' in checked:
            hooks = {'bson_reader_set_read_func', 'bson_reader_set_destroy_func'}
            if not hooks <= (names & available):
                raise ValueError('BSON reader switch must bind both native callback setters')
            report['readerCallbackImports'] = sorted(hooks)
        if 'xl_bson_reader_archive' in checked:
            constructor = 'bson_reader_new_from_file' if os.name == 'nt' else 'bson_reader_new_from_fd'
            if constructor not in names & available:
                raise ValueError('Missing preflighted BSON archive constructor')
            report['archiveReaderImport'] = constructor
        if 'xl_bson_reader_file' in checked:
            if not {'bson_reader_new_from_file', 'bson_reader_new_from_handle'} <= names:
                raise ValueError('Missing libbson file or stream constructor')
            report['boundedFileReader'] = {
                'binding': 'BsonReader.fromFile',
                'constructor': 'bson_reader_new_from_handle',
                'reason': 'Validate the record length before buffer growth and read UTF-8 paths on Windows.',
                'headerSha256': sha(sdk / 'bson-2.5.10/bson/bson-reader.h'),
            }
    if {'xl_bson_reader_fd', 'xl_json_reader_fd'} & checked:
        upstream = {'bson_reader_new_from_fd', 'bson_json_reader_new_from_fd'}
        if not {'xl_bson_reader_fd', 'xl_json_reader_fd'} <= checked or not upstream <= names:
            raise ValueError('Missing descriptor-based stream entry')
        required = {'bson_reader_new_from_handle',
                    'bson_json_reader_new' if os.name == 'nt' else 'bson_json_reader_new_from_fd'}
        if not required <= set(re.findall(r'\bbson_\w+', symbols.decode('utf-8', 'replace'))):
            raise ValueError('Missing bounded BSON or platform JSON constructor')
        report['descriptorReaderImports'] = sorted(required)
    if 'test/bson_owned_pipe.xl' in metadata['coverage']['tests']:
        transfer = {'xl_bson_reader_take_fd', 'xl_json_reader_take_fd'}
        if not transfer <= checked or 'descriptorReaderImports' not in report:
            raise ValueError('Missing BSON or JSON descriptor ownership route')
        report['descriptorTransfers'] = sorted(transfer)
    field_spans = {'xl_bson_fields_first_case', 'xl_bson_find_span', 'xl_bson_dup_utf8',
                   'xl_bson_decimal_span', 'xl_bson_regex_span'}
    if field_spans & checked:
        required = {'bson_iter_init_find_case', 'bson_iter_find_w_len', 'bson_iter_dup_utf8',
                    'bson_decimal128_from_string_w_len', 'bson_append_regex_w_len',
                    'bson_array_builder_append_regex_w_len'}
        if not field_spans <= checked or not required <= names:
            raise ValueError('Incomplete BSON field range API')
        if not required <= set(re.findall(r'\bbson_\w+', symbols.decode('utf-8', 'replace'))):
            raise ValueError('Missing explicit-length BSON field imports')
        report['fieldRangeImports'] = sorted(required)
    if 'xl_json_reader_next' in checked:
        required = {'bson_json_' + suffix for suffix in (
            'reader_new reader_new_from_file reader_read reader_destroy data_reader_new data_reader_ingest').split()}
        available = set(re.findall(r'\bbson_json_\w+', symbols.decode('utf-8', 'replace')))
        if not required <= (names & available):
            raise ValueError(f'JSON stream import mismatch: {sorted(required - (names & available))}')
        report['jsonStreamImports'] = sorted(required)
    if args.receipt:
        args.receipt.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(f'{len(checked)} signatures and exports, {len(direct)} direct, {len(values)} BSON types')


if __name__ == '__main__':
    main()
