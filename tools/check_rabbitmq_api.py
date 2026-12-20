"""Check the pinned rabbitmq-c headers, binary imports and staged wire constants."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile

if __package__:
    from .rabbitmq_wire import FRAMING_SHA256, constant_checks, generate
else:
    from rabbitmq_wire import FRAMING_SHA256, constant_checks, generate


HEADERS = {
    'amqp.h': '9d7d5e4e1ccf465af609e56a3b870b7dba9c2eb2dfee43961a959fbf4cdb32af',
    'framing.h': FRAMING_SHA256,
    'ssl_socket.h': '5c929431fd9405da6af2116acd76bef0988c0970b1ca4aca5ca31403da135a93',
    'tcp_socket.h': '5bafd0abe56e175c52fafc27646a3ee9cc4df670cb9b51754cb1b31b493e9f09',
}
DATA = {'amqp_empty_array', 'amqp_empty_bytes', 'amqp_empty_table'}
SYMBOL = r'\b(?:amqp_\w+|(?:init|recycle|empty)_amqp_pool)\b'


# Each group identifies a public entry point and a related test. Native helpers
# such as the arena allocator are managed by this path, not exposed as pointers.
# A source reference alone never establishes runtime coverage of a C branch.
ROUTES = (
    ('Channel.ack', 'channels', 'basic_ack'),
    ('Consumer.cancel', 'consumers', 'basic_cancel'),
    ('Channel.consume', 'consumers', 'basic_consume maybe_release_buffers_on_channel'),
    ('Channel.get', 'properties', 'basic_get read_message destroy_message'),
    ('Channel.nack', 'channels', 'basic_nack'),
    ('Channel.publish', 'integration', 'basic_publish cstring_bytes'),
    ('Channel.qos', 'consumers', 'basic_qos'),
    ('Channel.recover', 'recover', 'basic_recover'),
    ('Channel.reject', 'channels', 'basic_reject'),
    ('Channel.close', 'channels', 'channel_close'),
    ('Channel.requestFlow', 'flow', 'channel_flow'),
    ('Connection.openChannel', 'channels', 'channel_open get_rpc_reply'),
    ('Channel.enablePublisherConfirms', 'publisher', 'confirm_select'),
    ('Connection.shutdown', 'uri', 'connection_close'),
    ('Connection.updateSecret', 'update_secret', 'connection_update_secret'),
    ('isHardError', 'wire', 'constant_is_hard_error'),
    ('constantName', 'wire', 'constant_name'),
    ('ProtocolConnection.readEnvelope', 'protocol_envelope', 'consume_message destroy_envelope'),
    ('Consumer.poll', 'consumers', 'frames_enqueued data_in_buffer'),
    ('decodeMethod', 'wire', 'decode_method'),
    ('decodeProperties', 'wire', 'decode_properties'),
    ('Field.decodeTable', 'fields', 'decode_table'),
    ('ConnectionUri.defaults', 'uri', 'default_connection_info'),
    ('encodeMethod', 'wire', 'encode_method'),
    ('encodeProperties', 'wire', 'encode_properties'),
    ('Field.encodeTable', 'table_reader', 'encode_table'),
    ('errorString', 'status', 'error_string error_string2'),
    ('Channel.bindExchange', 'topology', 'exchange_bind'),
    ('Channel.declareExchange', 'topology', 'exchange_declare'),
    ('Channel.deleteExchange', 'topology', 'exchange_delete'),
    ('Channel.unbindExchange', 'topology', 'exchange_unbind'),
    ('Connection.channelMax', 'channels', 'get_channel_max'),
    ('Connection.info', 'connect_options', 'get_client_properties get_server_properties get_frame_max get_heartbeat'),
    ('Connection.timeouts', 'uri', 'get_handshake_timeout get_rpc_timeout'),
    ('ProtocolConnection.socketDescriptor', 'protocol_delivery', 'get_socket socket_get_sockfd'),
    ('Connection.socketDescriptor', 'uri', 'get_sockfd'),
    ('FrameDecoder.feed', 'frames', 'handle_input release_buffers release_buffers_ok'),
    ('initializeTls', 'tls_controls', 'initialize_ssl_library'),
    ('ProtocolConnection.login', 'handshake', 'login'),
    ('connectWithOptions', 'connect_options', 'login_with_properties pool_alloc table_entry_cmp'),
    ('methodHasContent', 'wire', 'method_has_content'),
    ('methodName', 'wire', 'method_name'),
    ('connect', 'integration', 'new_connection destroy_connection tcp_socket_new'),
    ('ProtocolConnection', 'handshake', 'open_socket'),
    ('parseUri', 'uri', 'parse_url'),
    ('ProtocolConnection.waitConfirm', 'protocol_delivery', 'publisher_confirm_wait'),
    ('Channel.bindQueue', 'topology', 'queue_bind'),
    ('Channel.declareQueue', 'topology', 'queue_declare maybe_release_buffers'),
    ('Channel.deleteQueue', 'topology', 'queue_delete'),
    ('Channel.purgeQueue', 'topology', 'queue_purge'),
    ('Channel.unbindQueue', 'topology', 'queue_unbind'),
    ('ProtocolConnection.sendBody', 'protocol_delivery', 'send_frame'),
    ('ProtocolConnection.sendProtocolHeader', 'handshake', 'send_header'),
    ('Channel.recoverAsync', 'recover', 'send_method'),
    ('connectWithOptions', 'connect_options', 'set_handshake_timeout socket_open socket_open_noblock'),
    ('setTlsAutoInit', 'tls_controls', 'set_initialize_ssl_library'),
    ('Connection.setRpcTimeout', 'uri', 'set_rpc_timeout'),
    ('ProtocolConnection.fromTcp', 'tcp_ownership', 'set_sockfd tcp_socket_set_sockfd'),
    ('selectTlsEngine', 'tls_controls', 'set_ssl_engine'),
    ('ProtocolConnection.rpc', 'protocol_delivery', 'simple_rpc simple_rpc_decoded'),
    ('ProtocolConnection.readFrame', 'protocol_delivery', 'simple_wait_frame simple_wait_frame_noblock'),
    ('ProtocolConnection.waitMethod', 'protocol_delivery', 'simple_wait_method'),
    ('TlsOptions', 'tls', 'ssl_socket_new ssl_socket_enable_default_verify_paths ssl_socket_set_cacert '
                          'ssl_socket_get_context ssl_socket_set_key ssl_socket_set_key_passwd '
                          'ssl_socket_set_key_buffer ssl_socket_set_ssl_versions'),
    ('TlsOptions', 'tls_controls', 'ssl_socket_set_key_engine'),
    ('TlsOptions.setVerify', 'tls_controls', 'ssl_socket_set_verify ssl_socket_set_verify_hostname '
                                             'ssl_socket_set_verify_peer'),
    ('FrameDecoder.tune', 'frames', 'tune_connection'),
    ('Channel.commitTransaction', 'transactions', 'tx_commit'),
    ('Channel.rollbackTransaction', 'transactions', 'tx_rollback'),
    ('Channel.beginTransaction', 'transactions', 'tx_select'),
    ('uninitializeTls', 'tls_controls', 'uninitialize_ssl_library'),
    ('version', 'status', 'version'),
    ('versionNumber', 'status', 'version_number'),
    ('TableReader.nextTable', 'table_reader', 'bytes_malloc_dup bytes_free init_amqp_pool '
                                             'recycle_amqp_pool empty_amqp_pool'),
    ('Consumer.poll', 'consumers', 'bytes_malloc pool_alloc_bytes table_clone'),
)

ADAPTERS = {
    'amqp_error_string': {
        'requires': ['amqp_error_string2'],
        'behavior': 'With legacy=true the binding maps positive status codes to their negative equivalents '
                    'and copies the text into an xlang string. No caller-owned C allocation crosses the ABI.'},
    'amqp_set_sockfd': {
        'requires': ['amqp_tcp_socket_new', 'amqp_tcp_socket_set_sockfd'],
        'behavior': 'Use fromTcp with takeOwnership=true for a fresh connected socket. Allocation failure '
                    'keeps the descriptor with the caller. The default duplicates it.'},
    'amqp_ssl_socket_set_key_buffer': {
        'requires': ['amqp_ssl_socket_get_context'],
        'behavior': 'Use TlsOptions.keyPem with certificateFile. The OpenSSL loader handles an explicit length, '
                    'optional passphrase, key ownership and certificate matching. It can accept additional key types.'},
    'amqp_ssl_socket_set_verify': {
        'requires': ['amqp_ssl_socket_set_verify_peer', 'amqp_ssl_socket_set_verify_hostname'],
        'behavior': 'setVerify updates both flags together. Each may be overridden before opening the connection.'},
}


def binding_routes(functions, imported, sources, tests):
    """Check the staged source inventory without treating test references as executions."""
    missing = set(functions) - imported
    if missing != set(ADAPTERS):
        raise ValueError(f'Unexpected indirect RabbitMQ functions: {sorted(missing ^ set(ADAPTERS))}')
    for name, adapter in ADAPTERS.items():
        if not set(adapter['requires']) <= imported:
            raise ValueError(f'Missing imports for {name}')
    entries = set()
    for source in sources:
        source = re.sub(r'//.*', '', source)
        entries.update(re.findall(r'^export (?:extern [^\n]*?)?func (\w+)\(', source, re.M))
        for owner, body in re.findall(r'^export class (\w+)\b(.*?)^end\b', source, re.M | re.S):
            entries.add(owner)
            for method in re.findall(r'^    (?:static )?func (\w+)\(', body, re.M):
                entries.add(f'{owner}.{method}')
    routes = {}
    for entry, case, upstream in ROUTES:
        if entry not in entries:
            raise ValueError(f'No public xlang declaration for {entry}')
        path = f'test/{case}.xl'
        member = entry.split('.')[-1]
        code = re.sub(r'"(?:\\.|[^"\\\n])*"|//.*', '', tests.get(path, ''))
        if not re.search(rf'\.{member}\s*\(', code):
            raise ValueError(f'Missing reference to {entry} in {path}')
        for name in upstream.split():
            symbol = name if name.endswith('_amqp_pool') else f'amqp_{name}'
            if symbol in routes:
                raise ValueError(f'Duplicate RabbitMQ route for {symbol}')
            routes[symbol] = {'entry': entry, 'relatedTest': path,
                              'linkage': 'import' if symbol in imported else 'adapter'}
    if routes.keys() != functions.keys():
        raise ValueError(f'Unexpected RabbitMQ route inventory: {sorted(routes.keys() ^ functions.keys())}')
    return routes


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def catalog(folder):
    declarations = {}
    for name, expected in HEADERS.items():
        source = (folder / name).read_text(encoding='utf-8')
        if hashlib.sha256(source.encode()).hexdigest() != expected:
            raise ValueError(f'Expected the pinned rabbitmq-c 0.18.1 header {name}')
        source = re.sub(r'/\*.*?\*/', '', source, flags=re.S)
        names = re.findall(r'\b(?:AMQP_EXPORT|AMQP_DEPRECATED_EXPORT)\b[^;#{}]*?\b(\w+)\s*\([^;{}]*\)\s*;',
                           source, re.S)
        for symbol in names:
            if symbol in declarations or not re.fullmatch(SYMBOL, symbol):
                raise ValueError(f'Unexpected public function {symbol}')
            declarations[symbol] = name
    if len(declarations) != 114:
        raise ValueError(f'Expected 114 public functions, found {len(declarations)}')
    return declarations


def symbols(path, windows, imports):
    listing = subprocess.check_output(['objdump', '-p' if windows else '-T', path],
                                      encoding='utf-8', errors='replace', timeout=60)
    if windows:
        if imports:
            entries = re.split(r'DLL Name:\s*', listing)
            lines = next((part for part in entries if part.lower().startswith('librabbitmq.4.dll')), None)
            if lines is None:
                raise ValueError('Missing rabbitmq-c import table')
            listing = lines.split('The Export Tables', 1)[0]
        else:
            listing = listing.partition('[Ordinal/Name Pointer] Table')[2]
    else:
        listing = '\n'.join(line for line in listing.splitlines() if ('*UND*' in line) == imports)
    return set(re.findall(SYMBOL, listing))


def verify(root, headers, compiler):
    package = root / 'rabbitmq'
    manifest = package / 'xlang.package.json'
    meta = json.loads(manifest.read_bytes())
    windows = meta['native']['platform'] == 'win_x64'
    sdk = headers / 'rabbitmq-c'
    functions = catalog(sdk)
    declared = set(functions)
    native = package / 'native'
    library = native / ('librabbitmq.4.dll' if windows else 'librabbitmq.so.4')
    bridge = native / meta['native']['loadName']
    inputs = [manifest, bridge, library, *sorted((package / 'src').glob('*.xl'))]
    trace = tuple(int(n) for n in meta['version'].split('.')) >= (2, 17, 0)
    cases = {f'test/{case}.xl' for _, case, _ in ROUTES} if trace else set()
    if cases - set(meta['coverage']['tests']):
        raise ValueError('Missing registered RabbitMQ route tests')
    inputs.extend(package / path for path in sorted(cases))
    hashes = {p: digest(p) for p in inputs}
    if hashes[bridge] != meta['native']['sha256']:
        raise ValueError('Staged RabbitMQ library differs from manifest')
    exports = symbols(library, windows, False)
    if declared - exports:
        raise ValueError(f'Missing SDK exports: {sorted(declared - exports)}')
    imported = symbols(bridge, windows, True)
    if imported - declared - DATA or len(imported & declared) < 104:
        raise ValueError(f'Unexpected imports: {sorted(imported - declared - DATA)}, missing: {sorted(declared - imported)}')
    if 'test/update_secret.xl' in meta['coverage']['tests'] and 'amqp_connection_update_secret' not in imported:
        raise ValueError('Missing RabbitMQ connection update RPC')
    if 'test/tls_controls.xl' in meta['coverage']['tests']:
        required = {'amqp_set_initialize_ssl_library', 'amqp_initialize_ssl_library',
                    'amqp_uninitialize_ssl_library', 'amqp_set_ssl_engine', 'amqp_ssl_socket_set_key_engine'}
        if required - imported:
            raise ValueError(f'Missing TLS controls: {sorted(required - imported)}')
    routes = {}
    if trace:
        source = [(package / path).read_text(encoding='utf-8') for path in meta['artifact']['xlSources']]
        tests = {path: (package / path).read_text(encoding='utf-8') for path in cases}
        routes = binding_routes(functions, imported, source, tests)
    _, constants, _, layouts = generate(sdk / 'framing.h')
    if (package / 'src/wire_constants.xl').read_text(encoding='utf-8') != constants:
        raise ValueError('Staged method IDs differ from the SDK')
    if layouts != meta['native']['framing']:
        raise ValueError('Unexpected AMQP framing metadata')
    checks = constant_checks(package / 'src', '')
    with tempfile.TemporaryDirectory(prefix='rabbitmq-constants-') as directory:
        probe = Path(directory) / 'probe.c'
        probe.write_text('#include <rabbitmq-c/amqp.h>\n#include <rabbitmq-c/framing.h>\n' + checks,
                         encoding='ascii')
        subprocess.run([compiler, '-std=c11', '-DXL_RABBITMQ_TLS', '-isystem', headers, '-fsyntax-only', probe],
                       check=True, timeout=90)
    if any(digest(p) != hashes[p] for p in inputs):
        raise RuntimeError('Package changed during verification')
    return {'sdkHeadersNormalizedLF': HEADERS, 'platform': meta['native']['platform'], 'version': meta['version'],
            'functionsByHeader': functions, 'declaredExports': len(declared & exports),
            'bindingRoutes': routes, 'adapters': ADAPTERS if trace else {},
            'functionImports': sorted(imported & declared), 'withoutImport': sorted(declared - imported),
            'dataImports': sorted(imported & DATA), 'numericConstants': checks.count('_Static_assert('),
            'inputs': {p.relative_to(package).as_posix(): h for p, h in hashes.items()}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--headers', type=Path, required=True)
    parser.add_argument('--cc', default='gcc')
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    result = verify(args.package_root, args.headers, args.cc)
    if args.receipt:
        args.receipt.write_text(json.dumps(result, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    print(f'{result["declaredExports"]} public functions, {len(result["functionImports"])} imports, '
          f'{result["numericConstants"]} constants')


if __name__ == '__main__':
    main()
