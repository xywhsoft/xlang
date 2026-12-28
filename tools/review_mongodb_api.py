"""Separate MongoDB C driver catalog evidence from work requiring semantic review."""
import argparse
import hashlib
import json
import re
from collections import defaultdict
from pathlib import Path


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


# The related calls below have different contracts. Never count them as imports
# of the requested names or infer that their error and ownership semantics match.
RELATED = {
    'mongoc_client_new': 'mongoc_client_new_from_uri_with_error',
    'mongoc_client_new_from_uri': 'mongoc_client_new_from_uri_with_error',
    'mongoc_client_pool_new': 'mongoc_client_pool_new_with_error',
    'mongoc_client_get_database_names': 'mongoc_client_get_database_names_with_opts',
    'mongoc_client_find_databases': 'mongoc_client_find_databases_with_opts',
    'bson_init': 'bson_new',
    'bson_append_array_begin': 'bson_append_array_builder_begin',
    'bson_reader_new_from_file': 'bson_reader_new_from_handle',
    'bson_reader_new_from_fd': 'bson_reader_new_from_handle',
    'bson_json_reader_new_from_fd': 'bson_json_reader_new',
}
ALIASES = {
    'mongoc_cursor_get_hint': 'mongoc_cursor_get_server_id',
    'mongoc_cursor_set_hint': 'mongoc_cursor_set_server_id',
}
STEPS = (
    ('vectorInlineEvidence', 'unresolvedAfterVectorCalls'),
    ('numericInlineEvidence', 'unresolvedAfterNumericCalls'),
    ('bconExtraction', 'unresolvedAfterExtraction'),
)


def group(name, header, imported, aliases, cse_enabled):
    leaf = Path(header).name
    if name in aliases:
        target = aliases[name]
        if ALIASES.get(name) != target or target not in imported:
            raise ValueError(f'Unverified alias target for {name}')
        return 'cursorAlias', target
    if name.endswith('_unsafe') and leaf in ('bson-iter.h', 'bson-oid.h'):
        target = 'bson_iter_utf8' if name == 'bson_iter_utf8_len_unsafe' else name[:-7]
        if target in imported:
            return 'checkedVariant', target
    if name in RELATED and RELATED[name] in imported:
        return 'relatedOperation', RELATED[name]
    if leaf == 'mongoc-client-side-encryption.h' or name in {
            'mongoc_client_enable_auto_encryption', 'mongoc_client_pool_enable_auto_encryption',
            'mongoc_client_get_crypt_shared_version'}:
        return ('clientSideEncryption' if cse_enabled else 'sdkOptionOff'), None
    if leaf == 'mongoc-oidc-callback.h' or name in {
            'mongoc_client_set_oidc_callback', 'mongoc_client_pool_set_oidc_callback'}:
        return 'oidcCallbacks', None
    if name.startswith('bcon_ensure_'):
        return 'bconTypeChecks', None
    if leaf == 'bson-bcon.h':
        return 'bconConstructionAndContext', None
    if leaf in ('mongoc-stream-tls.h', 'mongoc-ssl.h') or name in {
            'mongoc_stream_get_tls_stream', 'mongoc_client_set_ssl_opts', 'mongoc_client_pool_set_ssl_opts'}:
        return 'tlsStreamsAndOptions', None
    if leaf == 'mongoc-sleep.h' or name in {'mongoc_client_reset', 'mongoc_client_set_stream_initiator'}:
        return 'clientLifecycleAndHooks', None
    if leaf in ('memory.h', 'macros.h', 'bson-endian.h'):
        return 'memoryAssertionsAndEndian', None
    if leaf in ('bson-clock.h', 'error.h', 'bson-string.h', 'mongoc-optional.h', 'mongoc-rand.h'):
        return 'utilityFunctions', None
    if name in {'bson_reader_set_read_func', 'bson_reader_set_destroy_func'}:
        return 'readerCallbacks', None
    return 'unclassified', None


def review(catalog, api, cse_enabled):
    declarations = {}
    for entry in catalog['declarations']:
        if entry['kind'] != 'FunctionDecl':
            continue
        name = entry['name']
        if declarations.setdefault(name, entry['header']) != entry['header']:
            raise ValueError(f'Ambiguous catalog header for {name}')
    evidence = api['catalogEvidence']
    groups = [evidence[key] for key in ('directOnly', 'directAndNative', 'nativeOnly', 'unresolved')]
    if (evidence['names'] != len(declarations) or sum(map(len, groups)) != len(declarations)
            or set().union(*groups) != declarations.keys()):
        raise ValueError('Catalog evidence must partition all function names')
    if set(api['direct']) != set(groups[0] + groups[1]):
        raise ValueError('Direct declarations differ from catalog evidence')
    imported = set().union(*groups[:3])
    pending = set(evidence['unresolved'])
    inline = {}
    steps = STEPS
    if 'xl_bson_reader_file_status' in api['bridge'] or 'readerErrorEvidence' in api:
        reader = api.get('readerErrorEvidence', {})
        if set(reader.get('paths', {})) != {'bson_error_clear', 'bson_error_reset'}:
            raise ValueError('Missing reader error helper paths')
        if set(reader.get('imports', [])) != {'bson_set_error', 'bson_strerror_r'} or not imported.issuperset(reader['imports']):
            raise ValueError('Invalid reader error imports')
        steps += (('readerErrorEvidence', 'unresolvedAfterReaderErrors'),)
    for step, remainder in steps:
        paths = api[step]['paths']
        for name, path in paths.items():
            if name not in pending or len(path) < 2 or path[0] not in api['bridge'] or path[-1] != name:
                raise ValueError(f'Invalid inline path for {name}')
        pending.difference_update(paths)
        if sorted(pending) != api[step][remainder]:
            raise ValueError(f'Invalid remaining names after {step}')
        inline.update(paths)
    aliases = api['cursorLegacyAliases']
    if not aliases.keys() <= pending:
        raise ValueError('Cursor aliases overlap the ABI or inline evidence')
    tasks = defaultdict(list)
    related = {}
    for name in sorted(pending):
        category, target = group(name, declarations[name], imported, aliases, cse_enabled)
        tasks[category].append(name)
        if target:
            related[name] = target
    return {
        'catalogNames': len(declarations), 'directOrNative': len(imported),
        'inlinePaths': len(inline), 'reviewNames': len(pending),
        'counts': {key: len(value) for key, value in sorted(tasks.items())},
        'reviewGroups': dict(sorted(tasks.items())), 'relatedCalls': related,
        'clientSideEncryptionConfigured': cse_enabled,
    }


def run(catalog_file, api_file, sdk, package_root):
    api = json.loads(api_file.read_bytes())
    catalog = json.loads(catalog_file.read_bytes())
    if sha(catalog_file) != api['sdk_catalog_sha256']:
        raise ValueError('Catalog does not match API evidence')
    for leaf in ('bson-2.5.10/bson/bson.h', 'mongoc-2.5.10/mongoc/mongoc.h'):
        if sha(sdk / leaf) != catalog['headers'][leaf]:
            raise ValueError(f'Mismatched SDK header {leaf}')
    package = package_root / 'mongodb'
    manifest = package / 'xlang.package.json'
    meta = json.loads(manifest.read_bytes())
    if (meta['name'] != 'mongodb' or meta['native']['platform'] != api['platform']
            or meta['native']['loadName'] not in api['native_sha256']):
        raise ValueError('Manifest and API evidence differ')
    for name, digest in api['native_sha256'].items():
        if Path(name).name != name or sha(package / 'native' / name) != digest:
            raise ValueError('Driver binaries differ from API evidence')
    config = sdk / 'mongoc-2.5.10/mongoc/mongoc-config.h'
    values = re.findall(r'^#define MONGOC_ENABLE_CLIENT_SIDE_ENCRYPTION[ \t]+([01])[ \t]*$',
                        config.read_text(encoding='utf-8'), re.M)
    if len(values) != 1:
        raise ValueError('Missing or ambiguous client-side encryption build setting')
    result = review(catalog, api, values[0] == '1')
    result.update(schema='xlang-mongodb-catalog-review-v1', platform=api['platform'], version=meta['version'],
                  apiSha256=sha(api_file), catalogSha256=sha(catalog_file), configSha256=sha(config),
                  manifestSha256=sha(manifest), toolSha256=sha(Path(__file__)),
                  scope='Name classification only. Related calls, configuration flags and aliases '
                        'do not establish equivalent behavior, actual exports or completed acceptance.')
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ('catalog', 'api', 'sdk-root', 'package-root'):
        parser.add_argument('--' + option, type=Path, required=True)
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    report = run(args.catalog, args.api, args.sdk_root, args.package_root)
    if args.receipt:
        args.receipt.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    print(report['catalogNames'], 'functions,', report['reviewNames'], 'for review')
    print(report['counts'])
