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
