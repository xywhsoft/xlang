"""Check, run and deploy a native xlang package with its documented fixtures."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack, contextmanager
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from threading import Lock
import uuid


JIEBA_SEARCH_TRACE = """{"word": "南京", "offset": 0}
{"word": "京市", "offset": 3}
{"word": "南京市", "offset": 0}
{"word": "长江", "offset": 10}
{"word": "大桥", "offset": 16}
{"word": "长江大桥", "offset": 10}
{"word": "南京", "offset": 23}
{"word": "京市", "offset": 26}
{"word": "南京市", "offset": 23}
TF-IDF {"word": "南京市", "offset": [0, 23], "weight": 17.4491}
TextRank {"word": "南京市", "offset": [0, 23], "weight": 1}
TextRank {"word": "长江大桥", "offset": [10], "weight": 0.519787}"""


CASES = {
    'leveldb': {'examples/basic.xl': 'leveldb persistence ok', 'test/boundaries.xl': 'leveldb boundaries ok'},
    'rocksdb': {'examples/basic.xl': 'rocksdb persistence ok', 'test/boundaries.xl': 'rocksdb boundaries ok'},
    'postgresql': {'examples/query.xl': 'PostgreSQL query ok', 'test/queries.xl': 'PostgreSQL queries ok'},
    'mysql': {'examples/query.xl': 'MySQL query ok', 'test/integration.xl': 'MySQL integration ok'},
    'mongodb': {'examples/query.xl': 'MongoDB query ok', 'test/integration.xl': 'MongoDB integration ok'},
    'rabbitmq': {'examples/message.xl': 'RabbitMQ message ok', 'test/integration.xl': 'RabbitMQ integration ok',
                 'examples/routing.xl': 'RabbitMQ topic routing ok', 'test/topology.xl': 'RabbitMQ topology ok',
                 'examples/channels.xl': 'RabbitMQ channels example ok', 'test/channels.xl': 'RabbitMQ channels ok',
                 'examples/publisher.xl': 'RabbitMQ publisher example ok',
                 'test/publisher.xl': 'RabbitMQ publisher confirms ok',
                 'test/transactions.xl': 'RabbitMQ transactions ok',
                 'examples/arguments.xl': 'RabbitMQ queue arguments example ok',
                 'test/fields.xl': 'RabbitMQ field tables ok', 'test/arguments.xl': 'RabbitMQ arguments ok',
                 'examples/properties.xl': 'RabbitMQ properties example ok',
                 'test/properties.xl': 'RabbitMQ message properties ok',
                 'examples/consume.xl': 'RabbitMQ consumer example ok',
                 'test/consumers.xl': 'RabbitMQ subscribed consumers ok',
                 'examples/returns.xl': 'RabbitMQ publish returns example ok',
                 'test/returns.xl': 'RabbitMQ publisher returns ok',
                 'test/recover.xl': 'RabbitMQ delivery recovery ok'},
    'freetype': {'examples/glyph.xl': 'FreeType rendered a glyph', 'test/integration.xl': 'FreeType integration ok'},
    'libusb': {'examples/devices.xl': 'libusb enumeration ok', 'test/integration.xl': 'libusb integration ok'},
    'webview': {'examples/window.xl': 'WebView window ok', 'test/integration.xl': 'WebView integration ok'},
    'pdf': {'examples/document.xl': 'PDF document ok', 'test/integration.xl': 'PDF integration ok'},
    'glad': {'examples/context.xl': 'GLAD context ok', 'test/integration.xl': 'GLAD integration ok'},
    'imgui': {'examples/frame.xl': 'ImGui frame ok', 'test/integration.xl': 'ImGui integration ok'},
    'jieba': {'examples/cut.xl': 'Jieba cut ok', 'test/integration.xl': 'Jieba integration ok'},
    'sciter': {'examples/window.xl': 'Sciter window ok', 'test/integration.xl': 'Sciter integration ok'},
}
REQUIRED_ENV = {
    'postgresql': ('XLANG_PG_CONNINFO',),
    'mysql': ('XLANG_MYSQL_USER',),
    'mongodb': ('XLANG_MONGODB_URI', 'XLANG_MONGODB_TEST_DB'),
    'rabbitmq': ('XLANG_RABBIT_PORT',),
}
KV_NAMES = ('leveldb', 'rocksdb')
LEVELDB_RESOURCES = {
    'examples/snapshot.xl': 'leveldb snapshot ok',
    'test/leveldb_resources.xl': 'leveldb resources ok',
}
LEVELDB_ADMIN = {
    'examples/maintenance.xl': 'leveldb maintenance ok',
    'test/leveldb_admin.xl': 'leveldb admin ok',
}
FREETYPE_TRACES = {'test/computations.xl': 41, 'test/lcd.xl': 43}


@contextmanager
def case_outputs(work, filename):
    """Keep the program next to the deployed libraries, but only for its own case."""
    executable = work / filename
    if executable.parent != work or executable.exists() or executable.is_symlink():
        raise FileExistsError(f'Expected an unused program name in {work}: {filename}')
    # Database tests also create siblings of the named database (backups,
    # checkpoints and transaction logs). Give each worker its own parent.
    with tempfile.TemporaryDirectory(prefix='case-', dir=work) as directory:
        try:
            yield executable, Path(directory)
        finally:
            executable.unlink(missing_ok=True)


def reporting_cases(qualify, total, stream):
    """Emit only case names after their private output directories have closed."""
    lock = Lock()
    finished = 0

    def report(item):
        nonlocal finished
        outcome = 'FAIL'
        try:
            result = qualify(item)
            outcome = 'PASS'
            return result
        finally:
            with lock:
                finished += 1
                print(f'[{finished}/{total}] {outcome} {item[0]}', file=stream, flush=True)

    return report


def qualify_parallel(qualify, cases, jobs):
    """Report every failed case from the pool, preserving suite order."""
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        pending = [(key, pool.submit(qualify, (key, value))) for key, value in cases.items()]
    # The executor has already waited for all jobs. Gather their case names
    # even if the first failure was early in a long emulated run.
    failures = [key for key, future in pending if future.exception() is not None]
    if len(failures) > 1:
        first = next(future.exception() for _, future in pending if future.exception() is not None)
        raise RuntimeError(f'{len(failures)} failed programs: {", ".join(failures)}') from first
    return [future.result() for _, future in pending]


def sha256(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def run(cmd, env, cwd, timeout=60, expected_exit=0, diagnostic=None, *, stdin=None):
    # Keep binary pipe fixtures byte-exact, including CRLF and Ctrl-Z on Windows.
    binary = isinstance(stdin, bytes)
    result = subprocess.run([str(arg) for arg in cmd], env=env, cwd=cwd, timeout=timeout, input=stdin,
                            capture_output=True, **({} if binary else {'encoding': 'utf-8', 'errors': 'replace'}))
    if binary:
        result.stdout = result.stdout.decode('utf-8', 'replace').replace('\r\n', '\n')
        result.stderr = result.stderr.decode('utf-8', 'replace').replace('\r\n', '\n')
    if result.returncode != expected_exit or (diagnostic is not None and diagnostic not in result.stderr):
        raise RuntimeError(f'{[str(arg) for arg in cmd]} exited {result.returncode}: '
                           f'{result.stdout.strip()} {result.stderr.strip()}')
    return result.stdout.strip()


def storage_budget_result(actual):
    # The live server may allocate pages between the JIT and AOT invocations.
    # Check the entire line and amount, then compare the two budget decisions.
    within = re.fullmatch(r'Database storage check within 64 MiB, (0|[1-9][0-9]{0,7}) bytes free', actual)
    if within and int(within[1]) <= 64 * 1024 * 1024:
        return 'within'
    exceeded = re.fullmatch(r'Database storage check exceeded 64 MiB after ([1-9][0-9]{0,18}) entries', actual)
    if exceeded and int(exceeded[1]) <= (1 << 63) - 1:
        return 'exceeded'
    raise RuntimeError('Invalid MongoDB database storage check result')


def check_output(cmd, environ, work, expected, timeout, numeric_lines=0, *, expected_exit=0,
                 diagnostic=None, stdin=None, storage_budget=False):
    actual = run(cmd, environ, work, timeout=timeout, expected_exit=expected_exit, diagnostic=diagnostic, stdin=stdin)
    if storage_budget:
        return storage_budget_result(actual)
    if numeric_lines:
        lines = actual.splitlines()
        if (len(lines) != numeric_lines + 1 or lines[-1] != expected or
            any(not value.isascii() or not value.removeprefix('-').isdecimal() for value in lines[:-1])):
            raise RuntimeError(f'{cmd[-1]} printed {actual!r}; expected {numeric_lines} integers and {expected!r}')
    elif actual != expected:
        raise RuntimeError(f'{cmd[-1]} printed {actual!r}; expected {expected!r}')
    return actual


def interrupt_prepared_writer(cmd, env, cwd, timeout):
    # Kill only the fixture launched here, after it has synced its WAL.
    ready = Path(env['XLANG_KV_PATH'] + '.ready')
    if ready.exists() or Path(env['XLANG_KV_PATH']).exists():
        raise RuntimeError('Expected a fresh RocksDB recovery fixture')
    limit = time.monotonic() + timeout
    with subprocess.Popen([str(arg) for arg in cmd], cwd=cwd,
                          env={**env, 'XLANG_KV_PREPARE_READY': str(ready)},
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as writer:
        try:
            while not ready.is_file():
                if writer.poll() is not None:
                    output, _ = writer.communicate()
                    raise RuntimeError(f'RocksDB writer exited before prepare: {output!r}')
                if time.monotonic() >= limit:
                    raise TimeoutError('RocksDB writer did not prepare in time')
                time.sleep(0.02)
            if ready.read_bytes() != b'prepared' or writer.poll() is not None:
                raise RuntimeError('Invalid RocksDB prepare signal')
        finally:
            if writer.poll() is None:
                writer.kill()
            writer.wait(timeout=timeout)
        if writer.returncode == 0:
            raise RuntimeError('Expected an interrupted RocksDB writer')


def sciter_window_fixtures(env, directory, windows):
    url = directory.as_uri()
    if windows:
        # The classic Windows engine uses file://C:/ for drive paths.
        url = url.replace('file:///', 'file://', 1)
    env['XLANG_SCITER_WINDOW_FIXTURES'] = str(directory)
    env['XLANG_SCITER_WINDOW_BASE_URL'] = url + '/'


def mysql_tls_profile(environment, selected):
    """Keep a socket-based suite's ordinary settings out of its optional TCP profile."""
    keys = ('HOST', 'PORT', 'USER', 'PASSWORD')
    values = {k: environment.pop('XLANG_MYSQL_TLS_' + k, None) for k in keys}
    if not selected or all(value is None for value in values.values()):
        return {}
    if not all(values.values()):
        raise ValueError('Provide all four XLANG_MYSQL_TLS_ connection settings for a dedicated TCP test')
    return {'XLANG_MYSQL_' + key: value for key, value in values.items()}


def apply_mysql_tls_profile(case, profile, *environments):
    if case in ('test/tls_connection.xl', 'examples/dock_health.xl') and profile:
        for environment in environments:
            environment.pop('XLANG_MYSQL_SOCKET', None)
            environment.update(profile)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('name', choices=CASES)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path)
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--rocksdb-imports', action='store_true',
                        help='Record direct RocksDB option imports of the standalone option tests')
    mysql_subset = parser.add_mutually_exclusive_group()
    mysql_subset.add_argument('--mysql-maintenance-only', choices=('allow', 'deny'),
                              help='Send COM_DEBUG and refresh global status on a disposable server, expecting success or denial')
    mysql_subset.add_argument('--mysql-tls-only', action='store_true',
                              help='Check the TLS options, TCP service and TLS example only')
    mysql_subset.add_argument('--mysql-metrics-only', action='store_true',
                              help='Run client and connection metrics checks')
    mysql_subset.add_argument('--mysql-encoding-only', action='store_true',
                              help='Run byte conversion and session escaping cases')
    mysql_subset.add_argument('--mysql-attributes-only', action='store_true',
                              help='Run connection attribute checks without stored procedures')
    mysql_subset.add_argument('--mysql-local-only', action='store_true',
                              help='Run fixed, streamed and file policy LOAD DATA cases on a local-import test server')
    mysql_subset.add_argument('--mysql-pending-only', action='store_true',
                              help='Run split query, catalog and server option checks without stored procedures')
    mysql_subset.add_argument('--mysql-direct-only', action='store_true',
                              help='Run direct statement and field cases without a stored procedure fixture')
    mysql_subset.add_argument('--mysql-bulk-only', action='store_true',
                              help='Require MariaDB bulk support and run only its dedicated cases')
    parser.add_argument('--timeout', type=int, default=180, help='maximum seconds for each check')
    parser.add_argument('--progress', action='store_true',
                        help='Report completed case names on stderr after cleanup, leaving JSON on stdout')
    parser.add_argument('--jobs', type=int, default=1, help='Concurrent FreeType, GLAD, Sciter or RocksDB cases in separate processes')
    args = parser.parse_args()
    if args.jobs < 1 or (args.jobs != 1 and args.name not in ('rocksdb', 'glad', 'sciter', 'freetype')):
        parser.error('--jobs must be positive and parallel cases are supported only for FreeType, RocksDB, GLAD and Sciter')
    option_imports = {}
    configuration_imports = {}
    storage_imports = {}
    if args.mysql_maintenance_only and args.name != 'mysql':
        parser.error('--mysql-maintenance-only only applies to MySQL')
    if args.mysql_tls_only and args.name != 'mysql':
        parser.error('--mysql-tls-only only applies to MySQL')
    if args.mysql_metrics_only and args.name != 'mysql':
        parser.error('--mysql-metrics-only only applies to MySQL')
    if args.mysql_encoding_only and args.name != 'mysql':
        parser.error('--mysql-encoding-only only applies to MySQL')
    if args.mysql_attributes_only and args.name != 'mysql':
        parser.error('--mysql-attributes-only only applies to MySQL')
    if args.mysql_local_only and args.name != 'mysql':
        parser.error('--mysql-local-only only applies to MySQL')
    if args.mysql_pending_only and args.name != 'mysql':
        parser.error('--mysql-pending-only only applies to MySQL')
    if args.mysql_direct_only and args.name != 'mysql':
        parser.error('--mysql-direct-only only applies to MySQL')
    if args.mysql_bulk_only and args.name != 'mysql':
        parser.error('--mysql-bulk-only only applies to MySQL')
    if args.rocksdb_imports and args.name != 'rocksdb':
        parser.error('--rocksdb-imports only applies to RocksDB')
    if args.timeout <= 0:
        parser.error('--timeout must be positive')
    cli = args.cli.resolve(strict=True)
    for key in REQUIRED_ENV.get(args.name, ()):
        if args.mysql_tls_only and key == 'XLANG_MYSQL_USER' and os.environ.get('XLANG_MYSQL_TLS_USER'):
            continue  # The dedicated profile is validated as a complete group below.
        if not os.environ.get(key):
            parser.error(f'Set {key} for the dedicated test service')
    package_root = args.package_root.resolve(strict=True) if args.package_root else cli.parent / 'extlibs'
    package = package_root / args.name
    manifest = package / 'xlang.package.json'
    native = package / 'native'
    metadata = json.loads(manifest.read_text(encoding='utf-8'))
    native_library = metadata['native']['loadName']
    if sha256(native / native_library) != metadata['native']['sha256']:
        raise ValueError('Native bridge does not match its manifest')
    windows = platform.system() == 'Windows'
    library_path = 'PATH' if windows else 'LD_LIBRARY_PATH'
    runtime = ('xl.dll', 'xlc.dll') if windows else ('libxl.so', 'libxlc.so')
    engine = [cli, *(cli.with_name(name) for name in runtime)]
    cases = CASES[args.name]
    public_headers = []
    if args.name == 'mongodb' and 'test/crud.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/aggregate.xl': 'MongoDB aggregation ok',
                 'test/crud.xl': 'MongoDB CRUD ok', 'test/pool.xl': 'MongoDB pool ok',
                 'test/cursors.xl': 'MongoDB cursors ok', 'examples/bson.xl': 'MongoDB BSON example ok',
                 'test/bson.xl': 'MongoDB BSON ok', 'test/documents.xl': 'MongoDB documents ok',
                 'test/gridfs.xl': 'MongoDB GridFS ok', 'test/lifetime.xl': 'MongoDB lifetime ok'}
        if 'test/pool_wait.xl' in metadata['coverage']['tests']:
            cases.update({'test/pool_wait.xl': 'MongoDB bounded pool checkout ok',
                          'test/pool_wait_errors.xl': 'MongoDB pool timeout guards ok',
                          'examples/packing_lane.xl': 'Packing lane deferred 1, resumed 1'})
        if 'test/bulk.xl' in metadata['coverage']['tests']:
            cases.update({'examples/bulk_inventory.xl': 'MongoDB inventory bulk ok',
                          'test/bulk.xl': 'MongoDB cross-collection models ok',
                          'test/bulk_errors.xl': 'MongoDB bulk validation and lifetime ok'})
            if os.environ.get('XLANG_MONGODB_REPLICA_SET') == '1':
                cases['test/bulk_sessions.xl'] = 'MongoDB bulk transactions ok'
        if 'test/policy.xl' in metadata['coverage']['tests']:
            cases.update({'examples/replica_report.xl': 'MongoDB replica report ok',
                          'test/policy.xl': 'MongoDB policy roundtrip ok',
                          'test/pool_policy.xl': 'MongoDB pooled settings restored',
                          'test/servers.xl': 'MongoDB server descriptions ok'})
            if os.environ.get('XLANG_MONGODB_REPLICA_SET') == '1':
                cases['test/write_concern.xl'] = 'MongoDB write concern diagnostics ok'
        if 'test/error_labels.xl' in metadata['coverage']['tests']:
            cases.update({'test/error_labels.xl': 'MongoDB driver error label semantics ok',
                          'test/reply_labels.xl': 'MongoDB saved error reply label guards ok',
                          'examples/retry_review.xl': 'Check commit 1 retry transaction 1 review 1'})
        if 'test/key_bytes.xl' in metadata['coverage']['tests']:
            cases.update({'test/key_bytes.xl': 'MongoDB byte ranges and copied UTF-8 ok',
                          'test/key_byte_errors.xl': 'MongoDB invalid field spans preserve cursor ok',
                          'test/text_ranges.xl': 'MongoDB bounded regex and decimal input ok',
                          'examples/scan_lot.xl': 'Lot 0042 price 12.50'})
        if 'test/oidc.xl' in metadata['coverage']['tests']:
            cases.update({'test/oidc.xl': 'MongoDB OIDC optional lifetime and lazy client ok',
                          'test/oidc_pool.xl': 'MongoDB OIDC pool checkout ordering and owner guards ok',
                          'test/oidc_errors.xl': 'MongoDB OIDC refusal nesting and exception recovery ok',
                          'examples/dispatch_identity.xl': 'Dispatch OIDC configured without requesting a credential'})
        if 'test/field_index.xl' in metadata['coverage']['tests']:
            cases.update({'test/field_index.xl': 'MongoDB repeated field positions and snapshots ok',
                          'test/indexed_scalars.xl': 'MongoDB indexed BSON values and time ranges ok',
                          'test/field_index_errors.xl': 'MongoDB field index guards and recovery ok',
                          'examples/reconcile_scans.xl': 'Carton B17 short by 3 units after 3 scans'})
        if 'test/id_list.xl' in metadata['coverage']['tests']:
            cases.update({'test/id_list.xl': 'MongoDB packed ObjectId fields and snapshots ok',
                          'test/id_order.xl': 'MongoDB first match and sorted bounds ok',
                          'test/id_list_errors.xl': 'MongoDB ObjectId list validation and closure ok',
                          'examples/resume_labels.xl': 'Print 3 labels from position 1'})
        if 'test/binary_numbers.xl' in metadata['coverage']['tests']:
            cases.update({'test/binary_numbers.xl': 'MongoDB unsigned binary fields and lifetime ok',
                          'test/binary_floats.xl': 'MongoDB unaligned binary floats in both orders ok',
                          'test/binary_bounds.xl': 'MongoDB binary offset bounds and retry ok',
                          'examples/sensor_packet.xl': 'Recheck channel 12 at packet 258'})
        if 'test/cursor_target.xl' in metadata['coverage']['tests']:
            cases.update({'test/cursor_target.xl': 'MongoDB cursor alias targets and independent clone settings ok',
                          'test/cursor_target_errors.xl': 'MongoDB server ID overflow rejected without redirecting queries ok',
                          'examples/pick_routes.xl': 'Zone B plans for servers 3 x 12, 8 x 6'})
        if 'test/tls_clients.xl' in metadata['coverage']['tests']:
            cases.update({'test/tls_clients.xl': 'MongoDB TLS snapshots before checkout and after pool close ok',
                          'test/tls_conflicts.xl': 'MongoDB conflicting TLS options and path guards ok',
                          'examples/secure_dispatch.xl': 'Dispatch requires TLS, checkout budget 750 ms'})
        if 'test/tls_handshake.xl' in metadata['coverage']['tests']:
            cases.update({'test/tls_handshake.xl': 'MongoDB TLS step, poll and peer rejection ok',
                          'test/tls_guards.xl': 'MongoDB TLS names, aliases and timeout bounds ok',
                          'test/tls_timeout.xl': 'MongoDB TLS blocking timeout consumes connection ok',
                          'examples/dispatch_gate.xl': 'D-17 held for retry, gateway rejected TLS'})
        if 'test/buffer_trim.xl' in metadata['coverage']['tests']:
            cases.update({'test/buffer_trim.xl': 'BSON buffer exact shrink and reuse ok',
                          'test/buffer_trim_errors.xl': 'BSON buffer trim limits and callback guard ok',
                          'examples/close_manifest.xl': 'D4 dispatched 28 units, 64 bytes retained for D5'})
        if 'test/bson_archive.xl' in metadata['coverage']['tests']:
            cases.update({'test/bson_archive.xl': 'MongoDB preflight counts and archive lifecycle ok',
                          'test/bson_archive_errors.xl': 'MongoDB archive field errors and saved offset ok',
                          'test/bson_archive_limits.xl': 'MongoDB archive size and late frame guards ok',
                          'examples/count_receipts.xl': 'Receipt audit 16 available 2 damaged'})
        if 'test/stream_initiator.xl' in metadata['coverage']['tests']:
            cases.update({'test/stream_initiator.xl': 'MongoDB custom stream ownership and default reconnect ok',
                          'test/stream_initiator_scope.xl': 'MongoDB stream scope and callback unwind ok',
                          'test/stream_initiator_errors.xl': 'MongoDB declined streams and dial exceptions ok',
                          'examples/shipment_channel.xl': '1 shipment queued for a reserved channel'})
        if 'test/client_reset.xl' in metadata['coverage']['tests']:
            cases.update({'test/client_reset.xl': 'MongoDB client reset and inherited cursor errors ok',
                          'test/session_reset.xl': 'MongoDB reset rejects inherited sessions and scoped batches ok',
                          'test/reset_during_transaction.xl': 'MongoDB reset during transaction callback refused',
                          'examples/worker_snapshot.xl': '11 labels from saved order batch'})
        if 'test/bson_owned_pipe.xl' in metadata['coverage']['tests']:
            cases.update({'test/bson_owned_pipe.xl': 'MongoDB owned BSON pipe and limit ok',
                          'test/json_owned_pipe.xl': 'MongoDB owned JSON pipe and error ok',
                          'examples/scan_dispatches.xl': '2 ready, 1250 grams, 1 held'})
        if 'test/bson_pipe.xl' in metadata['coverage']['tests']:
            cases.update({'test/bson_pipe.xl': 'MongoDB bounded BSON pipe ok',
                          'test/json_pipe.xl': 'MongoDB JSON pipe and errors ok',
                          'examples/receive_pipe.xl': '2 deliveries, 17 units, 2 rejected'})
        if 'test/buffer.xl' in metadata['coverage']['tests']:
            cases.update({'test/buffer.xl': 'BSON caller buffer snapshots and exact capacity ok',
                          'test/buffer_errors.xl': 'BSON buffer refusal and callback isolation ok',
                          'examples/parcel_buffer.xl': 'N12 parcel 18 units'})
        if 'test/insert_batch.xl' in metadata['coverage']['tests']:
            cases.update({'test/batch.xl': 'BSON batch moves and snapshots ok',
                          'test/batch_errors.xl': 'BSON batch refusal and reuse ok',
                          'test/insert_batch.xl': 'MongoDB native batch insert and duplicate recovery ok',
                          'examples/scan_batch.xl': 'Loaded 3 scans with 42 items'})
        if 'test/extract.xl' in metadata['coverage']['tests']:
            cases.update({'test/extract.xl': 'BSON typed extraction and literal keys ok',
                          'test/extract_errors.xl': 'BSON extraction limits and rollback ok',
                          'examples/handover.xl': 'Handover B07 18 cartons rejected 2'})
        if 'test/indexed_array.xl' in metadata['coverage']['tests']:
            cases.update({'test/indexed_array.xl': 'BSON indexed arrays and nested values ok',
                          'test/indexed_array_errors.xl': 'BSON indexed array rollback and borrow expiry ok',
                          'examples/scale_slots.xl': 'Missing slot retried, total grams 1250'})
        if 'test/replace_document.xl' in metadata['coverage']['tests']:
            cases.update({'test/replace_document.xl': 'BSON replacement snapshots and buffer reuse ok',
                          'test/replace_errors.xl': 'BSON replacement rollback and borrowing guards ok',
                          'examples/last_manifest.xl': 'Last manifest 17 cartons rejected 1'})
        if 'test/ascii_integer.xl' in metadata['coverage']['tests']:
            cases.update({'test/ascii_integer.xl': 'BSON signed integer prefixes and overflow ok',
                          'test/bson_capacity.xl': 'BSON byte classification and capacity boundaries ok',
                          'examples/scan_counter.xl': 'Scanner sequence 9007199254740993 buffer 32'})
        if 'test/process_handshake.xl' in metadata['coverage']['tests']:
            cases.update({'test/process_handshake.xl': 'MongoDB shared handshake reached direct and pooled clients',
                          'test/handshake_errors.xl': 'MongoDB handshake rejects NUL and late changes',
                          'examples/scanner_startup.xl': 'West dock scanner ready'})
        if 'test/append_fields.xl' in metadata['coverage']['tests']:
            cases.update({'test/append_fields.xl': 'MongoDB staged fields and copies ok',
                          'test/append_fields_errors.xl': 'MongoDB staged field cancellation and reuse ok',
                          'examples/inspection_fields.xl': 'A17 passed at 4 C after 1 retry'})
        if 'test/cstring_text.xl' in metadata['coverage']['tests']:
            cases.update({'test/cstring_text.xl': 'MongoDB bounded string copies and formats ok',
                          'test/cstring_errors.xl': 'MongoDB format guards and retained buffers ok',
                          'examples/shelf_code.xl': 'Shelf A17-0042 fits after resizing to 9 bytes'})
        if 'test/reader_open.xl' in metadata['coverage']['tests']:
            cases.update({'test/reader_open.xl': 'MongoDB reader diagnostics and reopen ok',
                          'test/reader_open_errors.xl': 'MongoDB reader positioning and argument guards ok',
                          'examples/import_fallback.xl': 'Imported backup order 41 then current order 42'})
        if 'test/api_defaults.xl' in metadata['coverage']['tests']:
            cases.update({'test/api_defaults.xl': 'MongoDB 81 stable API flag combinations ok',
                          'examples/api_profile.xl': 'Importer checks deprecations, preview uses server default'})
        if 'test/driver_waits.xl' in metadata['coverage']['tests']:
            cases.update({'test/driver_waits.xl': 'MongoDB measured driver retry waits ok',
                          'test/driver_wait_errors.xl': 'MongoDB driver wait ownership guards ok',
                          'examples/retry_budget.xl': 'Dispatch deferred after driver retry'})
        if 'test/socket_timeout.xl' in metadata['coverage']['tests']:
            cases.update({'test/socket_timeout.xl': 'MongoDB client and pool socket timeouts ok',
                          'test/socket_timeout_errors.xl': 'MongoDB timeout range and borrowed clients ok',
                          'examples/dispatch_probe.xl': 'Dispatch ready, 2 checks passed'})
        if 'test/wire_transfer.xl' in metadata['coverage']['tests']:
            cases.update({'test/wire_transfer.xl': 'MongoDB owned BSON wire transfer ok',
                          'test/wire_guards.xl': 'MongoDB nested BSON wire guards ok',
                          'examples/dispatch_packet.xl': 'Ship 18 packs of N12'})
        if 'test/classic_logs.xl' in metadata['coverage']['tests']:
            cases.update({'test/classic_logs.xl': 'MongoDB classic log snapshots and deferred delivery ok',
                          'test/classic_log_errors.xl': 'MongoDB classic log registration and recursion guards ok',
                          'examples/scale_alerts.xl': 'Scale warning A17 load 95%'})
        if 'test/net_streams.xl' in metadata['coverage']['tests']:
            cases.update({'test/net_streams.xl': 'MongoDB buffered and direct socket streams ok',
                          'test/net_stream_errors.xl': 'MongoDB stream transfer and timeout guards ok',
                          'examples/batch_relay.xl': 'A17 2 parcels 550 grams'})
        if 'test/sockets.xl' in metadata['coverage']['tests']:
            cases.update({'test/sockets.xl': 'MongoDB socket transfers and polling ok',
                          'test/socket_errors.xl': 'MongoDB socket deadlines and ownership ok',
                          'examples/scan_relay.xl': 'A17 received 18 units'})
        if 'test/file_streams.xl' in metadata['coverage']['tests']:
            cases.update({'test/file_streams.xl': 'MongoDB file vector reads and writes ok',
                          'test/file_stream_errors.xl': 'MongoDB file stream access guards ok',
                          'examples/merge_scans.xl': 'A17 2 scans 18 units'})
        if 'test/binary_writers.xl' in metadata['coverage']['tests']:
            cases.update({'test/binary_writers.xl': 'MongoDB binary writer byte ranges ok',
                          'test/binary_rollback.xl': 'MongoDB binary output cancellation ok',
                          'examples/label_scan.xl': 'A17 label 12 pixels 7 marked'})
        if 'test/nested_writers.xl' in metadata['coverage']['tests']:
            cases.update({'test/nested_writers.xl': 'MongoDB nested document and array writers ok',
                          'test/nested_rollback.xl': 'MongoDB nested writer rollback and lifetime ok',
                          'examples/pick_list.xl': 'P24 2 bins 11 units'})
        if 'test/bson_files.xl' in metadata['coverage']['tests']:
            cases.update({'test/bson_files.xl': 'MongoDB BSON files and checkpoints ok',
                          'test/bson_file_errors.xl': 'MongoDB BSON file guards ok',
                          'examples/resume_import.xl': 'A17 received 18 after resume'})
        if 'test/projection.xl' in metadata['coverage']['tests']:
            cases.update({'test/projection.xl': 'MongoDB BSON projection contexts and wire fidelity ok',
                          'test/projection_errors.xl': 'MongoDB BSON projection limits and recovery ok',
                          'examples/dispatch_label.xl': 'Dispatch B07 to North, 18 units, 2 boxes'})
        if 'test/reader_switch.xl' in metadata['coverage']['tests']:
            cases.update({'test/reader_switch.xl': 'MongoDB BSON callback handoff and cumulative position ok',
                          'test/reader_switch_errors.xl': 'MongoDB BSON handoff guards and cleanup errors ok',
                          'examples/shift_handoff.xl': 'Two shifts, 18 units in 32 BSON bytes'})
        if 'test/bson_streams.xl' in metadata['coverage']['tests']:
            cases.update({'examples/bson_batches.xl': '5 records in 3 batches',
                          'test/bson_streams.xl': 'MongoDB BSON streams ok',
                          'test/bson_stream_errors.xl': 'MongoDB BSON stream errors ok'})
        if 'test/client_commands.xl' in metadata['coverage']['tests']:
            cases.update({'test/client_commands.xl': 'MongoDB client command routes ok',
                          'test/client_command_errors.xl': 'MongoDB client command errors and retained replies ok',
                          'examples/server_probe.xl': 'Selected reader answered ping'})
            if os.environ.get('XLANG_MONGODB_REPLICA_SET') == '1':
                cases['test/client_command_session.xl'] = 'MongoDB client command transaction rollback ok'
        if 'test/log_options.xl' in metadata['coverage']['tests']:
            cases.update({'test/log_options.xl': 'MongoDB structured log options ok',
                          'test/logs.xl': 'MongoDB log snapshots and independent queues ok',
                          'test/log_pool.xl': 'MongoDB pooled log ownership ok',
                          'examples/command_logs.xl': '2 command events, 0 dropped'})
        if 'test/topology_policy.xl' in metadata['coverage']['tests']:
            cases.update({'test/topology_policy.xl': 'MongoDB topology availability ok',
                          'test/topology_pool.xl': 'MongoDB pooled topology policy ok',
                          'test/topology_errors.xl': 'MongoDB topology guards and limits ok',
                          'examples/dispatch_ready.xl': 'Dispatch database available'})
        if 'test/monitor.xl' in metadata['coverage']['tests']:
            cases.update({'examples/command_latency.xl': 'MongoDB command latency ok',
                          'test/monitor.xl': 'MongoDB command monitor ok',
                          'test/monitor_pool.xl': 'MongoDB pool monitor ok',
                          'test/monitor_lifetime.xl': 'MongoDB monitor lifetime ok'})
        if 'test/vectors.xl' in metadata['coverage']['tests']:
            cases.update({'test/vectors.xl': 'MongoDB BSON vectors and snapshots ok',
                          'test/vector_arrays.xl': 'MongoDB BSON vector array conversion ok',
                          'test/vector_errors.xl': 'MongoDB BSON vector validation and rollback ok',
                          'examples/demand_vector.xl': 'AV-21 shortage days 3'})
        if 'test/nested_fields.xl' in metadata['coverage']['tests']:
            cases.update({'examples/order_balance.xl': 'R-17 remaining 8',
                          'test/nested_fields.xl': 'MongoDB nested fields ok',
                          'test/field_search.xl': 'MongoDB search boundaries ok'})
        if 'test/overwrite.xl' in metadata['coverage']['tests']:
            cases.update({'examples/reprice_order.xl': 'Original 12.50, offer 10.75',
                          'test/overwrite.xl': 'MongoDB fixed-width edits ok',
                          'test/overwrite_errors.xl': 'MongoDB edit rollback ok'})
        if 'test/session_options.xl' in metadata['coverage']['tests']:
            cases.update({'examples/checkout_policy.xl': 'Checkout snapshot, majority, commit budget 1500 ms',
                          'test/session_options.xl': 'MongoDB session defaults and copies ok'})
        if 'test/field_coercion.xl' in metadata['coverage']['tests']:
            cases.update({'test/field_coercion.xl': 'MongoDB typed field conversions ok',
                          'test/bson_compare.xl': 'MongoDB binary and wire comparison ok',
                          'examples/scan_labels.xl': '15 pieces, 1 scan rejected'})
        if 'test/database_visits.xl' in metadata['coverage']['tests']:
            cases.update({'test/database_visits.xl': 'MongoDB database visits and retained snapshots ok',
                          'test/database_visit_errors.xl': 'MongoDB database visit error isolation and retry ok',
                          'examples/catalog_budget.xl': 'Database storage check'})
        if 'test/client_databases.xl' in metadata['coverage']['tests']:
            cases.update({'test/client_databases.xl': 'MongoDB filtered client catalog ok',
                          'test/client_database_errors.xl': 'MongoDB default database and handshake snapshot ok',
                          'examples/database_inventory.xl': 'Database inventory read'})
        if 'test/array_builder.xl' in metadata['coverage']['tests']:
            cases.update({'test/array_builder.xl': 'BSON typed arrays and nested copies ok',
                          'test/array_builder_errors.xl': 'BSON array failure and reuse guards ok',
                          'examples/pack_orders.xl': '3 parcels 6 pieces'})
        if 'test/visit.xl' in metadata['coverage']['tests']:
            cases.update({'test/visit.xl': 'MongoDB BSON visitor order and stop ok',
                          'test/visit_lifetime.xl': 'MongoDB BSON visitor lifetime and exceptions ok',
                          'examples/inspect_carton.xl': 'Review B-48\nUnits before review 7'})
        if 'test/object_id.xl' in metadata['coverage']['tests']:
            cases.update({'test/object_id.xl': 'MongoDB ObjectId bytes, timestamps and retained values ok',
                          'test/object_id_errors.xl': 'MongoDB ObjectId input and closed handle checks ok',
                          'examples/import_window.xl': '6553f1000000000000000002\n6553f13b0000000000000003\nIn window 2 invalid 1'})
        if 'test/validation.xl' in metadata['coverage']['tests']:
            cases.update({'test/validation.xl': 'MongoDB validation flags and byte offsets ok',
                          'test/json_options.xl': 'MongoDB Extended JSON modes and previews ok',
                          'examples/check_import.xl': 'Rejected row 2 at byte 13\nAccepted rows 1'})
        if 'test/uri_options.xl' in metadata['coverage']['tests']:
            cases.update({'test/uri_options.xl': 'MongoDB URI typed options and host snapshots ok',
                          'test/uri_lifetime.xl': 'MongoDB URI policies and document ownership ok',
                          'test/uri_errors.xl': 'MongoDB URI invalid input and closed handles ok',
                          'test/uri_clients.xl': 'MongoDB URI clients, pool size and policy restoration ok',
                          'examples/warehouse_uri.xl': 'warehouse stock-check 1500'})
        if 'test/copy_excluding.xl' in metadata['coverage']['tests']:
            cases.update({'test/copy_excluding.xl': 'BSON literal projection and duplicate fields ok',
                          'test/copy_lifetime.xl': 'BSON document copy lifetime ok',
                          'examples/packing_slip.xl': 'Pack A17 x 24'})
        if 'test/utf8_values.xl' in metadata['coverage']['tests']:
            cases.update({'test/utf8_values.xl': 'BSON UTF-8 values ok',
                          'test/utf8_errors.xl': 'BSON UTF-8 boundaries ok',
                          'examples/shelf_preview.xl': 'B17 shelf preview fits 8 bytes'})
        if 'test/time_parts.xl' in metadata['coverage']['tests']:
            cases.update({'test/time_parts.xl': 'MongoDB BSON seconds and timeval round trips ok',
                          'test/time_errors.xl': 'MongoDB BSON time range and recovery ok',
                          'examples/handoff_delay.xl': 'B-17 late by 2375 ms'})
        if 'test/driver_settings.xl' in metadata['coverage']['tests']:
            cases.update({'test/driver_settings.xl': 'MongoDB driver options and error domains ok',
                          'test/driver_errors.xl': 'MongoDB rejected driver setup and recovered',
                          'examples/scanner_health.xl': 'Scanner pool ready'})
        if 'test/server_api.xl' in metadata['coverage']['tests']:
            cases.update({'test/server_api.xl': 'MongoDB server API settings ok',
                          'test/library_versions.xl': 'MongoDB runtime versions ok',
                          'test/api_commands.xl': 'MongoDB API command flags ok',
                          'examples/stable_health.xl': 'Stable API v1 ready 2.5.10 2.5.10'})
        if 'test/user_inputs.xl' in metadata['coverage']['tests']:
            cases['test/user_inputs.xl'] = 'MongoDB user input checks ok'
            if os.environ.get('XLANG_MONGODB_DISPOSABLE_USERS') == '1':
                cases.update({'test/isolated_users.xl': 'MongoDB isolated user management ok',
                              'examples/role_audit.xl': '0 users, 0 local readers'})
        if 'test/write_flags.xl' in metadata['coverage']['tests']:
            cases.update({'test/write_flags.xl': 'MongoDB flag writes ok',
                          'test/write_flag_errors.xl': 'MongoDB flag errors ok',
                          'examples/retire_labels.xl': '2 retired, 1 active'})
        if 'test/collection_bulk.xl' in metadata['coverage']['tests']:
            cases.update({'test/collection_bulk.xl': 'MongoDB collection bulk options ok',
                          'test/collection_bulk_errors.xl': 'MongoDB ordered and unordered errors ok',
                          'test/collection_bulk_session.xl': 'MongoDB collection bulk sessions ok',
                          'examples/reconcile_stock.xl': '1 updated, 1 added'})
        if 'test/json_reader.xl' in metadata['coverage']['tests']:
            cases.update({'test/json_reader.xl': 'MongoDB JSON sequence ok',
                          'test/json_errors.xl': 'MongoDB JSON stream errors ok',
                          'test/json_files.xl': 'MongoDB JSON files ok',
                          'examples/receiving.xl': '3 receipts, 20 units'})
        if 'test/grid_store.xl' in metadata['coverage']['tests']:
            cases.update({'test/grid_store.xl': 'GridFS file metadata and patch ok',
                          'test/grid_list.xl': 'GridFS list and collection ownership ok',
                          'test/grid_copy.xl': 'GridFS import export and callback recovery ok',
                          'test/grid_store_errors.xl': 'GridFS seek validation and failed save ok',
                          'test/grid_drop.xl': 'GridFS collection drop and session guards ok',
                          'examples/reprint_ticket.xl': 'Reprint B21 x 24'})
        if 'test/gridfs_transfer.xl' in metadata['coverage']['tests']:
            cases.update({'test/gridfs_transfer.xl': 'MongoDB GridFS streaming transfer ok',
                          'test/gridfs_transfer_errors.xl': 'MongoDB GridFS streaming errors ok',
                          'examples/dispatch_archive.xl': 'Dispatch archive 120 rows 1440 bytes'})
        if 'test/gridfs_ids.xl' in metadata['coverage']['tests']:
            cases.update({'test/gridfs_ids.xl': 'MongoDB GridFS custom identifiers ok',
                          'test/gridfs_conflicts.xl': 'MongoDB GridFS conflict recovery ok',
                          'examples/shipping_labels.xl': 'Label SHIP-2048: 12 bytes'})
        if 'test/modify.xl' in metadata['coverage']['tests']:
            cases.update({'examples/claim_job.xl': 'Station A pack\nStation B print\nStation C idle',
                          'test/modify_options.xl': 'MongoDB findAndModify options ok',
                          'test/modify.xl': 'MongoDB atomic updates and rollback ok'})
        if 'test/namespace_policy.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_audit.xl': 'MongoDB low stock audit ok',
                          'test/namespace_policy.xl': 'MongoDB namespace policies ok',
                          'test/namespace_indexes.xl': 'MongoDB indexes and rename ok'})
            if os.environ.get('XLANG_MONGODB_REPLICA_SET') == '1':
                cases.update({'test/namespace_crud.xl': 'MongoDB scoped operations ok',
                              'test/namespace_lifetime.xl': 'MongoDB scoped lifetime ok'})
        public_headers = [package / 'include/mongodb_binding_abi.h']
        if os.environ.get('XLANG_MONGODB_REPLICA_SET') == '1':
            cases.update({'test/sessions.xl': 'MongoDB sessions ok', 'test/changes.xl': 'MongoDB changes ok'})
            if 'test/cluster_changes.xl' in metadata['coverage']['tests']:
                cases.update({'test/cluster_changes.xl': 'MongoDB cluster changes and resume ok',
                              'test/cluster_change_errors.xl': 'MongoDB cluster change errors ok',
                              'test/cluster_change_pool.xl': 'MongoDB cluster stream retains pooled session ok',
                              'examples/stock_feed.xl': 'No stock changes in this poll\nStock feed poll complete'})
            if 'test/session_options.xl' in metadata['coverage']['tests']:
                cases.update({'test/session_times.xl': 'MongoDB session clocks ok',
                              'test/transaction_options.xl': 'MongoDB transaction options and state ok'})
            if 'test/cursor_settings.xl' in metadata['coverage']['tests']:
                cases.update({'test/cursor_settings.xl': 'MongoDB cursor settings ok',
                              'test/cursor_reply.xl': 'MongoDB cursor command reply ok',
                              'test/cursor_errors.xl': 'MongoDB cursor diagnostics ok',
                              'examples/shipment_page.xl': 'Shipment A-12 and B-34'})
            if 'test/transaction_retry.xl' in metadata['coverage']['tests']:
                cases.update({'test/transaction_retry.xl': 'MongoDB write conflict replay ok',
                              'test/transaction_callback.xl': 'MongoDB transaction callback unwind ok',
                              'examples/restock.xl': 'Restocked 3 units, 5 in reserve'})
    if args.name == 'imgui' and 'examples/widgets.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/widgets.xl': 'ImGui widgets ok',
                 'test/abi.xl': 'ImGui native API ok', 'test/input.xl': 'ImGui input ok',
                 'test/lifetime.xl': 'ImGui lifetime ok', 'test/draw.xl': 'ImGui draw data ok'}
        if 'examples/command.xl' in metadata['coverage']['tests']:
            cases.update({'examples/command.xl': 'Command status', 'test/text.xl': 'ImGui text input ok',
                          'test/text_lifetime.xl': 'ImGui text lifetime ok', 'test/text_events.xl': 'ImGui text events ok'})
        if 'test/table.xl' in metadata['coverage']['tests']:
            cases.update({'test/table.xl': 'ImGui clipped table ok',
                          'test/table_lifetime.xl': 'ImGui table lifetime ok',
                          'test/table_input.xl': 'ImGui table input ok'})
        if 'test/plot_arrays.xl' in metadata['coverage']['tests']:
            cases.update({'test/plot_arrays.xl': 'ImGui plot sample buffers match',
                          'test/plot_sampling.xl': 'ImGui plot offset scale and callback lifetime ok',
                          'test/plot_errors.xl': 'ImGui plot dimensions ranges and columns ok',
                          'examples/dock_history.xl': 'Last 20 min 108 accepted, 4 damaged'})
        if 'test/desktop_plots.xl' in metadata['coverage']['tests']:
            cases['test/desktop_plots.xl'] = 'ImGui desktop rotated histogram pixels ok'
        if 'test/color_input.xl' in metadata['coverage']['tests']:
            cases.update({'test/color_input.xl': 'ImGui RGB and alpha input ok',
                          'test/color_restore.xl': 'ImGui original color and options ok',
                          'test/color_errors.xl': 'ImGui color validation and recovery ok',
                          'examples/station_colors.xl': 'Station B03 ready RGB 0 255 0 opacity 75%'})
        if 'test/desktop_colors.xl' in metadata['coverage']['tests']:
            cases['test/desktop_colors.xl'] = 'ImGui desktop color swatches ok'
        if 'test/table_sort_rules.xl' in metadata['coverage']['tests']:
            cases.update({'test/table_sort_rules.xl': 'ImGui table directional defaults and fallback ok',
                          'test/table_sort_input.xl': 'ImGui header click skips unavailable directions ok',
                          'test/table_sort_restore.xl': 'ImGui sort direction changes, retry and snapshots ok',
                          'test/table_sort_errors.xl': 'ImGui invalid sort defaults rejected before table callbacks ok',
                          'examples/backlog_order.xl': 'C12 first, 6 parts missing'})
        if 'test/desktop_sort_order.xl' in metadata['coverage']['tests']:
            cases['test/desktop_sort_order.xl'] = 'ImGui desktop directional sort pixels ok'
        if 'test/table_visibility.xl' in metadata['coverage']['tests']:
            cases.update({'test/table_visibility.xl': 'ImGui hidden column snapshots and next frame requests ok',
                          'test/table_reorder.xl': 'ImGui header drag preserves column identity and locked order ok',
                          'test/table_visibility_restore.xl': 'ImGui table visibility rollback and callback context ok',
                          'test/table_visibility_errors.xl': 'ImGui table visibility and snapshot mutation guards ok',
                          'examples/dispatch_columns.xl': 'Loading 20 cartons for 3 orders'})
        if 'test/desktop_column_layout.xl' in metadata['coverage']['tests']:
            cases['test/desktop_column_layout.xl'] = 'ImGui desktop deferred column colors ok'
        if 'test/table_cells.xl' in metadata['coverage']['tests']:
            cases.update({'test/table_cells.xl': 'ImGui clipped cell labels and sort flags retained ok',
                          'test/table_cell_input.xl': 'ImGui hovered and sorted column input ok',
                          'test/table_cell_restore.xl': 'ImGui table cell context and exception recovery ok',
                          'test/table_cell_errors.xl': 'ImGui table cell scope and color errors ok',
                          'examples/receiving_grid.xl': 'Request 4 missing units'})
        if 'test/desktop_table_colors.xl' in metadata['coverage']['tests']:
            cases['test/desktop_table_colors.xl'] = 'ImGui desktop row overlay and cell pixels ok'
        if 'test/text_wrap.xl' in metadata['coverage']['tests']:
            cases.update({'test/text_wrap.xl': 'ImGui text wrap width and nested override ok',
                          'test/text_wrap_measure.xl': 'ImGui wrap uses remaining column and visible label ok',
                          'test/text_wrap_restore.xl': 'ImGui word wrap restored after context switch ok',
                          'test/text_wrap_errors.xl': 'ImGui wrap bounds and scope guards ok',
                          'examples/handling_note.xl': 'B-74 fits the wide handling card'})
        if 'test/desktop_wrap.xl' in metadata['coverage']['tests']:
            cases['test/desktop_wrap.xl'] = 'ImGui desktop line ink and empty margin ok'
        if 'test/item_ids.xl' in metadata['coverage']['tests']:
            cases.update({'test/item_ids.xl': 'ImGui repeated button isolated by row id ok',
                          'test/item_widths.xl': 'ImGui grouped bounds and nested widths ok',
                          'test/layout_restore.xl': 'ImGui layout exception restored owner stacks ok',
                          'test/item_layout_errors.xl': 'ImGui item keys and layout lifetime guards ok',
                          'examples/packing_rows.xl': 'PK-42 packed 9 units'})
        if 'test/desktop_layout.xl' in metadata['coverage']['tests']:
            cases['test/desktop_layout.xl'] = 'ImGui desktop grouped width pixels ok'
        if 'test/style_variables.xl' in metadata['coverage']['tests']:
            cases.update({'test/style_variables.xl': 'ImGui 39 style variables and axis overrides ok',
                          'test/style_colors.xl': 'ImGui 60 style colors and alpha ok',
                          'test/style_restore.xl': 'ImGui style exception and context restore ok',
                          'test/style_errors.xl': 'ImGui style guards and window recovery ok',
                          'examples/cold_storage.xl': '3 bins ready, 2 on temperature hold'})
        if 'test/desktop_styles.xl' in metadata['coverage']['tests']:
            cases['test/desktop_styles.xl'] = 'ImGui desktop nested button colors ok'
        if 'test/slider_types.xl' in metadata['coverage']['tests']:
            cases.update({'test/slider_types.xl': 'ImGui ten scalar sliders ok',
                          'test/slider_arrays.xl': 'ImGui middle component sliders ok',
                          'test/slider_angles.xl': 'ImGui degree bounds and radian edits ok',
                          'test/slider_errors.xl': 'ImGui invalid slider settings and recovery ok',
                          'examples/light_panel.xl': 'Lamp RGB 160 255 80 drive 495 over limit 480'})
        if 'test/desktop_sliders.xl' in metadata['coverage']['tests']:
            cases['test/desktop_sliders.xl'] = 'ImGui desktop slider grab colors ok'
        if 'test/drag_types.xl' in metadata['coverage']['tests']:
            cases.update({'test/drag_types.xl': 'ImGui ten scalar drags ok',
                          'test/drag_arrays.xl': 'ImGui middle component drags ok',
                          'test/drag_ranges.xl': 'ImGui coupled limits wrapping and speed ok',
                          'test/drag_errors.xl': 'ImGui invalid drag settings and recovery ok',
                          'examples/weight_window.xl': 'Accepted 3 of 5 cartons between 480 and 530 g'})
        if 'test/desktop_drag.xl' in metadata['coverage']['tests']:
            cases['test/desktop_drag.xl'] = 'ImGui desktop drag handle colors ok'
        if 'test/vertical_types.xl' in metadata['coverage']['tests']:
            cases.update({'test/vertical_types.xl': 'ImGui vertical slider endpoints ok',
                          'test/vertical_scale.xl': 'ImGui vertical linear and log scales ok',
                          'test/vertical_errors.xl': 'ImGui vertical range guards ok',
                          'examples/dock_load.xl': 'Dock 3 8 pallets 144 trays'})
        if 'test/desktop_vertical.xl' in metadata['coverage']['tests']:
            cases['test/desktop_vertical.xl'] = 'ImGui desktop vertical grab pixels ok'
        if 'test/component_types.xl' in metadata['coverage']['tests']:
            cases.update({'test/component_types.xl': 'ImGui component widths and independent values ok',
                          'test/component_steps.xl': 'ImGui component steps and read only ok',
                          'test/component_errors.xl': 'ImGui component errors and frame recovery ok',
                          'examples/carton.xl': 'Carton 40 30 15 cm 18000 cm3'})
        if 'test/desktop_components.xl' in metadata['coverage']['tests']:
            cases['test/desktop_components.xl'] = 'ImGui desktop paired scales ok'
        if 'test/scalar_types.xl' in metadata['coverage']['tests']:
            cases.update({'test/scalar_types.xl': 'ImGui ten typed scalar inputs ok',
                          'test/scalar_steps.xl': 'ImGui exact steps and numeric limits ok',
                          'test/scalar_lifetime.xl': 'ImGui numeric checks and recovery ok',
                          'examples/recount.xl': 'A17 counted 25 adjustment 7'})
        if 'test/desktop_scalar.xl' in metadata['coverage']['tests']:
            cases['test/desktop_scalar.xl'] = 'ImGui desktop numeric threshold pixels ok'
        if 'test/popup_input.xl' in metadata['coverage']['tests']:
            cases.update({'test/popup_input.xl': 'ImGui item window and background popup input ok',
                          'test/popup_dismiss.xl': 'ImGui outside click and modal blocking ok',
                          'test/popup_lifetime.xl': 'ImGui nested popup lifetime and recovery ok',
                          'examples/confirm_dispatch.xl': 'Shipped 2048 once, A17 remaining 18'})
        if 'test/desktop_popup.xl' in metadata['coverage']['tests']:
            cases['test/desktop_popup.xl'] = 'ImGui desktop modal pixels and dismissal ok'
        if 'test/item_input.xl' in metadata['coverage']['tests']:
            cases.update({'test/item_input.xl': 'ImGui item state and disabled hover ok',
                          'test/disabled_errors.xl': 'ImGui disabled scope recovery ok',
                          'examples/release_load.xl': 'Truck N12 released with 12 seals'})
        if 'test/child_layout.xl' in metadata['coverage']['tests']:
            cases.update({'test/child_layout.xl': 'ImGui child clipping and nesting ok',
                          'test/child_scroll.xl': 'ImGui child scroll targets and bounds ok',
                          'test/child_errors.xl': 'ImGui child flags, window aliases and recovery ok',
                          'examples/locate_carton.xl': 'Carton 37 ready for inspection'})
        if 'test/tab_state.xl' in metadata['coverage']['tests']:
            cases.update({'test/tab_state.xl': 'ImGui tab selection, nesting and external close ok',
                          'test/tab_input.xl': 'ImGui tab button and middle click close ok',
                          'test/tab_errors.xl': 'ImGui tab flags and exception unwinding ok',
                          'examples/load_pages.xl': 'N12 ready 3 crates 17 kg'})
        if 'test/tree_state.xl' in metadata['coverage']['tests']:
            cases.update({'test/tree_state.xl': 'ImGui tree state, IDs and scoped headers ok',
                          'test/tree_input.xl': 'ImGui native tree arrow toggles ok',
                          'test/tree_errors.xl': 'ImGui tree validation and exception recovery ok',
                          'examples/shipment_tree.xl': 'Visible cargo: 2 cartons, 12 kg'})
        if 'test/menu_input.xl' in metadata['coverage']['tests']:
            cases.update({'test/menu_input.xl': 'ImGui menu pointer input ok',
                          'test/menu_errors.xl': 'ImGui menu scope and chord errors ok',
                          'test/shortcuts.xl': 'ImGui routed shortcuts ok',
                          'examples/dispatch_menu.xl': 'Saved once: Dock 3 / Route B / 12 parcels'})
        if 'test/layout.xl' in metadata['coverage']['tests']:
            cases.update({'test/layout.xl': 'ImGui timed layout snapshots ok',
                          'test/layout_errors.xl': 'ImGui layout retry and lifetime ok',
                          'examples/packing_layout.xl': 'Packing station restored at 48,70 size 360x220'})
        if 'test/clipboard.xl' in metadata['coverage']['tests']:
            cases.update({'test/clipboard.xl': 'ImGui local clipboard lifetime ok',
                          'test/clipboard_keys.xl': 'ImGui copy cut paste ok',
                          'examples/paste_order.xl': 'Received 订单-2048'})
        if 'test/choices.xl' in metadata['coverage']['tests']:
            cases.update({'test/choices.xl': 'ImGui choice getters ok',
                          'test/choice_input.xl': 'ImGui choice input ok',
                          'test/choice_lifetime.xl': 'ImGui choice recovery ok',
                          'examples/product_picker.xl': 'Lighting-10042'})
        if 'test/draw_hooks.xl' in metadata['coverage']['tests']:
            cases.update({'test/draw_hooks.xl': 'ImGui ordered markers and copied IDs ok',
                          'test/draw_hook_errors.xl': 'ImGui marker guards, cancellation and retry ok',
                          'examples/draw_timeline.xl': 'Packing list body uses more triangles than its heading'})
        if 'test/desktop_hooks.xl' in metadata['coverage']['tests']:
            cases.update({'test/desktop_hooks.xl': 'ImGui OpenGL marker samples, failure and recovery ok',
                          'examples/zone_capture.xl': 'Aisle 2 changed from clear to closed'})
        if 'test/canvas.xl' in metadata['coverage']['tests']:
            cases.update({'test/canvas.xl': 'ImGui clipped canvas meshes and local coordinates ok',
                          'test/canvas_limits.xl': 'ImGui canvas validation and exception recovery ok',
                          'examples/loading_bay.xl': 'Gate 3 to dock B, 4 segments around one obstacle'})
        if 'test/desktop_canvas.xl' in metadata['coverage']['tests']:
            cases.update({'test/desktop_canvas.xl': 'ImGui OpenGL concave fill and canvas clipping ok',
                          'examples/bay_preview.xl': 'ImGui direct route and detour ok'})
        if 'test/draw_textures.xl' in metadata['coverage']['tests']:
            cases.update({'test/draw_textures.xl': 'ImGui atlas snapshot and external texture IDs ok',
                          'test/texture_limits.xl': 'ImGui texture copy limits and recovery ok',
                          'examples/packing_proof.xl': 'Packing label N12-0042 has 8 inked glyphs'})
        if 'test/desktop_textures.xl' in metadata['coverage']['tests']:
            cases['test/desktop_textures.xl'] = 'ImGui managed atlas and OpenGL texture IDs ok'
        if 'test/draw_mesh.xl' in metadata['coverage']['tests']:
            cases.update({'examples/lane_pick.xl': 'Picked express lane',
                          'test/draw_mesh.xl': 'ImGui independent vertex and index buffers ok',
                          'test/mesh_bounds.xl': 'ImGui mesh lifetime and index guards ok'})
        if 'test/draw_commands.xl' in metadata['coverage']['tests']:
            cases.update({'test/draw_commands.xl': 'ImGui scaled command snapshots ok',
                          'test/draw_bounds.xl': 'ImGui command bounds and lifetime ok',
                          'examples/label_clip.xl': 'Label clip 320x90 at 24,40'})
        if 'test/fonts.xl' in metadata['coverage']['tests']:
            cases.update({'test/fonts.xl': 'ImGui built-in font sizes ok',
                          'test/font_lifetime.xl': 'ImGui font scope lifetime ok',
                          'test/font_remove.xl': 'ImGui font removal and rebuild ok',
                          'examples/price_fit.xl': 'Price label $1,249.95 at 26 px'})
        if 'test/glyph_ranges.xl' in metadata['coverage']['tests']:
            cases.update({'test/glyph_ranges.xl': 'ImGui glyph ranges and dynamic selection ok',
                          'test/glyph_range_errors.xl': 'ImGui glyph range validation and rollback ok',
                          'examples/aisle_sign.xl': 'A and C use the sign face'})
        if 'test/font_faces.xl' in metadata['coverage']['tests']:
            cases.update({'test/font_faces.xl': 'ImGui collection faces and exclusions ok',
                          'test/font_faces_errors.xl': 'ImGui collection rollback ok',
                          'examples/zone_sign.xl': 'Signs A B C and aisle numbers ready'})
        if 'test/desktop_pixels.xl' in metadata['coverage']['tests']:
            cases.update({'test/desktop_pixels.xl': 'ImGui RGBA rows and retained pixels ok',
                          'test/desktop_pixels_errors.xl': 'ImGui framebuffer bounds and frame guards ok',
                          'examples/inspection_sample.xl': 'Inspection sample retained green above red'})
        if 'test/desktop_regions.xl' in metadata['coverage']['tests']:
            cases.update({'test/desktop_regions.xl': 'ImGui atlas region pixels ok',
                          'test/desktop_region_input.xl': 'ImGui atlas button targeting ok',
                          'test/desktop_region_errors.xl': 'ImGui atlas region lifetime ok',
                          'examples/icon_strip.xl': 'ImGui packing list arrows ok'})
        if 'test/desktop_image.xl' in metadata['coverage']['tests']:
            cases.update({'test/desktop_image.xl': 'ImGui RGBA pixels ok',
                          'test/desktop_image_lifetime.xl': 'ImGui desktop image lifetime ok',
                          'examples/route_heatmap.xl': 'ImGui lane heatmap ok'})
        if 'test/desktop_font_faces.xl' in metadata['coverage']['tests']:
            cases['test/desktop_font_faces.xl'] = 'ImGui desktop collection pixels ok'
        if 'test/font_stack.xl' in metadata['coverage']['tests']:
            cases.update({'test/font_stack.xl': 'ImGui ordered font sources ok',
                          'test/font_stack_errors.xl': 'ImGui font stack rollback ok',
                          'examples/bin_label.xl': 'Shelf labels A-17 through D-17 ready'})
        if 'test/font_data.xl' in metadata['coverage']['tests']:
            cases.update({'test/font_data.xl': 'ImGui font bytes and coverage ok',
                          'test/font_data_errors.xl': 'ImGui font input checks ok',
                          'test/font_data_remove.xl': 'ImGui font data removal ok',
                          'examples/zone_font.xl': 'Zone font covers A B C, missing D'})
        if 'test/desktop_font_stack.xl' in metadata['coverage']['tests']:
            cases['test/desktop_font_stack.xl'] = 'ImGui desktop font merge order ok'
        if 'test/desktop_font_data.xl' in metadata['coverage']['tests']:
            cases['test/desktop_font_data.xl'] = 'ImGui desktop custom glyph pixels ok'
        if 'test/desktop_fonts.xl' in metadata['coverage']['tests']:
            cases['test/desktop_fonts.xl'] = 'ImGui desktop font pixels ok'
        if 'test/desktop_clip.xl' in metadata['coverage']['tests']:
            cases['test/desktop_clip.xl'] = 'ImGui scissor pixels ok'
        if 'test/selection.xl' in metadata['coverage']['tests']:
            cases.update({'test/selection.xl': 'ImGui clipped selection ok',
                          'test/selection_input.xl': 'ImGui selection shortcuts ok',
                          'test/selection_lifetime.xl': 'ImGui selection recovery ok',
                          'examples/shipping_labels.xl': '3 orders, 6 labels'})
        if 'test/gamepad.xl' in metadata['coverage']['tests']:
            cases.update({'test/gamepad.xl': 'ImGui gamepad axes ok',
                          'test/gamepad_errors.xl': 'ImGui gamepad guards ok',
                          'test/gamepad_focus.xl': 'ImGui gamepad navigation ok',
                          'examples/controller_monitor.xl': 'Steering 50%, throttle 75%'})
        if 'test/drag_input.xl' in metadata['coverage']['tests']:
            cases.update({'test/drag_input.xl': 'ImGui drop delivery ok',
                          'test/drag_lifetime.xl': 'ImGui drop recovery ok'})
        if 'examples/dispatch_board.xl' in metadata['coverage']['tests']:
            cases['examples/dispatch_board.xl'] = 'ImGui dispatch board ok'
        if 'examples/dispatch.xl' in metadata['coverage']['tests']:
            cases['examples/dispatch.xl'] = 'ImGui dispatch ok'
        if 'test/constraints.xl' in metadata['coverage']['tests']:
            cases.update({'test/constraints.xl': 'ImGui window sizing ok',
                          'test/constraint_lifetime.xl': 'ImGui sizing lifetime ok',
                          'examples/preview_size.xl': 'Preview 480 x 270'})
        if 'test/text_dynamic.xl' in metadata['coverage']['tests']:
            cases.update({'test/text_dynamic.xl': 'ImGui dynamic edit events ok',
                          'test/text_growth.xl': 'ImGui automatic text growth ok',
                          'examples/work_note.xl': 'Packing checklist expanded'})
        if 'examples/palette.xl' in metadata['coverage']['tests']:
            cases['examples/palette.xl'] = 'ImGui palette ok'
        if 'examples/replenishment.xl' in metadata['coverage']['tests']:
            cases['examples/replenishment.xl'] = 'ImGui replenishment ok'
        if 'examples/desktop.xl' in metadata['coverage']['tests']:
            cases.update({'examples/desktop.xl': 'ImGui desktop ok', 'test/desktop.xl': 'ImGui desktop lifecycle ok'})
        public_headers = [package / 'include' / name
                          for name in ('imgui_binding_abi.h', 'imgui_widgets.h', 'dcimgui.h', 'imconfig.h')]
    if args.name == 'glad' and 'examples/triangle.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/triangle.xl': 'GLAD triangle ok',
                 'test/buffers.xl': 'GLAD shared buffers and sync ok',
                 'test/resolver.xl': 'GLAD resolver ok',
                 'test/memory.xl': 'GLAD client memory ok',
                 'test/lifetime.xl': 'GLAD dispatch lifetime ok'}
        if 'test/render_texture.xl' in metadata['coverage']['tests']:
            cases.update({'test/render_texture.xl': 'GLAD render texture pixels and bindings ok',
                          'test/render_texture_nesting.xl': 'GLAD nested mip passes and context recovery ok',
                          'test/render_texture_errors.xl': 'GLAD texture pass validation and retry ok',
                          'examples/aisle_preview.xl': '2 aisles open, 1 reserved, window unchanged'})
        if 'test/compute_state.xl' in metadata['coverage']['tests']:
            cases['test/compute_state.xl'] = 'GLAD geometry pixels and active programs ok'
        if 'test/compute_program.xl' in metadata['coverage']['tests']:
            cases.update({'test/compute_program.xl': 'GLAD separate units, geometry and tessellation ok',
                          'test/compute_errors.xl': 'GLAD per-unit logs, mixed link failure and retry ok',
                          'examples/tote_totals.xl': '4 totes packed, 50 parts ready'})
        if 'test/texture_region.xl' in metadata['coverage']['tests']:
            cases.update({'test/texture_region.xl': 'GLAD bounded texture region, mip rows and ownership ok',
                          'test/texture_region_state.xl': 'GLAD region pack state and split framebuffers ok',
                          'test/texture_region_errors.xl': 'GLAD texture region bounds and retry ok',
                          'examples/inspect_slot.xl': 'C1 packed, 4 bytes read from a 48-byte shelf'})
        if 'test/mapped_bytes.xl' in metadata['coverage']['tests']:
            cases.update({'test/mapped_bytes.xl': 'GLAD mapped bytes and copy bindings ok',
                          'test/mapped_errors.xl': 'GLAD mapped range guards and recovery ok',
                          'examples/lane_buffer.xl': 'Middle lane blocked, outer lanes still green'})
        if 'test/uniform_blocks.xl' in metadata['coverage']['tests']:
            cases.update({'test/uniform_blocks.xl': 'GLAD uniform offsets, strides and block bindings ok',
                          'test/uniform_block_errors.xl': 'GLAD uniform block budgets and cleanup ok',
                          'examples/status_palette.xl': 'Station A ready in green, station B stopped in red'})
        if 'test/program_inputs.xl' in metadata['coverage']['tests']:
            cases.update({'test/program_inputs.xl': 'GLAD active input snapshots ok',
                          'test/program_input_errors.xl': 'GLAD reflection budgets and link state ok',
                          'examples/material_check.xl': 'Rejected scalar tint, previous material still green'})
        if 'test/program_build.xl' in metadata['coverage']['tests']:
            cases.update({'test/program_build.xl': 'GLAD linked program ownership ok',
                          'test/program_errors.xl': 'GLAD shader diagnostics and link recovery ok',
                          'examples/program_reload.xl': 'Previous shader retained, status light green'})
        if 'test/texture_read.xl' in metadata['coverage']['tests']:
            cases.update({'test/texture_read.xl': 'GLAD retained texture readback and pack state ok',
                          'test/texture_limits.xl': 'GLAD texture levels limits and recovery ok',
                          'examples/atlas_preview.xl': 'Shelf preview 2 bins, 8 bytes'})
        if 'test/texture_update.xl' in metadata['coverage']['tests']:
            cases.update({'test/texture_update.xl': 'GLAD texture patches and unpack state ok',
                          'test/texture_update_errors.xl': 'GLAD invalid texture patches leave pixels intact',
                          'examples/dock_lights.xl': 'Dock A2 ready, A3 hold, 6 unchanged'})
        if 'test/upload_rgba.xl' in metadata['coverage']['tests']:
            cases.update({'test/upload_rgba.xl': 'GLAD texture upload and unpack state ok',
                          'test/upload_errors.xl': 'GLAD texture size checks and recovery ok',
                          'examples/pick_grid.xl': 'Picking grid 2 ready, 1 hold, 1 vacant'})
        if 'test/read_back.xl' in metadata['coverage']['tests']:
            cases.update({'test/read_back.xl': 'GLAD capture and pack state ok',
                          'test/read_back_errors.xl': 'GLAD capture validation and recovery ok',
                          'examples/label_preview.xl': 'Label verified 40 dark pixels'})
        if 'test/command_inventory.xl' in metadata['coverage']['tests']:
            cases.update({'examples/renderer_plan.xl': 'Renderer SDK inventory ready',
                          'test/command_inventory.xl': 'GLAD command inventory ok'})
        if 'test/owner_thread.xl' in metadata['coverage']['tests']:
            cases.update({'examples/shelf_map.xl': 'Shelf map ready, 136 occupied tiles of 256',
                          'test/owner_thread.xl': 'GLAD owner thread ok',
                          'test/retire.xl': 'GLAD deferred destruction ok'})
        if metadata['native']['glad']['api'] == 'gl:compatibility=4.6':
            cases.update({'test/compatibility.xl': 'GLAD profile isolation ok',
                          'examples/rack_signal.xl': 'Rack 7 needs replenishment'})
        if metadata['native']['glad']['api'] in ('gl:core=4.6', 'gl:compatibility=4.6'):
            cases.update({'examples/compute.xl': 'GLAD compute ok', 'examples/debug_log.xl': 'GLAD debug log ok',
                          'test/core4.xl': 'GLAD core versions ok'})
            if 'examples/frame_budget.xl' in metadata['coverage']['tests']:
                cases['examples/frame_budget.xl'] = 'Late frames 2 and 4'
            if 'test/debug_queue.xl' in metadata['coverage']['tests']:
                cases.update({'examples/debug_events.xl': 'GLAD debug events ok',
                              'test/debug_queue.xl': 'GLAD debug queue ok',
                              'test/debug_lifetime.xl': 'GLAD debug lifetime ok'})
        if 'test/catalog.xl' in metadata['coverage']['tests']:
            cases.update({'test/catalog.xl': 'GLAD extension catalog ok',
                          'examples/texture_budget.xl': 'GLAD texture budget ok',
                          'examples/driver_features.xl': 'GLAD driver features ok'})
        if 'test/extensions.xl' in metadata['coverage']['tests']:
            cases.update({'examples/texture_quality.xl': 'GLAD texture quality ok',
                          'test/extensions.xl': 'GLAD extensions ok',
                          'test/residency.xl': 'GLAD bindless availability ok'})
        public_headers = [package / 'include' / name
                          for name in ('glad_binding_abi.h', 'glad/gl.h', 'KHR/khrplatform.h')]
    bulk_cases = {}
    direct_cases = {}
    if args.name == 'mysql' and 'test/prepared.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/prepared_query.xl': 'MySQL prepared query ok',
                 'test/prepared.xl': 'MySQL prepared parameters and results ok',
                 'test/statement_attributes.xl': 'MySQL statement attributes ok',
                 'test/transactions.xl': 'MySQL transactions and connection state ok',
                 'test/statement_lifetime.xl': 'MySQL statement lifetime ok'}
        if 'test/rows.xl' in metadata['coverage']['tests']:
            cases.update({'examples/read_pages.xl': 'MySQL report pages ok',
                          'test/rows.xl': 'MySQL streaming and buffered rows ok',
                          'test/session_changes.xl': 'MySQL session changes ok'})
        if 'test/query_text.xl' in metadata['coverage']['tests']:
            cases.update({'test/query_text.xl': 'MySQL text query snapshots ok',
                          'test/async_query_text.xl': 'MySQL asynchronous text query groups ok',
                          'examples/carton_plan.xl': 'A17 x 3, B21 x 2'})
        if 'test/process_list.xl' in metadata['coverage']['tests']:
            cases.update({'test/process_list.xl': 'MySQL session list snapshots ok',
                          'test/process_busy.xl': 'MySQL session list guards ok',
                          'examples/session_visibility.xl': 'Current session visible'})
        if 'test/row_pages.xl' in metadata['coverage']['tests']:
            cases.update({'examples/shipment_pages.xl': '2 sheets A17 B21 / C04',
                          'test/row_pages.xl': 'MySQL pages and input completion ok',
                          'test/row_page_groups.xl': 'MySQL page group boundaries ok'})
        if 'test/async.xl' in metadata['coverage']['tests']:
            cases.update({'examples/async_reports.xl': 'MySQL concurrent reports ok',
                          'test/async.xl': 'MySQL async queries and controls ok',
                          'test/async_lifetime.xl': 'MySQL async lifetime ok'})
        if 'test/async_stream.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stream_report.xl': '512 rows, 262656 bytes, largest 1024',
                          'test/async_stream.xl': 'MySQL async rows ok'})
        if 'test/async_statement.xl' in metadata['coverage']['tests']:
            cases.update({'examples/async_restock.xl': 'pens 3\nclips 8\nMySQL restock list ok',
                          'test/async_statement.xl': 'MySQL async statement ok',
                          'test/async_statement_lifetime.xl': 'MySQL async statement lifetime ok'})
        if 'test/bulk.xl' in metadata['coverage']['tests']:
            bulk_cases = {'test/bulk.xl': 'MySQL bulk parameters ok',
                          'test/bulk_errors.xl': 'MySQL bulk recovery ok',
                          'examples/bulk_stock.xl': 'clips 50\npens 18'}
            if 'test/async_bulk.xl' in metadata['coverage']['tests']:
                bulk_cases.update({'examples/async_arrivals.xl': 'A 16\nB 4',
                                   'test/async_bulk.xl': 'MySQL async bulk parameters ok',
                                   'test/async_bulk_errors.xl': 'MySQL async bulk recovery ok'})
            if 'examples/sensor_rows.xl' in metadata['coverage']['tests']:
                bulk_cases['examples/sensor_rows.xl'] = 'A 22 2\nzone-2 14 0'
            cases.update(bulk_cases)
        if 'test/async_named.xl' in metadata['coverage']['tests']:
            cases.update({'test/async_named.xl': 'MySQL named statements ok',
                          'test/async_named_results.xl': 'MySQL named result switching ok',
                          'examples/async_pick.xl': 'Reserved 7\nRemaining 3\nInsufficient stock for 5\nRemaining 3'})
        if 'test/catalog.xl' in metadata['coverage']['tests']:
            cases.update({'examples/check_import.xl': 'Default shipping unit box',
                          'test/catalog.xl': 'MySQL catalog snapshots ok',
                          'test/catalog_errors.xl': 'MySQL catalog errors ok'})
        if 'test/binlog_changes.xl' in metadata['coverage']['tests'] and os.environ.get('XLANG_MYSQL_BINLOG_ROWS') == '1':
            if not os.environ.get('XLANG_MYSQL_BINLOG_FILE') or not os.environ.get('XLANG_MYSQL_REPLICA_ID'):
                parser.error('The row fixture needs a binlog filename and replica ID')
            cases.update({'test/binlog_table.xl': 'MySQL binlog exact table selection ok',
                          'test/binlog_changes.xl': 'MySQL binlog insert, update and delete images ok',
                          'test/binlog_changes_failure.xl': 'MySQL binlog unsupported table closes stream ok',
                          'examples/shipment_changes.xl': 'Shipment changes 4 net units 4'})
        if 'test/binlog_idle.xl' in metadata['coverage']['tests']:
            cases['test/binlog_idle.xl'] = 'MySQL binlog preflight preserves SQL handles ok'
            if os.environ.get('XLANG_MYSQL_BINLOG_FILE'):
                cases.update({'test/binlog_stream.xl': 'MySQL live binlog changes, XID and EOF ok',
                              'test/binlog_fault.xl': 'MySQL binlog server error and early close ok',
                              'examples/watch_commits.xl': 'Order log contains commits'})
        if 'test/plugin_register.xl' in metadata['coverage']['tests']:
            cases.update({'test/plugin_register.xl': 'MySQL plugin provider paths and missing module ok',
                          'examples/terminal_plugins.xl': 'Terminal ready pvio_socket tracing off'})
        if 'test/plugin_info.xl' in metadata['coverage']['tests']:
            cases.update({'test/plugin_info.xl': 'MySQL client plugin snapshots ok',
                          'test/plugin_errors.xl': 'MySQL client plugin name, type and directory guards ok',
                          'test/plugin_load.xl': 'MySQL client plugin duplicate load and retry ok',
                          'examples/socket_driver.xl': 'Shipping terminal socket driver pvio_socket 1.0.0'})
        if 'test/binlog_file.xl' in metadata['coverage']['tests']:
            cases.update({'test/binlog_file.xl': 'MySQL archive file and memory events agree',
                          'test/binlog_file_errors.xl': 'MySQL archive bounds, checksums and retry offsets ok',
                          'test/binlog_rotation.xl': 'MySQL rotation positions, names and CRC trailers ok',
                          'examples/archive_commits.xl': 'XID records 1 resume at 157'})
        if 'test/binlog_checksums.xl' in metadata['coverage']['tests']:
            cases.update({'test/binlog_checksums.xl': 'MySQL v4 binlog CRC32 modes and offsets ok',
                          'test/binlog_corruption.xl': 'MySQL binlog bad events preserve the cursor ok',
                          'examples/audit_orders.xl': 'Verified order commits 1 resume at 157'})
        if 'test/binlog_events.xl' in metadata['coverage']['tests']:
            cases.update({'test/binlog_events.xl': 'MySQL binlog frames and SDK checkpoints ok',
                          'test/binlog_errors.xl': 'MySQL binlog truncation and checkpoint guards ok',
                          'examples/resume_orders.xl': 'Order log orders.000012 resumes at 58'})
        if 'test/dynamic_cells.xl' in metadata['coverage']['tests']:
            cases.update({'test/dynamic_cells.xl': 'MySQL dynamic cell ownership ok',
                          'test/dynamic_sql.xl': 'MySQL dynamic prepared bindings ok',
                          'examples/restock_card.xl': 'Restocked B17 to 21'})
        if 'test/dynamic_columns.xl' in metadata['coverage']['tests']:
            cases.update({'test/dynamic_columns.xl': 'MySQL dynamic column platform and batches ok',
                          'test/dynamic_errors.xl': 'MySQL dynamic column failure atomicity ok',
                          'test/dynamic_types.xl': 'MySQL dynamic column values and conversion ok',
                          'examples/parcel_labels.xl': 'Parcel B5 23 units 2 cartons'})
        if 'test/thread_scope.xl' in metadata['coverage']['tests']:
            cases.update({'test/thread_scope.xl': 'MySQL thread scope isolation ok',
                          'test/thread_errors.xl': 'MySQL driver thread failure and retry ok',
                          'examples/label_workers.xl': 'Label limits 240 local 60 international'})
        if 'test/metrics.xl' in metadata['coverage']['tests']:
            cases.update({'test/metrics.xl': 'MySQL connection metrics ok',
                          'test/async_metrics.xl': 'MySQL asynchronous metrics ok',
                          'examples/driver_profile.xl': '64 labels fit the initial client buffer',
                          'examples/query_budget.xl': 'Slip size query fits 1 KiB'})
        if 'test/conversion.xl' in metadata['coverage']['tests']:
            cases.update({'test/conversion.xl': 'MySQL charset conversion and default escapes ok',
                          'test/conversion_errors.xl': 'MySQL charset conversion errors ok',
                          'test/escape_mode.xl': 'MySQL session escape modes ok',
                          'examples/print_label.xl': "O'Brien \\ 机架 7"})
        if 'test/charsets.xl' in metadata['coverage']['tests']:
            cases.update({'test/charsets.xl': 'MySQL character sets ok',
                          'test/session_info.xl': 'MySQL session info ok',
                          'examples/label_payload.xl': '32 labels, 128 bytes each, marker 00E7AC94'})
        if 'test/connection_attributes.xl' in metadata['coverage']['tests']:
            cases.update({'test/connection_attributes.xl': 'MySQL attribute snapshots ok',
                          'test/attribute_errors.xl': 'MySQL attribute guards ok',
                          'test/attribute_sessions.xl': 'MySQL session attributes ok',
                          'examples/batch_tags.xl': 'Receiving B-14\nPacking B-15'})
        if 'test/local_policy.xl' in metadata['coverage']['tests']:
            cases.update({'test/local_policy.xl': 'MySQL local file policy and scoped readers ok',
                          'test/async_local_policy.xl': 'MySQL async local file policy and idle checks ok',
                          'examples/intake_gate.xl': '2 receipts accepted, 17 units, local files blocked'})
        if 'test/local_chunks.xl' in metadata['coverage']['tests']:
            cases.update({'test/local_chunks.xl': 'MySQL local stream boundaries and statement reuse ok',
                          'test/local_chunk_errors.xl': 'MySQL local stream errors and recovery ok',
                          'examples/crate_feed.xl': '3 crates received, 21 units'})
        if 'test/local_input.xl' in metadata['coverage']['tests']:
            cases.update({'test/local_input.xl': 'MySQL counted local input and reuse ok',
                          'test/local_input_errors.xl': 'MySQL local input rejection and recovery ok',
                          'examples/inbound_csv.xl': 'AV-10 13\nAV-12 4'})
        if 'test/multi_switch.xl' in metadata['coverage']['tests']:
            cases.update({'test/multi_switch.xl': 'MySQL multi-statement switch ok',
                          'test/async_multi_switch.xl': 'MySQL asynchronous multi-statement switch ok',
                          'test/async_catalog.xl': 'MySQL asynchronous catalog snapshots ok',
                          'examples/delivery_columns.xl': 'Delivery import ready for 3 columns'})
        if 'test/async_cancel.xl' in metadata['coverage']['tests']:
            cases.update({'test/async_cancel.xl': 'MySQL asynchronous cancellation ok',
                          'examples/stock_preview.xl': 'Cached availability 42'})
        if 'test/async_pending.xl' in metadata['coverage']['tests']:
            cases.update({'test/async_pending.xl': 'MySQL asynchronous split query ok',
                          'test/async_pending_close.xl': 'MySQL asynchronous pending close ok',
                          'examples/async_warehouse.xl': 'Ready to dispatch 42'})
        if 'test/pending_query.xl' in metadata['coverage']['tests']:
            cases.update({'test/pending_query.xl': 'MySQL split query ok',
                          'test/pending_lifetime.xl': 'MySQL pending lifetime ok',
                          'examples/warehouse_totals.xl': 'North 19 South 23 total 42'})
        if 'test/field_length.xl' in metadata['coverage']['tests']:
            cases.update({'test/field_length.xl': 'MySQL field header widths and text rows ok',
                          'test/field_bounds.xl': 'MySQL incomplete field and row bounds ok',
                          'examples/pick_ticket.xl': 'A17 24 units no note'})
        if 'test/reconnect.xl' in metadata['coverage']['tests']:
            cases.update({'test/reconnect.xl': 'MySQL explicit reconnect and new session ok',
                          'test/reconnect_busy.xl': 'MySQL reconnect transaction and result guards ok',
                          'examples/shift_change.xl': 'New shift 8 cartons'})
        if 'test/tls_options.xl' in metadata['coverage']['tests']:
            cases.update({'test/tls_options.xl': 'MySQL TLS options and TCP guards ok',
                          'test/tls_connection.xl': 'MySQL TLS negotiation and trust file checks ok',
                          'examples/dock_health.xl': 'Dispatch database ready over TLS'})
        if 'test/change_user.xl' in metadata['coverage']['tests']:
            cases.update({'test/change_user.xl': 'MySQL user switch and session guards ok',
                          'test/async_change_user.xl': 'MySQL async user switch and pending guards ok',
                          'examples/counter_handoff.xl': 'Next operator 5 items'})
        if 'test/maintenance.xl' in metadata['coverage']['tests']:
            cases.update({'test/maintenance.xl': 'MySQL maintenance command guards and recovery ok',
                          'test/async_maintenance.xl': 'MySQL asynchronous maintenance and recovery ok',
                          'examples/service_report.xl': 'Server statistics ready'})
        if 'test/reset_connection.xl' in metadata['coverage']['tests']:
            cases.update({'test/reset_connection.xl': 'MySQL reset and statistics ok',
                          'test/async_reset_connection.xl': 'MySQL async reset and statistics ok',
                          'examples/dispatch_session.xl': 'Dispatch batch cleared'})
        if 'test/direct.xl' in metadata['coverage']['tests']:
            direct_cases = {'test/direct.xl': 'MySQL direct parameters and errors ok',
                            'test/statement_fields.xl': 'MySQL prepared result metadata ok',
                            'examples/freight_quote.xl': 'West 4 parcels, freight 19'}
            cases.update(direct_cases)
        if 'test/prepared_rows.xl' in metadata['coverage']['tests']:
            cases.update({'test/prepared_rows.xl': 'MySQL prepared row positioning ok',
                          'test/prepared_rows_lifetime.xl': 'MySQL prepared cursor ownership ok',
                          'examples/compare_offers.xl': 'Best North ceiling 16 backup West'})
        public_headers = [package / 'include/mysql_binding_abi.h']
        if 'test/plugin_register.xl' in metadata['coverage']['tests']:
            public_headers.append(package / 'include/mysql_client_plugins.h')
        if os.environ.get('XLANG_MYSQL_PROCEDURES') == '1':
            cases = {**cases, 'test/procedures.xl': 'MySQL stored procedure results ok'}
            if 'test/direct_groups.xl' in metadata['coverage']['tests']:
                cases['test/direct_groups.xl'] = 'MySQL direct result groups ok'
            if 'test/prepared_rows_groups.xl' in metadata['coverage']['tests']:
                cases['test/prepared_rows_groups.xl'] = 'MySQL prepared cursor groups ok'
            if 'test/rows.xl' in metadata['coverage']['tests']:
                cases['test/multiple.xl'] = 'MySQL multiple result sets ok'
            if 'test/async_pending_groups.xl' in metadata['coverage']['tests']:
                cases['test/async_pending_groups.xl'] = 'MySQL asynchronous split groups ok'
            if 'test/pending_groups.xl' in metadata['coverage']['tests']:
                cases['test/pending_groups.xl'] = 'MySQL pending result groups ok'
            if 'test/async.xl' in metadata['coverage']['tests']:
                cases['test/async_multiple.xl'] = 'MySQL async result groups ok'
            if 'test/async_stream.xl' in metadata['coverage']['tests']:
                cases['test/async_stream_groups.xl'] = 'MySQL async stream groups ok'
            if 'test/async_statement.xl' in metadata['coverage']['tests']:
                cases['test/async_statement_groups.xl'] = 'MySQL async statement groups ok'
    if args.mysql_maintenance_only:
        names = ('test/maintenance.xl', 'test/async_maintenance.xl')
        if not set(names) <= cases.keys():
            parser.error('This package does not include the maintenance cases')
        cases = {key: cases[key] for key in names}
    if args.mysql_metrics_only:
        names = ('test/metrics.xl', 'test/async_metrics.xl',
                 'examples/driver_profile.xl', 'examples/query_budget.xl')
        if not set(names) <= cases.keys():
            parser.error('This package does not include the metrics cases')
        cases = {key: cases[key] for key in names}
    if args.mysql_encoding_only:
        names = ('test/conversion.xl', 'test/conversion_errors.xl',
                 'test/escape_mode.xl', 'examples/print_label.xl')
        if not set(names) <= cases.keys():
            parser.error('This package does not include the charset conversion cases')
        cases = {key: cases[key] for key in names}
    if args.mysql_attributes_only:
        names = ('test/connection_attributes.xl', 'test/attribute_errors.xl',
                 'test/attribute_sessions.xl', 'examples/batch_tags.xl')
        if not set(names) <= cases.keys():
            parser.error('This package does not include the connection attribute cases')
        cases = {key: cases[key] for key in names}
    if args.mysql_local_only:
        if 'test/local_input.xl' not in cases:
            parser.error('The package has no local input cases')
        selected = ['test/local_input.xl', 'test/local_input_errors.xl', 'examples/inbound_csv.xl']
        if 'test/local_policy.xl' in cases:
            selected.extend(['test/local_policy.xl', 'test/async_local_policy.xl', 'examples/intake_gate.xl'])
        if 'test/local_chunks.xl' in cases:
            selected.extend(['test/local_chunks.xl', 'test/local_chunk_errors.xl', 'examples/crate_feed.xl'])
        cases = {key: cases[key] for key in selected}
    if args.mysql_pending_only:
        if 'test/pending_query.xl' not in cases:
            parser.error('The package has no split query cases')
        selected = ['test/pending_query.xl', 'test/pending_lifetime.xl', 'examples/warehouse_totals.xl']
        if 'test/async_pending.xl' in cases:
            selected.extend(('test/async_pending.xl', 'test/async_pending_close.xl', 'examples/async_warehouse.xl'))
        if 'test/async_cancel.xl' in cases:
            selected.extend(('test/async_cancel.xl', 'examples/stock_preview.xl'))
        if 'test/change_user.xl' in cases:
            selected.extend(('test/change_user.xl', 'test/async_change_user.xl', 'examples/counter_handoff.xl'))
        if 'test/reconnect.xl' in cases:
            selected.extend(('test/reconnect.xl', 'test/reconnect_busy.xl', 'examples/shift_change.xl'))
        if 'test/query_text.xl' in cases:
            selected.extend(('test/query_text.xl', 'test/async_query_text.xl', 'examples/carton_plan.xl'))
        if 'test/process_list.xl' in cases:
            selected.extend(('test/process_list.xl', 'test/process_busy.xl', 'examples/session_visibility.xl'))
        if 'test/row_pages.xl' in cases:
            selected.extend(('test/row_pages.xl', 'test/row_page_groups.xl', 'examples/shipment_pages.xl'))
        if 'test/multi_switch.xl' in cases:
            selected.extend(('test/multi_switch.xl', 'test/async_multi_switch.xl', 'test/async_catalog.xl',
                             'examples/delivery_columns.xl'))
        cases = {key: cases[key] for key in selected}
    if args.mysql_direct_only:
        if not direct_cases:
            parser.error('The package has no MySQL direct cases')
        cases = direct_cases
    if args.mysql_bulk_only:
        if not bulk_cases:
            parser.error('The package has no MySQL bulk cases')
        cases = bulk_cases
    if args.mysql_tls_only:
        if 'test/tls_options.xl' not in cases:
            parser.error('The package has no MySQL TLS cases')
        cases = {key: cases[key] for key in ('test/tls_options.xl', 'test/tls_connection.xl',
                                             'examples/dock_health.xl')}
    if args.name == 'mysql' and 'test/tls_connection.xl' in cases:
        ca = Path(os.environ.get('XLANG_MYSQL_TLS_CA', ''))
        if not ca.is_absolute() or not ca.is_file():
            parser.error('Set XLANG_MYSQL_TLS_CA to the absolute path of the test server CA file')
        other = os.environ.get('XLANG_MYSQL_TLS_OTHER_CA')
        if other and (not Path(other).is_absolute() or not Path(other).is_file()):
            parser.error('Use an absolute file path for XLANG_MYSQL_TLS_OTHER_CA')
    if args.name == 'rabbitmq':
        coverage = metadata.get('coverage', {}).get('tests', [])
        if 'test/connect_options.xl' in coverage:
            cases = {**cases, 'test/connect_options.xl': 'RabbitMQ connection options and properties ok'}
        if 'test/tls.xl' in coverage:
            for key in ('XLANG_RABBIT_TLS_PORT', 'XLANG_RABBIT_TLS_FIXTURE', 'XLANG_RABBIT_TLS_KEY_PASSWORD'):
                if not os.environ.get(key):
                    parser.error(f'Set {key} for the RabbitMQ mutual TLS test service')
            cases = {**cases, 'examples/tls.xl': 'RabbitMQ TLS example ok',
                     'test/tls.xl': 'RabbitMQ mutual TLS and certificate failures ok'}
        if 'test/uri.xl' in coverage:
            cases = {**cases, 'examples/uri.xl': 'RabbitMQ URI and graceful shutdown example ok',
                     'test/uri.xl': 'RabbitMQ URI parsing, timeout controls and graceful shutdown ok'}
        if 'test/wire.xl' in coverage:
            cases.update({'examples/decode_publish.xl': 'RabbitMQ publish record example ok',
                          'test/method_catalog.xl': 'RabbitMQ 66 method and 8 property layouts ok',
                          'test/wire.xl': 'RabbitMQ wire codec boundaries ok'})
            public_headers = sorted((package / 'include').glob('*.h'))
        if 'test/frames.xl' in coverage:
            cases.update({'examples/read_frames.xl': 'RabbitMQ message assembled',
                          'test/frames.xl': 'RabbitMQ frame snapshots ok',
                          'test/frame_errors.xl': 'RabbitMQ frame recovery ok'})
        if 'test/protocol_delivery.xl' in coverage:
            cases.update({'examples/protocol_inbox.xl': 'RabbitMQ temporary inbox ready',
                          'test/protocol_delivery.xl': 'RabbitMQ protocol delivery ok',
                          'test/protocol_errors.xl': 'RabbitMQ protocol error handling ok',
                          'test/protocol_envelope.xl': 'RabbitMQ protocol envelope ok'})
        if 'test/block_notices.xl' in coverage:
            cases.update({'test/block_notices.xl': 'RabbitMQ connection alarms and confirmations ok',
                          'examples/pause_orders.xl': 'Orders paused\nOrder 42 confirmed after recovery'})
        if 'test/confirmations.xl' in coverage:
            cases.update({'test/confirmations.xl': 'RabbitMQ grouped and out-of-order confirms ok',
                          'test/publisher_batch.xl': 'RabbitMQ publisher batch and returned deliveries ok',
                          'examples/dispatch_batch.xl': '3 accepted, 1 returned'})
        if 'test/tcp_ownership.xl' in coverage:
            cases.update({'test/tcp_ownership.xl': 'RabbitMQ TCP ownership ok',
                          'examples/check_broker.xl': 'Broker sent connection.start on channel 0'})
        if 'test/table_buffer.xl' in coverage:
            cases.update({'test/table_buffer.xl': 'RabbitMQ bounded table encoding ok',
                          'examples/parcel_headers.xl': 'N12 cold\nB07 regular\n2 parcels'})
        if 'test/handshake.xl' in coverage:
            cases.update({'test/handshake.xl': 'RabbitMQ staged handshake ok',
                          'test/flow.xl': 'RabbitMQ channel flow ok',
                          'examples/header_batch.xl': 'images retry at byte 27\njobs retry at byte 56\n2 retries',
                          'test/table_reader.xl': 'RabbitMQ table reader ok'})
        if 'test/status.xl' in coverage:
            cases.update({'test/status.xl': 'RabbitMQ status and version ok',
                          'test/terminal_failure.xl': 'RabbitMQ terminal failure snapshots ok',
                          'examples/queue_health.xl': 'Queue created and removed, connection available'})
        if 'test/update_secret.xl' in coverage:
            cases.update({'test/update_secret.xl': 'RabbitMQ connection updates ok',
                          'examples/renew_worker.xl': 'Worker renewed, 3 jobs pending'})
        if 'test/tls_controls.xl' in coverage:
            cases.update({'test/tls_controls.xl': 'RabbitMQ TLS control checks ok',
                          'examples/tls_preflight.xl': 'TLS policy ready for 2 services'})
        if 'test/uri_tls.xl' in coverage:
            cases = {**cases, 'test/uri_tls.xl': 'RabbitMQ amqps URI and transport selection ok'}
    if args.name == 'jieba' and 'test/dictionary.xl' in metadata.get('coverage', {}).get('tests', []):
        public_headers = [package / 'include/jieba_binding_abi.h']
        cases = {**cases, 'examples/dictionary.xl': 'Jieba dictionary example ok',
                 'test/dictionary.xl': 'Jieba dictionary weights, deletion and segmentation ok',
                 'test/graph.xl': 'Jieba dictionary graph and snapshots ok',
                 'test/dictionary_errors.xl': 'Jieba dictionary errors and lifetime ok'}
        if 'test/segments.xl' in metadata['coverage']['tests']:
            cases.update({'examples/segments.xl': 'Jieba shared segments example ok',
                          'test/model.xl': 'Jieba shared HMM model and atomic reload ok',
                          'test/segments.xl': 'Jieba independent and shared segmenters ok',
                          'test/unicode.xl': 'Jieba Unicode ranges and prefilter ok',
                          'test/extractors.xl': 'Jieba retained TF-IDF and TextRank ok',
                          'test/segment_errors.xl': 'Jieba model and segment failure paths ok',
                          'test/trie.xl': 'Jieba raw trie aliases and deletion ok'})
        if 'test/counted_text.xl' in metadata['coverage']['tests']:
            cases.update({'examples/index_text.xl': 'Jieba indexing ok',
                          'test/counted_text.xl': 'Jieba counted text ok'})
        if 'test/dictionary_views.xl' in metadata['coverage']['tests']:
            cases.update({'examples/taxonomy.xl': '鲜苹果\nApple\n台式机',
                          'test/dictionary_views.xl': 'Jieba counted dictionary ok'})
        if 'test/input_errors.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dictionary_review.xl': '3 entries, 2 tagged, 1 weighted',
                          'test/input.xl': 'Jieba input streams ok',
                          'test/input_errors.xl': 'Jieba input errors ok'})
        if 'test/word_ranges.xl' in metadata['coverage']['tests']:
            cases.update({'examples/highlights.xl': '长江大桥 / 南京市 / 长江',
                          'test/rune_bytes.xl': 'Jieba counted byte decoding ok',
                          'test/word_ranges.xl': 'Jieba range conversion ok'})
        if 'test/custom_tags.xl' in metadata['coverage']['tests']:
            cases.update({'test/custom_tags.xl': 'Jieba supplied words and counted labels ok',
                          'test/custom_tag_lifetime.xl': 'Jieba cutter reentry failure and closure ok',
                          'examples/scan_fields.xl': 'A-17 005 units n v'})
        if 'test/separators.xl' in metadata['coverage']['tests']:
            cases.update({'test/separators.xl': 'Jieba separator reset and isolation ok',
                          'examples/bin_code.xl': 'Aisle A17 slot 32, weight 17.32'})
        if 'test/chunk_input.xl' in metadata['coverage']['tests']:
            cases.update({'test/chunk_input.xl': 'Jieba lazy chunks and buffered model input ok',
                          'test/chunk_errors.xl': 'Jieba reader retry and reentry ok',
                          'examples/import_terms.xl': 'Loaded 2 dispatch terms'})
        if 'test/source_rows.xl' in metadata['coverage']['tests']:
            cases.update({'test/source_rows.xl': 'Jieba physical model rows and file reset ok',
                          'test/chunk_rows.xl': 'Jieba chunk retry keeps original row numbers ok',
                          'examples/intake_report.xl': 'Rejected row 3, loaded 2 terms'})
        if 'test/line_limit.xl' in metadata['coverage']['tests']:
            cases.update({'test/line_limit.xl': 'Jieba line byte limits and model rewind ok',
                          'test/chunk_limit.xl': 'Jieba bounded chunks stop early and recover ok',
                          'examples/term_intake.xl': 'Supplier terms accepted 2, oversized 1'})
        if 'test/retained_dictionary.xl' in metadata['coverage']['tests']:
            cases.update({'test/retained_dictionary.xl': 'Jieba retained dictionary readers ok',
                          'test/retained_dictionary_errors.xl': 'Jieba file and shared view guards ok',
                          'examples/dispatch_terms.xl': 'Dispatch 冷链直送 express indexed'})
        if 'test/word_edits.xl' in metadata['coverage']['tests']:
            cases.update({'test/word_edits.xl': 'Jieba word replacement and snapshots ok',
                          'examples/unit_labels.xl': 'A17 carton / B05 crate / C12 insulated'})
        if 'test/dictionary_refresh.xl' in metadata['coverage']['tests']:
            cases.update({'test/dictionary_refresh.xl': 'Jieba dictionary refresh and rollback ok',
                          'test/dictionary_cache.xl': 'Jieba cache path and simultaneous opens ok',
                          'examples/route_snapshot.xl': 'Active shift kept rush orders, next shift reloaded'})
        if 'test/trie_prune.xl' in metadata['coverage']['tests']:
            cases.update({'examples/route_rules.xl': '冷链专线 -> 华东干线 -> 全国干线',
                          'test/trie_prune.xl': 'Jieba prefix and sibling pruning ok',
                          'test/trie_depth.xl': 'Jieba deep trie release ok'})
        if 'test/frequency_errors.xl' in metadata['coverage']['tests']:
            cases.update({'examples/route_terms.xl': '冷链 / 配送 -> 冷链配送',
                          'test/frequency.xl': 'Jieba finite dictionary log weights ok',
                          'test/frequency_errors.xl': 'Jieba base and user frequency errors ok'})
        if 'test/idf_errors.xl' in metadata['coverage']['tests']:
            cases.update({'examples/ticket_keywords.xl': '超温报警 / 配送站点',
                          'test/idf_weights.xl': 'Jieba IDF frequency, duplicate and mean ok',
                          'test/idf_errors.xl': 'Jieba IDF rejection and retained extractor ok'})
        if 'test/weight_input.xl' in metadata['coverage']['tests']:
            cases.update({'examples/weight_update.xl': 'Cold chain weights updated',
                          'test/weight_input.xl': 'Jieba numeric weights ok',
                          'test/weight_reload.xl': 'Jieba weight rollback ok'})
        if 'test/diagnostics.xl' in metadata['coverage']['tests']:
            cases.update({'examples/search_trace.xl': JIEBA_SEARCH_TRACE,
                          'test/diagnostics.xl': 'Jieba diagnostic records ok'})
    if args.name == 'rocksdb' and 'test/rocksdb_columns.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/column_families.xl': 'RocksDB column families example ok',
                 'test/rocksdb_columns.xl': 'RocksDB column families, snapshots and writes ok'}
        public_headers = sorted((package / 'include').glob('*.h'))
        if 'test/rocksdb_secondary.xl' in metadata['coverage']['tests']:
            cases.update({'examples/read_replica.xl': 'RocksDB secondary report ok',
                          'test/rocksdb_secondary.xl': 'RocksDB secondary catch up ok',
                          'test/rocksdb_secondary_columns.xl': 'RocksDB secondary column families ok',
                          'test/rocksdb_ttl_columns.xl': 'RocksDB TTL column families ok'})
        if 'test/rocksdb_delimited_prefix.xl' in metadata['coverage']['tests']:
            cases.update({'examples/warehouse_scan.xl': 'Pending in west 2',
                          'test/rocksdb_delimited_prefix.xl': 'RocksDB prefix boundaries and transfer ok',
                          'test/rocksdb_prefix_scan.xl': 'RocksDB delimited scans and reopen ok'})
        if 'test/rocksdb_create_families.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dispatch_book.xl': 'Order 71 paid for Suzhou',
                          'test/rocksdb_create_families.xl': 'RocksDB batch families and names ok',
                          'test/rocksdb_partial_families.xl': 'RocksDB partial column creation ok'})
        if 'test/rocksdb_merge_values.xl' in metadata['coverage']['tests']:
            cases.update({'examples/parcel_route.xl': 'Parcel 17 received > sorted > shipped',
                          'test/rocksdb_merge_values.xl': 'RocksDB binary merge and reopen ok',
                          'test/rocksdb_merge_lifetime.xl': 'RocksDB merge snapshots and option lifetimes ok'})
        if 'test/rocksdb_admin.xl' in metadata['coverage']['tests']:
            cases.update({'examples/closing_stock.xl': 'Closing stock 24, current stock 21',
                          'test/rocksdb_admin.xl': 'RocksDB isolated checkpoint repair ok',
                          'test/rocksdb_range_files.xl': 'RocksDB flush and SST range maintenance ok'})
        if 'test/rocksdb_filter.xl' in metadata['coverage']['tests']:
            cases.update({'examples/prune_catalog.xl': 'Catalog 2 active, 1 expired, 1 price updated',
                          'test/rocksdb_filter.xl': 'RocksDB compaction filter rules ok',
                          'test/rocksdb_filter_lifetime.xl': 'RocksDB compaction filter ownership ok'})
        if 'test/rocksdb_cancel_background.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stop_indexer.xl': 'Resume after shelf A-17',
                          'test/rocksdb_cancel_background.xl': 'RocksDB terminal cancellation and dependent handles ok',
                          'test/rocksdb_cancel_transactions.xl': 'RocksDB transaction shutdown guards ok'})
        if 'test/rocksdb_shared_filter.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_shared_filter.xl': 'RocksDB shared compaction lifetime ok',
                          'test/rocksdb_shared_columns.xl': 'RocksDB independent shared filters ok',
                          'test/rocksdb_shared_worker.xl': 'RocksDB shared worker filter ok',
                          'examples/retire_labels.xl': 'Removed 2 expired labels from 2 inventories'})
        if 'test/rocksdb_worker_environment.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_worker_environment.xl': 'RocksDB worker environment lifetime ok',
                          'examples/archive_routes.xl': 'Archived route R-17 at dock C'})
        if 'test/rocksdb_worker_policy.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_worker_policy.xl': 'RocksDB worker policy ownership ok',
                          'examples/compact_tracking.xl': 'Parcel A:17 shipped, B:26 removed, C:09 south'})
        if 'test/rocksdb_worker_listener.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_worker_listener.xl': 'RocksDB worker listener ownership ok',
                          'examples/audit_compaction.xl': 'Routes A:17 dock-5 and B:26 dock-2 verified'})
        if 'test/rocksdb_length_order.xl' in metadata['coverage']['tests']:
            cases.update({'examples/short_codes.xl': 'Pick order Z A2 C7 A12, first two-byte shelf A2',
                          'test/rocksdb_length_order.xl': 'RocksDB length order and version history ok',
                          'test/rocksdb_worker_order.xl': 'RocksDB length order retained in worker output'})
        if 'test/rocksdb_lock_owners.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_lock_owners.xl': 'RocksDB shared and exclusive lock owners ok',
                          'test/rocksdb_lock_limits.xl': 'RocksDB lock budgets and lifecycle ok',
                          'examples/dock_locks.xl': 'A17 held by truck-1, truck-2 booked B03, 0 locks left'})
        if 'test/rocksdb_database_entities.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_database_entities.xl': 'RocksDB database wide columns and snapshots ok',
                          'test/rocksdb_database_entity_errors.xl': 'RocksDB database wide column validation and closed handles ok',
                          'test/rocksdb_stored_entities.xl': 'RocksDB stored wide rows and read only rejection ok',
                          'examples/inbound_labels.xl': 'IN-31 received 12 pieces at C7'})
        if 'test/rocksdb_entities.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_entities.xl': 'RocksDB wide rows, snapshots and savepoints ok',
                          'test/rocksdb_entity_errors.xl': 'RocksDB wide column names, ownership and state checks ok',
                          'test/rocksdb_entity_conflicts.xl': 'RocksDB shared and exclusive wide row locks ok',
                          'examples/parcel_record.xl': 'P-17 loaded on B03, 1250 grams'})
        if 'test/rocksdb_txn_snapshots.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_txn_snapshots.xl': 'RocksDB snapshot replacement and deferred read lifetimes ok',
                          'test/rocksdb_txn_snapshot_errors.xl': 'RocksDB snapshot cancellation and state guards ok',
                          'examples/shift_inventory.xl': 'A17 opened with 18 units, handed over 23'})
        if 'test/rocksdb_undo_read.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_undo_read.xl': 'RocksDB balanced read dependencies and transaction locks ok',
                          'test/rocksdb_undo_errors.xl': 'RocksDB read conflict cancellation and lifecycle ok',
                          'examples/choose_dock.xl': 'A17 truck-1, B03 truck-2'})
        if 'test/rocksdb_factory.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_factory.xl': 'RocksDB prepared factory transfers ok',
                          'test/rocksdb_factory_errors.xl': 'RocksDB factory cancellation and preconditions ok',
                          'examples/route_cleanup.xl': 'N12 moved east, B07 kept south'})
        if 'test/rocksdb_filter_levels.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_filter_levels.xl': 'RocksDB shared level rules ok',
                          'test/rocksdb_filter_level_errors.xl': 'RocksDB filter level validation ok',
                          'examples/label_archive.xl': 'L0 labels: 1 archived, 1 void removed, 2 unchanged'})
        if 'test/rocksdb_txn_modes.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_txn_modes.xl': 'RocksDB tracked single deletes and untracked writes ok',
                          'test/rocksdb_txn_conflicts.xl': 'RocksDB untracked write conflicts and lock retry ok',
                          'examples/gate_refresh.xl': 'N12 ready at gate 06'})
        if 'test/rocksdb_txn_log.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_txn_log.xl': 'RocksDB nested transaction marks and binary log data ok',
                          'test/rocksdb_txn_log_errors.xl': 'RocksDB transaction log capacity and lifecycle ok',
                          'examples/dispatch_seal.xl': 'Seal N12, 12 kg loaded'})
        if 'test/rocksdb_txn_metrics.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_txn_metrics.xl': 'RocksDB transaction counters and savepoints ok',
                          'test/rocksdb_txn_states.xl': 'RocksDB prepared metrics and stale aliases ok',
                          'examples/dispatch_changes.xl': '3 updates for 2 orders'})
        if 'test/rocksdb_collectors.xl' in metadata['coverage']['tests']:
            cases.update({'test/rocksdb_collectors.xl': 'RocksDB retained table collectors ok',
                          'examples/retire_bins.xl': 'Retired 2 bins, B03 stays active'})
        if 'test/rocksdb_worker_settings.xl' in metadata['coverage']['tests']:
            cases.update({'examples/compact_stock.xl': 'Stock 17 and 12 verified after child compaction',
                          'test/rocksdb_worker_settings.xl': 'RocksDB worker overrides and retained response ok',
                          'test/rocksdb_worker_rejection.xl': 'RocksDB child worker rejection and local retry ok'})
        if 'test/rocksdb_trim.xl' in metadata['coverage']['tests']:
            cases.update({'examples/recover_stock.xl': 'Stock checkpoint restored 18, original 81',
                          'test/rocksdb_trim.xl': 'RocksDB mixed family history recovery ok',
                          'test/rocksdb_trim_errors.xl': 'RocksDB recovery input and creation guards ok'})
        if 'test/rocksdb_service.xl' in metadata['coverage']['tests']:
            cases.update({'examples/compaction_plan.xl': 'Local compaction retained stock 18',
                          'test/rocksdb_service_worker.xl': 'RocksDB worker output and local fallback verified',
                          'test/rocksdb_service.xl': 'RocksDB compaction service snapshots ok',
                          'test/rocksdb_service_timeout.xl': 'RocksDB service fallback and close ok'})
        if 'test/rocksdb_reset_rule.xl' in metadata['coverage']['tests']:
            cases.update({'examples/flush_health.xl': 'Dispatch A17 flushed, 0 errors reset',
                          'test/rocksdb_reset_rule.xl': 'RocksDB background reset guards ok',
                          'test/rocksdb_reset_lifetime.xl': 'RocksDB per-listener rule lifetime ok'})
        if 'test/rocksdb_events.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_events.xl': 'Stock 18, flushes 3, compaction observed',
                          'test/rocksdb_events.xl': 'RocksDB storage events ok',
                          'test/rocksdb_event_lifetime.xl': 'RocksDB event ownership ok'})
        if 'test/rocksdb_log.xl' in metadata['coverage']['tests']:
            cases.update({'examples/import_log.xl': 'Imported 100 orders, retained error messages 0',
                          'test/rocksdb_log.xl': 'RocksDB bounded logs ok',
                          'test/rocksdb_log_lifetime.xl': 'RocksDB log lifetime ok'})
        if 'test/rocksdb_buffer.xl' in metadata['coverage']['tests']:
            cases.update({'examples/label_buffer.xl': 'Labels 3 bytes 11 missing 1\nBuffer capacity 8',
                          'test/rocksdb_buffer.xl': 'RocksDB bounded reads ok',
                          'test/rocksdb_buffer_transactions.xl': 'RocksDB transaction buffer reuse ok'})
        if 'test/rocksdb_saved.xl' in metadata['coverage']['tests']:
            cases.update({'examples/check_buffers.xl': 'default 4194304\nindex 2097152\nOne buffer per family 6291456',
                          'test/rocksdb_saved.xl': 'RocksDB saved options reopen ok',
                          'test/rocksdb_saved_errors.xl': 'RocksDB saved options failure and close ok'})
        if 'test/rocksdb_performance.xl' in metadata['coverage']['tests']:
            cases.update({'examples/read_cost.xl': 'Snapshot 2\nRecords 330 bytes\nLabels 80 bytes',
                          'test/rocksdb_performance.xl': 'RocksDB thread counters and snapshots ok',
                          'test/rocksdb_perf_errors.xl': 'RocksDB measurement recovery ok'})
        if 'test/rocksdb_wal.xl' in metadata['coverage']['tests']:
            cases.update({'examples/wal_replay.xl': 'RocksDB WAL replay ok',
                          'test/rocksdb_wal.xl': 'RocksDB WAL sequence and lifetime ok',
                          'test/rocksdb_wal_columns.xl': 'RocksDB WAL column mapping ok'})
        if 'test/rocksdb_recovery.xl' in metadata['coverage']['tests']:
            public_headers.append(package / 'include/rocksdb/c.h')
            cases.update({'examples/recovery.xl': 'RocksDB recovery example ok',
                          'test/rocksdb_recovery.xl': 'RocksDB backups and checkpoints ok'})
        if 'test/rocksdb_import.xl' in metadata['coverage']['tests']:
            cases['test/rocksdb_import.xl'] = 'RocksDB export and import ok'
        if 'test/rocksdb_import_retry.xl' in metadata['coverage']['tests']:
            cases['test/rocksdb_import_retry.xl'] = 'RocksDB import rollback and retry ok'
            cases['examples/archive_picks.xl'] = 'Archived B17 with 24 picks'
        if 'test/rocksdb_transactions.xl' in metadata['coverage']['tests']:
            cases.update({'examples/transactions.xl': 'RocksDB transaction example ok',
                          'test/rocksdb_transactions.xl': 'RocksDB transaction isolation and lifetime ok',
                          'test/rocksdb_prepare.xl': 'RocksDB named prepare ok',
                          'test/rocksdb_reads.xl': 'RocksDB pinned and multi-get ok'})
        if 'test/rocksdb_restart.xl' in metadata['coverage']['tests']:
            cases['test/rocksdb_restart.xl'] = 'RocksDB prepared transaction crash recovery ok'
        if 'test/rocksdb_replay.xl' in metadata['coverage']['tests']:
            cases['test/rocksdb_replay.xl'] = 'RocksDB transaction batch and columns ok'
        if 'test/rocksdb_merge.xl' in metadata['coverage']['tests']:
            cases['test/rocksdb_merge.xl'] = 'RocksDB UInt64Add merge ok'
        if 'test/rocksdb_indexed.xl' in metadata['coverage']['tests']:
            cases.update({'examples/indexed.xl': 'RocksDB indexed write example ok',
                          'test/rocksdb_indexed.xl': 'RocksDB indexed batches and iterators ok',
                          'test/rocksdb_records.xl': 'RocksDB indexed record replay and callbacks ok',
                          'test/rocksdb_comparator.xl': 'RocksDB indexed comparator lifetime ok'})
        if 'test/rocksdb_indexed_pins.xl' in metadata['coverage']['tests']:
            cases['test/rocksdb_indexed_pins.xl'] = 'RocksDB indexed pinned reads ok'
        if 'test/rocksdb_sst.xl' in metadata['coverage']['tests']:
            cases.update({'examples/ingest.xl': 'RocksDB external SST example ok',
                          'test/rocksdb_sst.xl': 'RocksDB multi-file ingestion and metadata ok',
                          'test/rocksdb_ingest.xl': 'RocksDB ingestion policies and snapshots ok',
                          'test/rocksdb_sst_comparator.xl': 'RocksDB SST comparator and state guards ok',
                          'test/rocksdb_timestamps.xl': 'RocksDB timestamped files and historical reads ok',
                          'test/rocksdb_sst_errors.xl': 'RocksDB SST failure recovery ok'})
        if 'test/rocksdb_sst_manager.xl' in metadata['coverage']['tests']:
            cases['test/rocksdb_sst_manager.xl'] = 'RocksDB SST space manager lifetime ok'
        if 'test/rocksdb_options.xl' in metadata['coverage']['tests']:
            cases.update({'examples/scan.xl': 'RocksDB bounded scan example ok',
                          'test/rocksdb_options.xl': 'RocksDB read controls and option copies ok',
                          'test/rocksdb_write_settings.xl': 'RocksDB per-write settings ok',
                          'test/rocksdb_history.xl': 'RocksDB timestamp history and internal keys ok',
                          'test/rocksdb_iterators.xl': 'RocksDB shared snapshot iterators and refresh ok',
                          'test/rocksdb_pin_batch.xl': 'RocksDB cache probes and pinned batch ownership ok',
                          'test/rocksdb_tiers.xl': 'RocksDB tailing and cache tier outcomes ok'})
        if 'test/rocksdb_legacy_read.xl' in metadata['coverage']['tests']:
            cases['test/rocksdb_legacy_read.xl'] = 'RocksDB legacy managed setter compatibility ok'
        if 'test/rocksdb_configuration.xl' in metadata['coverage']['tests']:
            cases.update({'examples/tuning.xl': 'RocksDB configuration and statistics example ok',
                          'test/rocksdb_configuration.xl': 'RocksDB generated option accessors ok',
                          'test/rocksdb_statistics.xl': 'RocksDB metric IDs, read-only and TTL ok',
                          'test/rocksdb_maintenance.xl': 'RocksDB column configuration, properties and compaction ok',
                          'test/rocksdb_history_low.xl': 'RocksDB history lower bounds ok'})
        if 'test/rocksdb_cache.xl' in metadata['coverage']['tests']:
            cases.update({'examples/cache.xl': 'RocksDB shared cache example ok',
                          'test/rocksdb_cache.xl': 'RocksDB LRU, clock and write buffer management ok',
                          'test/rocksdb_tables.xl': 'RocksDB block and cuckoo tables ok',
                          'test/rocksdb_storage_paths.xl': 'RocksDB data paths and range sizes ok',
                          'test/rocksdb_storage_lifetime.xl': 'RocksDB environment and consumer lifetimes ok',
                          'test/rocksdb_storage_limits.xl': 'RocksDB rate limits and cache shutdown ok'})
        if 'test/rocksdb_batches.xl' in metadata['coverage']['tests']:
            cases.update({'examples/batches.xl': 'RocksDB write batch example ok',
                          'test/rocksdb_batches.xl': 'RocksDB batch fragments, logs and serialization ok',
                          'test/rocksdb_batch_limits.xl': 'RocksDB batch savepoints, limits and callback guards ok',
                          'test/rocksdb_batch_timestamps.xl': 'RocksDB timestamped batch writes and range endpoints ok'})
    if args.name == 'pdf' and 'test/object_graph.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/inspect.xl': 'PDF page inspection ok',
                 'test/object_graph.xl': 'PDF object graph and read streams ok'}
        public_headers = sorted((package / 'include').glob('*.h'))
    if args.name == 'pdf' and 'test/writing.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/compose.xl': 'PDF composition example ok',
                 'test/writing.xl': 'PDF object and stream writing ok'}
    if args.name == 'pdf' and 'test/drawing.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/draw.xl': 'PDF drawing example ok',
                 'test/drawing.xl': 'PDF graphics, text and marked content ok'}
    if args.name == 'pdf' and 'test/resources.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/image.xl': 'PDF image example ok',
                 'test/resources.xl': 'PDF images, color spaces and ICC profiles ok'}
    if args.name == 'pdf' and 'test/fonts.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/embed_font.xl': 'PDF embedded font example ok',
                 'test/fonts.xl': 'PDF font embedding and retained source bytes ok'}
        pdf_font_fixture = package / 'resources/OpenSans-Regular.ttf'
        if not pdf_font_fixture.is_file() or not (package / 'resources/OpenSans-LICENSE.txt').is_file():
            parser.error('Stage OpenSans-Regular.ttf and OpenSans-LICENSE.txt from the locked PDFio testfiles with --resource')
    if args.name == 'pdf' and 'test/document_options.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/document_options.xl': 'PDF encrypted metadata example ok',
                 'test/document_options.xl': 'PDF metadata, passwords and permissions ok'}
    if args.name == 'pdf' and 'test/metadata_text.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'test/metadata_text.xl': 'PDF metadata text encodings ok'}
    if args.name == 'pdf' and 'test/copying.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/merge.xl': 'PDF page merge example ok',
                 'test/copying.xl': 'PDF cross-document copies ok'}
    if args.name == 'pdf' and 'test/tokens.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'test/tokens.xl': 'PDF stream tokens ok'}
    if args.name == 'pdf' and 'test/dictionary_visit.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'test/dictionary_visit.xl': 'PDF dictionary iteration ok'}
    if args.name == 'pdf' and 'test/output.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/stream_output.xl': 'PDF output callback example ok',
                 'test/output.xl': 'PDF callback output, partial writes and lifetime ok',
                 'test/document_io.xl': 'PDF creation, temporary files and error callbacks ok'}
    if args.name == 'pdf' and 'test/format.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/invoice.xl': 'PDF formatted invoice example ok',
                 'test/format.xl': 'PDF native formatting and callback lifetimes ok',
                 'test/format_errors.xl': 'PDF formatting reentry and error propagation ok'}
    if args.name == 'pdf' and 'test/checked_reads.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'test/checked_reads.xl': 'PDF checked token reads and diagnostics ok',
                 'test/read_limits.xl': 'PDF bounded stream reads ok',
                 'examples/content_audit.xl': 'Page 1 text operators 1\nPage 2 text operators 1\nPDF page content audit ok'}
    if args.name == 'pdf' and 'test/image_rgba.xl' in metadata.get('coverage', {}).get('tests', []):
        cases.update({'test/image_rgba.xl': 'PDF RGBA samples and soft masks ok',
                      'test/image_rgba_errors.xl': 'PDF malformed image planes rejected',
                      'examples/stamp_coverage.xl': 'Stamp opaque 7 translucent 8'})
    if args.name == 'pdf' and 'test/palette_filters.xl' in metadata.get('coverage', {}).get('tests', []):
        cases.update({'test/palette_filters.xl': 'PDF table predictors and shared colors ok',
                      'test/palette_filter_errors.xl': 'PDF table options, bounds and recovery ok',
                      'examples/load_band.xl': 'Peak load intervals 3 of 16'})
    if args.name == 'pdf' and 'test/stencils.xl' in metadata.get('coverage', {}).get('tests', []):
        cases.update({'test/stencils.xl': 'PDF stencils, polarity and mask scaling ok',
                      'test/stencil_errors.xl': 'PDF stencil errors, limits and recovery ok',
                      'examples/parcel_seals.xl': 'Order 0042, two labels, 26 painted cells each'})
    if args.name == 'pdf' and 'test/color_key.xl' in metadata.get('coverage', {}).get('tests', []):
        cases.update({'test/color_key.xl': 'PDF raw color keys and soft mask precedence ok',
                      'test/color_key_errors.xl': 'PDF color key validation and recovery ok',
                      'examples/check_marks.xl': 'N12 checked twice with 18 white pixels per mark'})
    if args.name == 'pdf' and 'test/shared_palette.xl' in metadata.get('coverage', {}).get('tests', []):
        cases.update({'test/shared_palette.xl': 'PDF shared indexed colors and row sizes ok',
                      'test/shared_palette_errors.xl': 'PDF palette ownership and invalid references ok',
                      'examples/seat_changes.xl': 'Seats booked 3 released 1'})
    if args.name == 'pdf' and 'test/indexed_decode.xl' in metadata.get('coverage', {}).get('tests', []):
        cases.update({'test/indexed_decode.xl': 'PDF indexed mapping depths and independent alpha ok',
                      'test/indexed_decode_errors.xl': 'PDF indexed mapping rejection and recovery ok',
                      'examples/bin_capacity.xl': '6 bins 8 free positions'})
    if args.name == 'pdf' and 'test/decode_samples.xl' in metadata.get('coverage', {}).get('tests', []):
        cases.update({'test/decode_samples.xl': 'PDF Decode gray RGB and alpha ok',
                      'test/decode_errors.xl': 'PDF Decode validation and indirect arrays ok',
                      'examples/negative.xl': '10 film samples inverted'})
    if args.name == 'pdf' and 'test/sample_depths.xl' in metadata.get('coverage', {}).get('tests', []):
        cases.update({'test/sample_depths.xl': 'PDF sample depths and soft masks ok',
                      'test/sample_errors.xl': 'PDF sample sizes and recovery ok',
                      'examples/gray_strip.xl': 'Gray levels 0 64 128 191 255'})
    if args.name == 'pdf' and 'test/indexed.xl' in metadata.get('coverage', {}).get('tests', []):
        cases.update({'test/indexed.xl': 'PDF packed indices and palette streams ok',
                      'test/indexed_errors.xl': 'PDF invalid palettes and index recovery ok',
                      'examples/stock_heatmap.xl': 'Stock empty 4 low 6 ready 22'})
    if args.name == 'pdf' and 'test/image_rows.xl' in metadata.get('coverage', {}).get('tests', []):
        cases.update({'test/image_rows.xl': 'PDF complete image rows ok',
                      'test/image_row_errors.xl': 'PDF image error recovery ok',
                      'examples/scan_rows.xl': 'Row 1 dark 2\nRow 2 dark 0\nRow 3 dark 3\nRows 3 dark pixels 5'})
    if args.name == 'postgresql' and 'test/execution.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/prepared_copy.xl': 'PostgreSQL prepared and COPY example ok',
                 'test/execution.xl': 'PostgreSQL extended execution ok'}
        public_headers = sorted((package / 'include').rglob('*.h'))
        if 'test/objects_options.xl' in metadata['coverage']['tests']:
            cases.update({'examples/large_object.xl': 'PostgreSQL large object example ok',
                          'test/objects_options.xl': 'PostgreSQL large objects and options ok'})
        if 'test/observers.xl' in metadata['coverage']['tests']:
            cases.update({'examples/notices.xl': 'PostgreSQL notices example ok',
                          'test/observers.xl': 'PostgreSQL observer and TLS interfaces ok'})
        if 'test/text_lengths.xl' in metadata['coverage']['tests']:
            cases.update({'test/text_lengths.xl': 'PostgreSQL length-aware text and copied cells ok',
                          'examples/scanner_labels.xl': 'Labels accepted 1 review 1 missing 1'})
        if (package / 'test/result_construction.xl').is_file():
            cases.update({'examples/result_construction.xl': 'PostgreSQL result construction example ok',
                          'test/result_construction.xl': 'PostgreSQL result construction ok'})
        if 'test/probe_and_encoding.xl' in metadata['coverage']['tests']:
            cases.update({'examples/probe.xl': 'PostgreSQL service probe example ok',
                          'test/probe_and_encoding.xl': 'PostgreSQL service probe and encoding ok'})
        if 'test/legacy.xl' in metadata['coverage']['tests']:
            cases.update({'examples/legacy_copy.xl': 'PostgreSQL legacy COPY example ok',
                          'test/legacy.xl': 'PostgreSQL legacy cancellation and COPY ok'})
        if 'test/output_trace.xl' in metadata['coverage']['tests']:
            cases.update({'examples/output_trace.xl': 'answer\n------\n    42\n(1 row)\n\nPostgreSQL native output example ok',
                          'test/output_trace.xl': 'PostgreSQL native output and trace ok'})
        if 'test/credentials.xl' in metadata['coverage']['tests']:
            cases.update({'examples/credentials.xl': 'PostgreSQL credential example ok',
                          'test/credentials.xl': 'PostgreSQL credentials and SSL password hooks ok'})
        if 'test/oauth.xl' in metadata['coverage']['tests']:
            cases.update({'examples/oauth.xl': 'PostgreSQL OAuth example ok',
                          'test/oauth.xl': 'PostgreSQL OAuth hooks and asynchronous cleanup ok'})
        if 'test/chunks.xl' in metadata['coverage']['tests']:
            cases.update({'examples/replenishment.xl': 'Replenish 3 items with 19 units',
                          'test/chunks.xl': 'PostgreSQL chunk data and ownership ok',
                          'test/chunk_errors.xl': 'PostgreSQL chunk cleanup and diagnostics ok'})
        if 'test/row_stream.xl' in metadata['coverage']['tests']:
            cases.update({'test/row_stream.xl': 'PostgreSQL single rows and prepared chunk status ok',
                          'test/row_stream_errors.xl': 'PostgreSQL row errors and prepared drain ok',
                          'examples/bin_totals.xl': 'A17 11 B21 4'})
        if 'test/object_stream.xl' in metadata['coverage']['tests']:
            cases.update({'examples/label_attachment.xl': 'Read label A-17 after 6 header bytes',
                          'test/object_stream.xl': 'PostgreSQL large object streaming and sparse offsets ok',
                          'test/object_stream_errors.xl': 'PostgreSQL large object rollback and callback guards ok'})
        if 'test/timed_query.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_deadline.xl': 'Available A-17 x 22',
                          'test/timed_query.xl': 'PostgreSQL timed text, binary and late errors ok',
                          'test/timed_cancel.xl': 'PostgreSQL client cancel, server timeout and reuse ok',
                          'test/timed_guards.xl': 'PostgreSQL timed query guards and COPY teardown ok'})
        if 'test/pipeline.xl' in metadata['coverage']['tests']:
            cases.update({'examples/order_batch.xl': 'Received A-17 x 23',
                          'test/pipeline.xl': 'PostgreSQL pipeline data and ownership ok',
                          'test/pipeline_errors.xl': 'PostgreSQL pipeline abort and deferred errors ok',
                          'test/pipeline_guards.xl': 'PostgreSQL pipeline state and deadline guards ok'})
        if 'test/notifications.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dispatch_notice.xl': 'Dispatch order-71',
                          'test/notifications.xl': 'PostgreSQL notification delivery ok',
                          'test/notification_errors.xl': 'PostgreSQL notification guards ok'})
        if 'test/copy_stream.xl' in metadata['coverage']['tests']:
            cases.update({'examples/receipts_csv.xl': 'Received 11 units across 2 products',
                          'test/copy_stream.xl': 'PostgreSQL COPY binary roundtrip ok',
                          'test/copy_cleanup.xl': 'PostgreSQL COPY cleanup ok'})
        if 'test/thread_lock.xl' in metadata['coverage']['tests']:
            cases.update({'examples/thread_lock.xl': 'PostgreSQL cooperative thread lock example ok',
                          'test/thread_lock.xl': 'PostgreSQL cooperative thread lock ok'})
        if 'test/constants.xl' in metadata['coverage']['tests']:
            cases.update({'examples/transactions.xl': 'PostgreSQL order transaction example ok',
                          'test/transactions.xl': 'PostgreSQL transaction scopes ok',
                          'test/constants.xl': 'PostgreSQL libpq constants ok'})
        if 'test/fast_path.xl' in metadata['coverage']['tests']:
            cases.update({'examples/fast_path.xl': 'PostgreSQL fast-path example ok',
                          'test/fast_path.xl': 'PostgreSQL capacity-checked fast-path calls ok'})
    if args.name == 'freetype' and 'test/face.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/face.xl': 'FreeType face example ok',
                 'test/face.xl': 'FreeType face API ok'}
        public_headers = sorted((package / 'include').rglob('*.h'))
        if 'test/glyph_images.xl' in metadata['coverage']['tests']:
            cases.update({'examples/glyph_image.xl': 'FreeType glyph image example ok',
                          'test/glyph_images.xl': 'FreeType glyph images ok'})
        if 'test/outline.xl' in metadata['coverage']['tests']:
            cases.update({'examples/outline.xl': 'FreeType outline example ok',
                          'test/outline.xl': 'FreeType outline API ok'})
        if 'test/raster.xl' in metadata['coverage']['tests']:
            cases.update({'examples/raster.xl': 'FreeType raster example ok',
                          'test/raster.xl': 'FreeType raster API ok'})
        if 'test/stroker.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stroker.xl': 'FreeType stroker example ok',
                          'test/stroker.xl': 'FreeType stroker API ok'})
        if 'test/bitmap.xl' in metadata['coverage']['tests']:
            cases.update({'examples/bitmap.xl': 'FreeType bitmap example ok',
                          'test/bitmap.xl': 'FreeType bitmap API ok'})
        if 'test/color.xl' in metadata['coverage']['tests']:
            cases.update({'examples/color.xl': 'FreeType color example ok',
                          'test/color.xl': 'FreeType color API ok'})
        if 'test/variation.xl' in metadata['coverage']['tests']:
            cases.update({'examples/variation.xl': 'FreeType variation example ok',
                          'test/variation.xl': 'FreeType variation API ok'})
        if 'test/sfnt.xl' in metadata['coverage']['tests']:
            cases.update({'examples/sfnt.xl': 'FreeType sfnt example ok',
                          'test/sfnt.xl': 'FreeType sfnt API ok'})
        if 'test/cache.xl' in metadata['coverage']['tests']:
            cases.update({'examples/cache.xl': 'FreeType cache example ok',
                          'test/cache.xl': 'FreeType cache API ok'})
        if 'test/svg.xl' in metadata['coverage']['tests']:
            cases.update({'examples/svg.xl': 'FreeType SVG document example ok',
                          'test/svg.xl': 'FreeType SVG document API ok'})
        if 'test/svg_hooks.xl' in metadata['coverage']['tests']:
            cases.update({'examples/svg_hooks.xl': 'FreeType SVG hook example ok',
                          'test/svg_hooks.xl': 'FreeType SVG hooks and library ok'})
        if 'test/metadata.xl' in metadata['coverage']['tests']:
            cases.update({'examples/metadata.xl': 'FreeType driver metadata example ok',
                          'test/metadata.xl': 'FreeType driver metadata API ok'})
        if 'test/metrics.xl' in metadata['coverage']['tests']:
            cases.update({'examples/metrics.xl': 'FreeType glyph metrics example ok',
                          'test/metrics.xl': 'FreeType glyph metrics API ok'})
        if 'test/computations.xl' in metadata['coverage']['tests']:
            cases.update({'examples/computations.xl': 'FreeType computations example ok',
                          'test/computations.xl': 'FreeType computations API ok'})
        if 'test/lcd.xl' in metadata['coverage']['tests']:
            cases.update({'examples/lcd.xl': 'FreeType LCD example ok',
                          'test/lcd.xl': 'FreeType LCD API ok'})
        if 'test/attachment.xl' in metadata['coverage']['tests']:
            cases.update({'examples/attachment.xl': 'FreeType attachment example ok',
                          'test/attachment.xl': 'FreeType attachment API ok'})
        if 'test/sizes.xl' in metadata['coverage']['tests']:
            cases.update({'examples/sizes.xl': 'FreeType multiple sizes example ok',
                          'test/sizes.xl': 'FreeType size management API ok'})
        if 'test/validation.xl' in metadata['coverage']['tests']:
            cases.update({'examples/synthesis.xl': 'FreeType synthetic styles ok',
                          'test/validation.xl': 'FreeType table validation and compression ok',
                          'test/compressed_stream.xl': 'FreeType compressed streams ok',
                          'test/list.xl': 'FreeType lists and callbacks ok',
                          'test/modules.xl': 'FreeType modules and properties ok'})
        if 'test/pfr.xl' in metadata['coverage']['tests']:
            cases.update({'examples/label_spacing.xl': 'AV fits with kerning: 41 px -> 38 px',
                          'test/pfr.xl': 'FreeType PFR spacing and outlines ok'})
        if 'test/face_predicates.xl' in metadata['coverage']['tests']:
            cases.update({'test/face_predicates.xl': 'FreeType 18 face predicates and retained snapshot ok',
                          'test/sbix_pixels.xl': 'FreeType sbix PNG, alias and outline fallback ok',
                          'test/wws_names.xl': 'FreeType WWS family and subfamily selection ok',
                          'examples/glyph_source.xl': 'A outline at 16 px'})
        if 'test/open_options.xl' in metadata['coverage']['tests']:
            cases.update({'test/open_options.xl': 'FreeType name selection and sbix override ok',
                          'test/open_options_errors.xl': 'FreeType open parameter errors and recovery ok',
                          'examples/font_menu.xl': 'FreeType compared two font menu labels'})
        if 'test/incremental.xl' in metadata['coverage']['tests']:
            cases.update({'test/incremental.xl': 'FreeType incremental composite leases ok',
                          'test/incremental_errors.xl': 'FreeType incremental metrics and recovery ok',
                          'examples/receipt_width.xl': 'Receipt AVA uses 1920 font units'})
        if 'test/font_stream.xl' in metadata['coverage']['tests']:
            cases.update({'examples/font_slice.xl': 'FreeType rendered A from an asset slice',
                          'test/font_stream.xl': 'FreeType lazy reader and lifetime ok',
                          'test/font_stream_exceptions.xl': 'FreeType late reader exceptions ok',
                          'test/font_stream_errors.xl': 'FreeType reader errors and cleanup ok'})
        if 'test/driver_properties.xl' in metadata['coverage']['tests']:
            cases.update({'examples/label_weight.xl': 'FreeType compared label weights',
                          'test/driver_properties.xl': 'FreeType driver properties and isolation ok',
                          'test/driver_errors.xl': 'FreeType driver property errors ok'})
        if 'test/fallback.xl' in metadata['coverage']['tests']:
            cases['test/fallback.xl'] = 'FONT_FALLBACK_OK'
        if 'test/sdf.xl' in metadata['coverage']['tests']:
            cases.update({'examples/atlas_stroke.xl': 'FreeType two-pixel atlas stroke ready',
                          'test/sdf.xl': 'FreeType SDF rendering ok',
                          'test/sdf_bounds.xl': 'FreeType SDF settings and bounds ok'})
        if 'test/auto_hint.xl' in metadata['coverage']['tests']:
            cases.update({'examples/price_label.xl': 'FreeType measured four label sizes',
                          'test/auto_hint.xl': 'FreeType auto-hint properties ok',
                          'test/auto_hint_errors.xl': 'FreeType auto-hint recovery ok'})
        if 'test/budget.xl' in metadata['coverage']['tests']:
            cases.update({'examples/font_budget.xl': 'FreeType label fits in 4 MiB',
                          'test/budget.xl': 'FreeType shared allocator and cleanup ok'})
        if 'test/error_codes.xl' in metadata['coverage']['tests']:
            cases.update({'test/error_codes.xl': 'FreeType 95 error names and module masks ok',
                          'test/error_recovery.xl': 'FreeType error details survive allocator recovery',
                          'examples/backup_font.xl': 'FreeType rendered label with backup font'})
    if args.name == 'webview' and 'test/status.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'test/status.xl': 'WebView native status ok'}
        public_headers = sorted((package / 'include').glob('*.h'))
        if 'test/synchronous.xl' in metadata['coverage']['tests']:
            cases.update({'examples/synchronous.xl': 'WebView sync example ok',
                          'test/synchronous.xl': 'WebView sync replies ok',
                          'test/binding_scope.xl': 'WebView binding scope ok',
                          'test/callback_errors.xl': 'WebView callback errors ok',
                          'test/worker.xl': 'WebView worker ok'})
        if 'test/creation.xl' in metadata['coverage']['tests']:
            cases.update({'examples/startup.xl': 'WebView startup example ok',
                          'test/creation.xl': 'WebView detailed creation ok'})
        if 'test/close_retry.xl' in metadata['coverage']['tests']:
            cases.update({'test/close_retry.xl': 'WebView close retry ok',
                          'examples/batch_signoff.xl': 'Batch B17 confirmed 24'})
        if 'examples/expand_label.xl' in metadata['coverage']['tests']:
            cases['examples/expand_label.xl'] = 'Parcel A17 expanded'
        if 'test/owner_cleanup.xl' in metadata['coverage']['tests']:
            cases.update({'test/owner_cleanup.xl': 'WebView owner cleanup ok',
                          'examples/packing_preview.xl': '17 pieces in 3 cartons'})
        if 'test/scoped_status.xl' in metadata['coverage']['tests']:
            cases.update({'examples/return_count.xl': 'B17 returns 3 of 32',
                          'test/scoped_status.xl': 'WebView scoped status and retry ok'})
        if 'test/parallel_dispatch.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_balance.xl': 'N12 closing stock 45',
                          'test/parallel_dispatch.xl': 'WebView 72 parallel deliveries ok'})
        if 'test/two_owners.xl' in metadata['coverage']['tests']:
            cases['test/two_owners.xl'] = 'WebView independent Windows pumps ok'
        if 'test/worker_close.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_report.xl': 'WebView stock report ok',
                          'test/worker_close.xl': 'WebView worker close ok'})
        if 'examples/shift_handover.xl' in metadata['coverage']['tests']:
            cases['examples/shift_handover.xl'] = 'Batch 17 accepted, 84 units'
        if 'test/json_handler.xl' in metadata['coverage']['tests']:
            cases['test/json_handler.xl'] = 'WebView JSON callback errors ok'
        if 'test/json_bridge.xl' in metadata['coverage']['tests']:
            cases.update({'examples/shipping_fee.xl': 'Shipping fee 840 fen',
                          'test/json_bridge.xl': 'WebView JSON bridge ok'})
        if 'test/file_navigation.xl' in metadata['coverage']['tests']:
            cases.update({'test/file_url.xl': 'WebView local file URLs ok',
                          'test/file_navigation.xl': 'WebView navigation preserves bindings ok',
                          'examples/dispatch_manual.xl': 'Dock 4 loaded 3 dispatch checks'})
        if 'test/reply_values.xl' in metadata['coverage']['tests']:
            cases.update({'examples/pick_list.xl': 'Pick list 417 ready, 3 pens reserved, 2 notebooks short',
                          'test/reply_values.xl': 'WebView reply values ok'})
        if 'test/siblings.xl' in metadata['coverage']['tests']:
            cases.update({'examples/order_preview.xl': 'Packing slip 104: 3 items, 37.50',
                          'test/siblings.xl': 'WebView sibling binding isolation ok',
                          'test/sibling_errors.xl': 'WebView sibling errors and stop ok'})
    if args.name == 'sciter' and 'test/values.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/values.xl': 'Sciter values example ok',
                 'test/values.xl': 'Sciter values API ok'}
        public_headers = sorted((package / 'include').glob('*.h'))
        if 'test/value_mutation.xl' in metadata['coverage']['tests']:
            cases.update({'examples/value_mutation.xl': 'Sciter value mutation example ok',
                          'test/value_mutation.xl': 'Sciter value mutation API ok'})
        if 'test/window_unwind.xl' in metadata['coverage']['tests']:
            cases['test/window_unwind.xl'] = ''
        if 'test/invoke.xl' in metadata['coverage']['tests']:
            engine_log = '' if windows else 'Sciter invocation sentinel\n'
            cases.update({'examples/invoke.xl': 'Sciter invocation example ok',
                          'test/invoke.xl': 'Sciter invocation API ok',
                          'test/invoke_errors.xl': engine_log + 'Sciter invocation errors ok'})
        if 'test/enumeration.xl' in metadata['coverage']['tests']:
            cases.update({'examples/enumeration.xl': 'Sciter enumeration example ok',
                          'test/enumeration.xl': 'Sciter enumeration API ok'})
        if 'test/native_functor.xl' in metadata['coverage']['tests']:
            cases.update({'examples/native_functor.xl': 'Sciter native functor example ok',
                          'test/native_functor.xl': 'Sciter native functor API ok',
                          'test/native_functor_loop.xl': 'Sciter native functor loop ok'})
        if 'test/functor_release.xl' in metadata['coverage']['tests']:
            cases.update({'examples/functor_release.xl': 'Sciter functor release example ok',
                          'test/functor_release.xl': 'Sciter functor release API ok',
                          'test/functor_release_loop.xl': 'Sciter functor release loop ok'})
        if 'test/window_configuration.xl' in metadata['coverage']['tests']:
            cases.update({'examples/window_configuration.xl': 'Sciter window configuration example ok',
                          'test/window_configuration.xl': 'Sciter window configuration API ok'})
        if 'test/dom.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dom.xl': 'Sciter DOM example ok',
                          'test/dom.xl': 'Sciter DOM traversal and lifetime ok'})
        if 'test/dom_attributes.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dom_attributes.xl': 'Sciter DOM attributes example ok',
                          'test/dom_attributes.xl': 'Sciter DOM attributes and HTML ok'})
        if 'test/resource_handler.xl' in metadata['coverage']['tests']:
            cases.update({'examples/resource_loader.xl': 'Sciter resource loader example ok',
                          'test/resource_handler.xl': 'Sciter resource notifications ok',
                          'test/resource_request.xl': 'Sciter resource request ownership ok',
                          'test/resource_delayed_classic.xl': 'Sciter classic delayed resource ok',
                          'test/resource_delayed_standard.xl': 'Sciter standard delayed resource ok'})
        if 'test/graphics.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_chart.xl': 'Sciter inventory chart ok',
                          'test/images.xl': 'Sciter images ok',
                          'test/graphics.xl': 'Sciter graphics ok',
                          'test/paint_lifetime.xl': 'Sciter paint lifetime ok'})
        if 'test/paths.xl' in metadata['coverage']['tests']:
            cases.update({'examples/trend_chart.xl': 'Sciter trend chart ok',
                          'test/paths.xl': 'Sciter paths ok',
                          'test/gradients.xl': 'Sciter gradients ok'})
        if 'test/graphic_values.xl' in metadata['coverage']['tests']:
            cases.update({'examples/icon_catalog.xl': 'Sciter icon catalog ok',
                          'test/graphic_values.xl': 'Sciter graphic values ok',
                          'test/text_values.xl': 'Sciter text values ok',
                          'test/canvas_values.xl': 'Sciter canvas values ok'})
        if 'test/diagnostics.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_warning.xl': 'Stock warning B17 3',
                          'test/diagnostics.xl': 'Sciter diagnostic routing and ownership ok',
                          'test/diagnostic_limits.xl': 'Sciter bounded output and restart ok'})
        if 'test/element_asset_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/label_route.xl': 'A17 print then manual',
                          'test/element_asset_classic.xl': 'Sciter classic element assets ok',
                          'test/element_asset_standard.xl': 'Sciter standard element assets ok'})
        if 'test/assets_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dock_limits.xl': 'East 3 West 5 free slots',
                          'test/assets_classic.xl': 'Sciter classic global assets ok',
                          'test/assets_standard.xl': 'Sciter standard global assets ok'})
        if 'test/master_css_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_labels.xl': 'A17 refill B21 ready',
                          'test/master_css_classic.xl': 'Sciter classic master CSS ok',
                          'test/master_css_standard.xl': 'Sciter standard master CSS ok'})
        if 'test/frame_requests.xl' in metadata['coverage']['tests']:
            cases.update({'examples/scan_counter.xl': 'A17 scanned 7 in one update',
                          'test/frame_requests.xl': 'Sciter frame event and paint request ok',
                          'test/frame_lifetime.xl': 'Sciter frame request lifetime ok'})
        if 'test/behavior_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/checklist.xl': 'Checklist A17 B21 checked once',
                          'test/behavior_classic.xl': 'Sciter classic behavior methods ok',
                          'test/behavior_standard.xl': 'Sciter standard behavior methods ok'})
        if 'test/popup_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/bin_hint.xl': 'P-42 Bin B-07',
                          'test/popup_classic.xl': 'Sciter classic popup ok',
                          'test/popup_standard.xl': 'Sciter standard popup ok'})
        if 'test/egl_events.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dock_chart.xl': 'Dock B07 18 / 24 75%',
                          'test/egl_events.xl': 'Sciter EGL procedure and document guards ok'})
        if 'test/directx.xl' in metadata['coverage']['tests']:
            cases.update({'examples/capacity_strip.xl': 'Occupied 75 free 25',
                          'test/directx.xl': 'Sciter DirectX window and texture readback ok',
                          'test/directx_errors.xl': 'Sciter DirectX input and document guards ok'})
        if 'test/win32_host.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dock_panel.xl': 'Dock 3 / N12 / 6 pallets',
                          'test/win32_host.xl': 'Sciter Win32 embedding and host lifetime ok',
                          'test/win32_host_errors.xl': 'Sciter child input and event loop guards ok'})
        if 'test/factories.xl' in metadata['coverage']['tests']:
            cases.update({'examples/label_station.xl': 'Sciter label layout ready',
                          'test/factories.xl': 'Sciter drawing and font factory availability ok',
                          'test/factory_callbacks.xl': 'Sciter scoped factory cleanup ok'})
        if 'test/gtk_widget.xl' in metadata['coverage']['tests']:
            cases.update({'examples/reorder_tile.xl': 'A17 / order 3 cartons',
                          'test/gtk_widget.xl': 'Sciter GTK widget availability and lifetime ok',
                          'test/gtk_widget_errors.xl': 'Sciter GTK widget configuration guards ok'})
        if 'test/pump_messages.xl' in metadata['coverage']['tests']:
            cases.update({'examples/scan_queue.xl': 'Two scans, 12 kg',
                          'test/pump_messages.xl': 'Sciter scoped message budget and quit preservation ok',
                          'test/pump_callback.xl': 'Sciter nested message dispatch and close ok'})
        if 'test/bitmap_texture.xl' in metadata['coverage']['tests']:
            cases.update({'examples/cold_display.xl': 'Cold room 7 C, alert band 820 bytes',
                          'test/bitmap_texture.xl': 'Sciter texture crops and retained snapshots ok',
                          'test/bitmap_texture_errors.xl': 'Sciter texture device and lifecycle guards ok'})
        if 'test/bitmap_region.xl' in metadata['coverage']['tests']:
            cases.update({'examples/shelf_lights.xl': 'Shelf B restocked: 32 green pixels',
                          'test/bitmap_region.xl': 'Sciter bitmap regions ok'})
        if 'test/bitmap.xl' in metadata['coverage']['tests']:
            cases.update({'examples/packing_strip.xl': 'Packed 120 / 160 pixels',
                          'test/bitmap.xl': 'Sciter offscreen bitmap frames ok',
                          'test/bitmap_errors.xl': 'Sciter bitmap guards and aliases ok'})
        if 'test/child_window.xl' in metadata['coverage']['tests']:
            cases.update({'examples/scale_display.xl': 'Scale 12.50 kg',
                          'test/child_window.xl': 'Sciter child window ownership ok'})
        if 'test/links_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/parts_link.xl': 'Parts app://warehouse/files/P-42.pdf',
                          'test/links_classic.xl': 'Sciter classic document links ok',
                          'test/links_standard.xl': 'Sciter standard document links ok'})
        if 'test/envelope_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_selection.xl': 'Selected SKU P-42',
                          'test/envelope_classic.xl': 'Sciter classic DOM values ok',
                          'test/envelope_standard.xl': 'Sciter standard DOM values ok'})
        if 'test/sort_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/shipping_queue.xl': 'Priority queue Air Rail Road',
                          'test/sort_classic.xl': 'Sciter classic element sort ok',
                          'test/sort_standard.xl': 'Sciter standard element sort ok'})
        if 'test/control_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dispatch_form.xl': 'Dispatch route NW-08',
                          'test/control_classic.xl': 'Sciter classic form controls ok',
                          'test/control_standard.xl': 'Sciter standard form controls ok'})
        if 'test/archive_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_bundle.xl': 'Sciter stock bundle example ok',
                          'test/archive_classic.xl': 'Sciter classic archive lifetime ok',
                          'test/archive_standard.xl': 'Sciter standard archive lifetime ok'})
        if 'test/arrival_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/stock_card.xl': 'AV-21 available 33',
                          'test/request_boundaries.xl': 'Sciter request boundaries ok',
                          'test/arrival_classic.xl': 'Sciter classic data arrival ok',
                          'test/arrival_standard.xl': 'Sciter standard data arrival ok'})
        if 'test/http_standard.xl' in metadata['coverage']['tests']:
            cases.update({'examples/delivery_quote.xl': 'Express delivery 16',
                          'test/http_boundaries.xl': 'Sciter HTTP boundaries ok',
                          'test/http_classic.xl': 'Sciter classic request parameters ok',
                          'test/http_standard.xl': 'Sciter standard request parameters ok'})
        if 'test/script_calls.xl' in metadata['coverage']['tests']:
            cases.update({'examples/order_quote.xl': 'Quote 1340 cents',
                          'test/script_calls.xl': 'Sciter named script calls ok',
                          'test/script_errors.xl': 'Sciter script diagnostics ok',
                          'test/script_reentry.xl': 'Sciter script reentry ok'})
            # Both pinned Linux engines write the intentional parser and
            # exception diagnostics to stdout. Match every line and the sentinel.
            if not windows:
                cases['test/script_errors.xl'] = (
                    "SyntaxError: unexpected token in expression: ')'\n    at <eval>:1\n\n"
                    "Error: bad syntax : Expecting ',', found '<eof>'\n"
                    "line:() \nhere:__^\nfile:((()(1))\n\n"
                    "invalid item\ninvalid item\nSciter script diagnostics ok")
        if 'test/atoms.xl' in metadata['coverage']['tests']:
            cases.update({'examples/reorder.xl': 'Reorder 33 units',
                          'test/atoms.xl': 'Sciter atom names ok',
                          'test/variables.xl': 'Sciter window variables ok',
                          'test/variable_release.xl': 'Sciter variable release ok'})
        if 'test/text_layout.xl' in metadata['coverage']['tests']:
            cases.update({'examples/shipping_label.xl': 'Sciter shipping label ok',
                          'test/text_layout.xl': 'Sciter text layout ok',
                          'test/text_lifetime.xl': 'Sciter text lifetime ok'})
        if 'test/dom_selectors.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dom_selectors.xl': 'Sciter DOM selector example ok',
                          'test/dom_selectors.xl': 'Sciter DOM selectors and callback lifetime ok'})
        if 'test/dom_tree.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dom_tree.xl': 'Sciter DOM tree example ok',
                          'test/dom_tree.xl': 'Sciter DOM tree construction and mutation ok'})
        if 'test/dom_layout.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dom_layout.xl': 'Sciter DOM layout example ok',
                          'test/dom_layout.xl': 'Sciter DOM layout, state and scroll ok'})
        if 'test/dom_events.xl' in metadata['coverage']['tests']:
            cases.update({'examples/dom_events.xl': 'Sciter DOM event example ok',
                          'test/dom_events.xl': 'Sciter DOM event subscriptions ok',
                          'test/dom_event_loop_classic.xl': 'Sciter classic DOM event loop ok',
                          'test/dom_event_loop_standard.xl': 'Sciter standard DOM event loop ok'})
        if 'test/event_payloads.xl' in metadata['coverage']['tests']:
            cases['test/event_payloads.xl'] = 'Sciter typed DOM event payloads ok'
    if args.name == 'leveldb':
        tests = metadata.get('coverage', {}).get('tests', [])
        if 'test/leveldb_resources.xl' in tests:
            cases = {**cases, **LEVELDB_RESOURCES}
            public_headers = sorted((package / 'include').rglob('*.h'))
        if 'test/leveldb_admin.xl' in tests:
            cases = {**cases, **LEVELDB_ADMIN}
        if 'src/leveldb_dependencies.xl' in metadata['artifact']['xlSources']:
            cases = {**cases, 'examples/dependencies.xl': 'leveldb dependencies ok'}
        if 'test/leveldb_sst.xl' in tests:
            cases = {**cases, 'examples/table.xl': 'leveldb table ok', 'test/leveldb_sst.xl': 'leveldb sst boundaries ok'}
        if 'test/leveldb_env.xl' in tests:
            cases = {**cases, 'examples/environment.xl': 'leveldb environment ok',
                     'test/leveldb_env.xl': 'leveldb environment boundaries ok'}
        if 'test/leveldb_iterators.xl' in tests:
            cases = {**cases, 'examples/iterators.xl': 'leveldb iterators ok',
                     'test/leveldb_iterators.xl': 'leveldb iterator boundaries ok'}
        if 'test/leveldb_background.xl' in tests:
            cases = {**cases, 'examples/background.xl': 'leveldb background ok',
                     'test/leveldb_background.xl': 'leveldb background boundaries ok'}
        if 'test/leveldb_file_status.xl' in tests:
            cases.update({'examples/inventory_note.xl': 'B17 24 units saved once',
                          'test/leveldb_file_status.xl': 'leveldb file open status and retained handles ok',
                          'test/leveldb_file_status_errors.xl': 'leveldb file open failures and access guards ok'})
        if 'test/leveldb_shared_log.xl' in tests:
            cases.update({'examples/receiving_log.xl': 'Logged B17 receipt for 24 units',
                          'test/leveldb_shared_log.xl': 'leveldb shared logger lifetime ok'})
        if 'test/leveldb_write_guard.xl' in tests:
            cases.update({'examples/stock_review.xl': 'A17 stock 24, update blocked',
                          'test/leveldb_write_guard.xl': 'leveldb database provider write guards ok'})
        if 'test/leveldb_tasks.xl' in tests:
            cases['test/leveldb_tasks.xl'] = 'leveldb background ticket lifetime ok'
        if 'test/leveldb_slices.xl' in tests:
            cases.update({'examples/tenant_keys.xl': 'leveldb tenant keys ok',
                          'test/leveldb_slices.xl': 'leveldb key slices ok'})
        if 'test/leveldb_separators.xl' in tests:
            cases.update({'examples/index_route.xl': 'Separator aisle/B left 2 right 3',
                          'test/leveldb_separators.xl': 'leveldb separator bounds ok'})
        if 'test/leveldb_read_only.xl' in tests:
            cases.update({'examples/inventory_audit.xl': 'Bin A7 held 48 units, edit refused',
                          'test/leveldb_read_only.xl': 'leveldb read-only environment ok',
                          'test/leveldb_read_only_files.xl': 'leveldb read-only handles ok'})
        if 'test/leveldb_blocks.xl' in tests:
            cases.update({'examples/warehouse_cache.xl': 'Aisle 7 holds 48 units, second read hit cache',
                          'test/leveldb_blocks.xl': 'leveldb cache reads and release counts ok',
                          'test/leveldb_blocks_lifetime.xl': 'leveldb shared block cache lifetime ok'})
        if 'test/leveldb_observe.xl' in tests:
            cases.update({'examples/stock_handoff.xl': 'Stock 48, lock released',
                          'test/leveldb_observe.xl': 'leveldb nested environments ok',
                          'test/leveldb_observe_lifetime.xl': 'leveldb observer dependency pins ok'})
        if 'test/leveldb_memory_log.xl' in tests:
            cases.update({'examples/dispatch_trace.xl': 'N12 ready 1 earlier record dropped',
                          'test/leveldb_memory_log.xl': 'leveldb memory logger bounds ok',
                          'test/leveldb_log_compaction.xl': 'leveldb compaction logger retention ok'})
        if 'test/leveldb_iterator_prefix.xl' in tests:
            cases.update({'examples/bin_audit.xl': 'N12 2 lots 23 crates',
                          'test/leveldb_iterator_prefix.xl': 'leveldb binary prefix cursors ok',
                          'test/leveldb_iterator_wrap.xl': 'leveldb decorated table and error cursors ok'})
        if 'test/leveldb_database_views.xl' in tests:
            cases.update({'examples/decode_manifest.xl': 'B03 moved from D8 to D4',
                          'test/leveldb_database_views.xl': 'leveldb database and snapshot slice ownership ok'})
        if 'test/leveldb_cache_views.xl' in tests:
            cases.update({'examples/bin_lookup.xl': 'Pick B03 from C2',
                          'test/leveldb_cache_views.xl': 'leveldb cache slices and retired handles ok'})
        if 'test/leveldb_table_views.xl' in tests:
            cases.update({'examples/shelf_index.xl': 'B018 is on shelf C2',
                          'test/leveldb_table_views.xl': 'leveldb table slice ownership ok'})
        if 'test/leveldb_batch_views.xl' in tests:
            cases.update({'examples/scan_manifest.xl': 'B017 dispatched, B018 in bin B2',
                          'test/leveldb_batch_views.xl': 'leveldb batch field ownership ok'})
        if 'test/leveldb_append_views.xl' in tests:
            cases.update({'examples/shipment_journal.xl': 'Journal saved B017 and B018',
                          'test/leveldb_append_views.xl': 'leveldb append buffer and slice ok'})
        if 'test/leveldb_partial_reads.xl' in tests:
            cases.update({'examples/recover_records.xl': 'Recovered 2 records, skipped 2 bytes',
                          'test/leveldb_partial_reads.xl': 'leveldb partial read boundaries ok'})
        if 'test/leveldb_read_into.xl' in tests:
            cases.update({'examples/join_labels.xl': 'Combined 2 warehouse labels',
                          'test/leveldb_read_into.xl': 'leveldb bounded file reads ok'})
        if 'test/leveldb_table_status.xl' in tests:
            cases.update({'examples/restock_table.xl': 'Previous catalog has 18 tea packs',
                          'test/leveldb_table_status.xl': 'leveldb table status and retained iterator ok',
                          'test/leveldb_table_status_errors.xl': 'leveldb table invalid footer and closed handles ok'})
        if 'test/leveldb_table_dependencies.xl' in tests:
            cases.update({'examples/price_table.xl': 'Milk 190, tea 240 cents',
                          'test/leveldb_table_dependencies.xl': 'leveldb table dependencies ok'})
        if 'test/leveldb_open_status.xl' in tests:
            cases.update({'examples/start_catalog.xl': 'Catalog initialized once, revision 1',
                          'test/leveldb_open_status.xl': 'leveldb open status and ownership ok',
                          'test/leveldb_manage_status.xl': 'leveldb repair and destroy status ok'})
        if 'test/leveldb_db_status.xl' in tests:
            cases.update({'examples/optional_note.xl': 'Customer note: inherited, hidden, custom, reset',
                          'test/leveldb_db_status.xl': 'leveldb database status ok'})
        if 'test/leveldb_policies.xl' in tests:
            cases.update({'examples/catalog_filter.xl': 'leveldb catalog filter ok',
                          'test/leveldb_policies.xl': 'leveldb policies ok'})
        if 'test/leveldb_memory.xl' in tests:
            cases.update({'examples/preview.xl': 'leveldb preview ok',
                          'test/leveldb_memory.xl': 'leveldb memory environment ok'})
        if 'test/leveldb_cache.xl' in tests:
            cases.update({'examples/response_cache.xl': 'leveldb response cache ok',
                          'test/leveldb_cache.xl': 'leveldb cache handles ok'})
        if 'test/leveldb_batch_status.xl' in tests:
            cases.update({'examples/batch_budget.xl': 'leveldb batch budget ok',
                          'test/leveldb_batch_status.xl': 'leveldb batch and iterator status ok'})
    if args.name == 'libusb' and 'test/descriptors.xl' in metadata.get('coverage', {}).get('tests', []):
        cases = {**cases, 'examples/topology.xl': 'libusb topology ok',
                 'test/descriptors.xl': 'libusb descriptor boundaries ok'}
        public_headers = sorted((package / 'include').glob('*.h'))
        if 'test/events.xl' in metadata['coverage']['tests']:
            cases['test/events.xl'] = 'libusb event integration ok'
        if 'test/hotplug_host.xl' in metadata['coverage']['tests']:
            cases['test/hotplug_host.xl'] = 'libusb hotplug host ok'
        if 'test/event_locks.xl' in metadata['coverage']['tests']:
            cases.update({'test/event_locks.xl': 'libusb event locks ok',
                          'examples/event_loop.xl': 'libusb event loop example ok'})
        if 'test/supplemental_descriptors.xl' in metadata['coverage']['tests']:
            cases['test/supplemental_descriptors.xl'] = 'libusb supplemental descriptor decoders ok'
        if 'test/device_queries.xl' in metadata['coverage']['tests']:
            cases['test/device_queries.xl'] = 'libusb device queries ok'
        if 'test/advanced_io_host.xl' in metadata['coverage']['tests']:
            cases['test/advanced_io_host.xl'] = 'libusb advanced I/O host ok'
        if 'test/context_options_host.xl' in metadata['coverage']['tests']:
            cases.update({'test/context_options_host.xl': 'libusb context options host ok',
                          'examples/context_options.xl': 'libusb context options example ok'})
        if 'examples/logging.xl' in metadata['coverage']['tests']:
            cases['examples/logging.xl'] = 'libusb logging example ok'
        if 'examples/shared_default.xl' in metadata['coverage']['tests']:
            cases['examples/shared_default.xl'] = 'libusb shared default example ok'
        if 'examples/control_setup.xl' in metadata['coverage']['tests']:
            cases['examples/control_setup.xl'] = 'libusb control setup example ok'
        if 'examples/native_transfer.xl' in metadata['coverage']['tests']:
            cases['examples/native_transfer.xl'] = 'libusb native transfer example ok'
        if 'test/iso_status.xl' in metadata['coverage']['tests']:
            cases.update({'test/iso_status.xl': 'libusb ISO packet accounting ok',
                          'examples/audio_dropouts.xl': 'Audio stream lost 1 packet, 336 usable bytes'})
        if 'test/string_descriptors.xl' in metadata['coverage']['tests']:
            cases['test/string_descriptors.xl'] = 'libusb string descriptors ok'
            cases['examples/languages.xl'] = '1033: Sensor\n2052: 传感器'
    jieba_fixture = package / 'test' / 'extra-user-dict.utf8'
    test_fixtures = [jieba_fixture] if args.name == 'jieba' and jieba_fixture.is_file() else []
    if args.name == 'imgui' and 'test/font_faces.xl' in cases:
        test_fixtures.append(package / 'test/fixtures/labels.ttc')
    if args.name == 'imgui' and 'test/font_stack.xl' in cases:
        test_fixtures.append(package / 'test/fixtures/metadata_cid.otf')
    if args.name == 'imgui' and 'test/font_data.xl' in cases:
        test_fixtures.append(package / 'test/fixtures/metrics_fixture.ttf')
    if args.name == 'jieba' and 'test/dictionary.xl' in cases:
        test_fixtures.extend(package / 'test' / name for name in ('dictionary_native.cpp', 'bad-dict.utf8'))
        if 'test/input_errors.xl' in cases:
            test_fixtures.append(package / 'test' / '词典-𠮷.utf8')
        if 'test/counted_text.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in ('crlf-words.utf8', 'crlf-stop.utf8'))
        if 'test/segments.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in
                                 ('sample.hmm', 'broken.hmm', 'empty.utf8', 'segments_native.cpp',
                                  'allocation_failure.hpp'))
        if 'test/frequency_errors.xl' in cases:
            test_fixtures.append(package / 'examples/logistics.utf8')
            test_fixtures.extend(package / 'test' / name for name in
                                 ('frequency.utf8', 'tiny-base.utf8', 'bad-sum.utf8', 'bad-range.utf8',
                                  'bad-hex.utf8', 'bad-user-number.utf8'))
        if 'test/idf_errors.xl' in cases:
            test_fixtures.append(package / 'examples/ticket.idf')
            test_fixtures.extend(package / 'test' / name for name in
                                 ('idf-numbers.idf', 'bad-suffix.idf', 'bad-range.idf', 'bad-finite.idf', 'embedded-zero.idf'))
        if 'test/weight_reload.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in
                                 ('bad-start.hmm', 'bad-transition.hmm', 'bad-emission.hmm'))
    if args.name == 'mysql' and 'test/binlog_changes.xl' in cases:
        test_fixtures.append(package / 'test/binlog_rows.sql')
    if args.name == 'mysql' and 'test/procedures.xl' in cases:
        test_fixtures.append(package / 'test/procedures.sql')
    if args.name == 'postgresql' and 'test/credentials.xl' in cases:
        test_fixtures.append(package / 'test/credentials_native.c')
    if args.name == 'postgresql' and 'test/oauth.xl' in cases:
        test_fixtures.extend((package / 'test/oauth_native.c', package / 'test/oauth_validator.c'))
    if args.name == 'postgresql' and 'test/thread_lock.xl' in cases:
        test_fixtures.append(package / 'test/thread_lock_native.c')
    if args.name == 'postgresql' and 'test/fast_path.xl' in cases:
        test_fixtures.append(package / 'test/fast_path_native.c')
    if args.name == 'freetype' and 'test/face.xl' in cases:
        if 'test/error_codes.xl' in cases:
            test_fixtures.append(package / 'test/error_codes_native.c')
        test_fixtures.append(package / 'test/memory_ownership.c')
        if 'test/outline.xl' in cases:
            test_fixtures.append(package / 'test/outline_ownership.c')
        if 'test/raster.xl' in cases:
            test_fixtures.append(package / 'test/raster_native.c')
        if 'test/stroker.xl' in cases:
            test_fixtures.append(package / 'test/stroker_native.c')
        if 'test/bitmap.xl' in cases:
            test_fixtures.append(package / 'test/bitmap_native.c')
        if 'test/color.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in
                                 ('color_native.c', 'build_color_fixture.py', 'fixtures/color_fixture.ttf'))
        if 'test/variation.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in
                                 ('variation_native.c', 'build_variation_fixtures.py',
                                  'fixtures/variation_fixture.ttf', 'fixtures/master_fixture.pfa'))
        if 'test/sfnt.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in
                                 ('sfnt_native.c', 'build_sfnt_fixtures.py', 'generate_sfnt_constants.py',
                                  'fixtures/sfnt_fixture.ttf', 'fixtures/sfnt_collection.ttc'))
        if 'test/cache.xl' in cases:
            test_fixtures.append(package / 'test' / 'cache_native.c')
        if 'test/svg.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in
                                 ('build_svg_fixture.py', 'fixtures/svg_fixture.ttf'))
        if 'test/svg_hooks.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in
                                 ('svg_hooks_native.c', 'fixtures/svg_hooks_fixture.ttf'))
        if 'test/metadata.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in
                                 ('metadata_native.c', 'build_metadata_fixtures.py', 'generate_metadata_constants.py',
                                  'fixtures/metadata_bitmap.bdf', 'fixtures/metadata_cid.otf',
                                  'fixtures/metadata_tt.ttf', 'fixtures/metadata_win.fnt'))
        if 'test/metrics.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in
                                 ('metrics_native.c', 'build_metrics_fixture.py', 'fixtures/metrics_fixture.ttf'))
        if 'test/computations.xl' in cases:
            test_fixtures.append(package / 'test' / 'computations_native.c')
        if 'test/lcd.xl' in cases:
            test_fixtures.append(package / 'test' / 'lcd_native.c')
        if 'test/font_stream.xl' in cases:
            test_fixtures.append(package / 'test' / 'font_stream_native.c')
        if 'test/attachment.xl' in cases:
            test_fixtures.extend(package / 'test' / name for name in
                                 ('attachment_native.c', 'fixtures/attachment_fixture.afm'))
        if 'test/sizes.xl' in cases:
            test_fixtures.append(package / 'test' / 'sizes_native.c')
    if args.name == 'webview' and 'test/file_navigation.xl' in cases:
        test_fixtures.append(package / 'examples/dispatch_manual.html')
    if args.name == 'webview' and 'test/status.xl' in cases:
        test_fixtures.extend(package / 'test' / name for name in ('embedding.c', 'unavailable.xl'))
    if args.name == 'rabbitmq' and 'test/channels.xl' in cases:
        test_fixtures.append(package / 'test/channel_lifetime_native.c')
        public_headers = sorted((package / 'include').glob('*.h'))
    if args.name == 'rabbitmq' and 'test/publisher.xl' in cases:
        test_fixtures.append(package / 'test/publisher_events_native.c')
    if args.name == 'rabbitmq' and 'test/fields.xl' in cases:
        test_fixtures.append(package / 'test/field_codec_native.c')
    if args.name == 'rabbitmq' and 'test/properties.xl' in cases:
        test_fixtures.append(package / 'test/message_properties_native.c')
    if args.name == 'rabbitmq' and 'test/consumers.xl' in cases:
        test_fixtures.append(package / 'test/consumer_frames_native.c')
    if args.name == 'rabbitmq' and 'test/tls.xl' in cases:
        test_fixtures.append(package / 'test/tls_native.c')
    if args.name == 'rabbitmq' and 'test/wire.xl' in cases:
        test_fixtures.append(package / 'test/wire_native.c')
    if args.name == 'rabbitmq' and 'test/update_secret.xl' in cases:
        test_fixtures.append(package / 'test/update_peer.py')
    if args.name == 'rabbitmq' and 'test/uri.xl' in cases:
        test_fixtures.append(package / 'test/uri_native.c')
    if args.name == 'rocksdb' and 'test/rocksdb_columns.xl' in cases:
        test_fixtures.append(package / 'test/rocksdb_columns_native.c')
        if 'test/rocksdb_recovery.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_recovery_native.c')
        if 'test/rocksdb_transactions.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_transactions_native.c')
        if 'test/rocksdb_indexed.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_indexed_native.c')
        if 'test/rocksdb_sst.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_sst_native.c')
        if 'test/rocksdb_options.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_options_native.c')
        if 'test/rocksdb_merge_values.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_merge_native.cc')
        if 'test/rocksdb_filter.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_filter_native.cc')
        if 'test/rocksdb_service.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_service_native.cc')
        if 'test/rocksdb_events.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_events_native.cc')
        if 'test/rocksdb_log.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_log_native.c')
        if 'test/rocksdb_configuration.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_configuration_native.c')
        if 'test/rocksdb_cache.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_storage_native.c')
            storage_source = (package / 'src/rocksdb_storage.xl').read_text(encoding='utf-8')
            storage_symbols = set(re.findall(r'extern "(rocksdb_\w+)" @header', storage_source))
        if 'test/rocksdb_batches.xl' in cases:
            test_fixtures.append(package / 'test/rocksdb_batch_native.c')
    if args.name == 'pdf' and 'test/object_graph.xl' in cases:
        test_fixtures.append(package / 'test/stream_native.c')
    if args.name == 'pdf' and 'test/writing.xl' in cases:
        test_fixtures.append(package / 'test/writing_native.c')
    if args.name == 'pdf' and 'test/drawing.xl' in cases:
        test_fixtures.append(package / 'test/drawing_native.c')
    if args.name == 'pdf' and 'test/resources.xl' in cases:
        test_fixtures.append(package / 'test/resources_native.c')
    if args.name == 'pdf' and 'test/fonts.xl' in cases:
        test_fixtures.append(package / 'test/fonts_native.c')
    if 'test/metadata_text.xl' in cases:
        pdf_text_generator = package / 'test/metadata_text_fixtures.py'
        test_fixtures.append(pdf_text_generator)
    if args.name == 'pdf' and 'test/copying.xl' in cases:
        test_fixtures.append(package / 'test/copy_native.c')
    if args.name == 'pdf' and 'test/output.xl' in cases:
        test_fixtures.append(package / 'test/io_native.c')
    if args.name == 'pdf' and 'test/format.xl' in cases:
        test_fixtures.append(package / 'test/format_native.c')
    if 'test/window_configuration.xl' in cases:
        sciter_fixtures = package / 'test' / 'fixtures'
        test_fixtures.extend(sciter_fixtures / name for name in
                             ('classic.htm', 'classic.tis', 'standard.htm', 'standard.js'))
    if args.name == 'sciter' and 'test/archive_standard.xl' in cases:
        test_fixtures.extend((package / 'test/archive_fixture.xl', package / 'test/archive_native.cpp',
                              sciter_fixtures / 'stock.sar.hex', sciter_fixtures / 'stock.sar'))
    if args.name == 'sciter' and 'test/element_asset_standard.xl' in cases:
        test_fixtures.append(package / 'test/element_asset_fixture.xl')
    if args.name == 'sciter' and 'test/assets_standard.xl' in cases:
        test_fixtures.append(package / 'test/assets_fixture.xl')
    if args.name == 'sciter' and 'test/master_css_standard.xl' in cases:
        test_fixtures.append(package / 'test/master_css_fixture.xl')
    if args.name == 'sciter' and 'test/behavior_standard.xl' in cases:
        test_fixtures.append(package / 'test/behavior_fixture.xl')
    if args.name == 'sciter' and 'test/control_standard.xl' in cases:
        test_fixtures.extend((package / 'test/control_fixture.xl', package / 'test/control_native.cpp'))
    if args.name == 'sciter' and 'test/sort_standard.xl' in cases:
        test_fixtures.extend((package / 'test/sort_fixture.xl', package / 'test/sort_native.cpp'))
    if args.name == 'sciter' and 'test/envelope_standard.xl' in cases:
        test_fixtures.extend((package / 'test/envelope_fixture.xl', package / 'test/envelope_native.cpp'))
    if args.name == 'sciter' and 'test/diagnostics.xl' in cases:
        test_fixtures.append(package / 'test/diagnostic_native.cpp')
    if args.name == 'sciter' and 'test/popup_standard.xl' in cases:
        test_fixtures.extend((package / 'test/popup_fixture.xl', package / 'test/popup_native.cpp'))
    if args.name == 'sciter' and 'test/bitmap.xl' in cases:
        test_fixtures.append(package / 'test/bitmap_native.cpp')
    if args.name == 'sciter' and 'test/egl_events.xl' in cases:
        test_fixtures.append(package / 'test/egl_native.cpp')
    if args.name == 'sciter' and 'test/gtk_widget.xl' in cases:
        test_fixtures.append(package / 'test/gtk_widget.cpp')
    if args.name == 'sciter' and 'test/directx.xl' in cases:
        test_fixtures.append(package / 'test/directx_native.cpp')
    if args.name == 'sciter' and 'test/win32_host.xl' in cases:
        test_fixtures.append(package / 'test/win32_host_native.cpp')
    if args.name == 'sciter' and 'test/factories.xl' in cases:
        test_fixtures.append(package / 'test/factory_native.cpp')
    if args.name == 'sciter' and 'test/pump_messages.xl' in cases:
        test_fixtures.append(package / 'test/pump_native.cpp')
    if args.name == 'sciter' and 'test/child_window.xl' in cases:
        test_fixtures.append(package / 'test/child_window_native.cpp')
    if args.name == 'sciter' and 'test/links_standard.xl' in cases:
        test_fixtures.extend((package / 'test/links_fixture.xl', package / 'test/links_native.cpp'))
    if args.name == 'sciter' and 'test/arrival_standard.xl' in cases:
        test_fixtures.extend((package / 'test/arrival_fixture.xl', package / 'test/arrival_native.cpp'))
    if args.name == 'sciter' and 'test/http_standard.xl' in cases:
        test_fixtures.append(package / 'test/http_fixture.xl')
    if 'test/dom_events.xl' in cases:
        test_fixtures.append(package / 'test/dom_event_loop_fixture.xl')
    if args.name == 'sciter' and 'test/resource_handler.xl' in cases:
        test_fixtures.extend((package / 'test/resource_delayed_fixture.xl', package / 'test/resources_native.cpp'))
    if args.name == 'sciter':
        # A new example can be packaged but omitted from both the manifest and the case table.
        entry_points = {source.relative_to(package).as_posix()
                        for folder in ('examples', 'test')
                        for source in (package / folder).glob('*.xl')
                        if re.search(r'(?m)^[ \t]*(?:export[ \t]+)?func[ \t]+main\s*\(',
                                     source.read_text(encoding='utf-8-sig'))}
        missing = entry_points - cases.keys()
        if missing:
            raise SystemExit(f"Sciter entry points missing from verification: {sorted(missing)}")
    files = [*engine, manifest, *sorted(native.iterdir()), *sorted((package / 'src').glob('*.xl')),
             *sorted(file for file in (package / 'resources').glob('**/*') if file.is_file()),
             *test_fixtures, *public_headers,
             *(package / case for case in cases)]
    hashes = {file: sha256(file) for file in files}
    environ = os.environ.copy()
    try:
        tls_profile = mysql_tls_profile(environ, args.name == 'mysql' and 'test/tls_connection.xl' in cases)
    except ValueError as exc:
        parser.error(str(exc))
    if args.mysql_bulk_only:
        environ['XLANG_MYSQL_REQUIRE_BATCH'] = '1'
    if args.name == 'imgui':
        environ.pop('XLANG_IMGUI_DEMO', None)
        if 'test/font_faces.xl' in cases:
            environ['XLANG_IMGUI_COLLECTION'] = str(package / 'test/fixtures/labels.ttc')
        if 'test/font_stack.xl' in cases:
            environ['XLANG_IMGUI_PRIMARY'] = str(package / 'test/fixtures/metadata_cid.otf')
        if 'test/font_data.xl' in cases:
            environ['XLANG_IMGUI_FONT'] = str(package / 'test/fixtures/metrics_fixture.ttf')
    if args.name == 'glad':
        environ.pop('XLANG_GLAD_REPORT', None)
    environ.pop('XLANG_KV_PREPARE_READY', None)
    environ.pop('XLANG_PACKAGE_PATH', None)
    if args.package_root:
        environ['XLANG_PACKAGE_PATH'] = str(package_root)
    if args.name == 'mongodb':
        environ['XLANG_MONGODB_TEST_COLLECTION'] = 'xlang_' + uuid.uuid4().hex
        environ['XLANG_MONGODB_QUIET_REPORT'] = '1'
    if args.name == 'rabbitmq':
        environ.pop('XLANG_RABBIT_HEALTH_QUEUE', None)
        environ['XLANG_RABBIT_QUEUE'] = 'xlang_' + uuid.uuid4().hex
    if args.name == 'freetype':
        environ['XLANG_FONT_FIXTURE'] = str(package / 'resources' / 'font_fixture.ttf')
        if 'test/pfr.xl' in cases:
            environ['XLANG_PFR_FIXTURE'] = str(package / 'test' / 'fixtures' / 'spacing.pfr')
        if 'test/color.xl' in cases:
            environ['XLANG_COLOR_FONT_FIXTURE'] = str(package / 'test' / 'fixtures' / 'color_fixture.ttf')
        if 'test/variation.xl' in cases:
            environ['XLANG_VAR_FONT_FIXTURE'] = str(package / 'test' / 'fixtures' / 'variation_fixture.ttf')
            environ['XLANG_MM_FONT_FIXTURE'] = str(package / 'test' / 'fixtures' / 'master_fixture.pfa')
        if 'test/sfnt.xl' in cases:
            environ['XLANG_SFNT_FONT_FIXTURE'] = str(package / 'test' / 'fixtures' / 'sfnt_fixture.ttf')
            environ['XLANG_SFNT_TTC_FIXTURE'] = str(package / 'test' / 'fixtures' / 'sfnt_collection.ttc')
        if 'test/svg.xl' in cases:
            environ['XLANG_SVG_FONT_FIXTURE'] = str(package / 'test' / 'fixtures' / 'svg_fixture.ttf')
        if 'test/svg_hooks.xl' in cases:
            environ['XLANG_SVG_HOOKS_FIXTURE'] = str(package / 'test' / 'fixtures' / 'svg_hooks_fixture.ttf')
        if 'test/metadata.xl' in cases:
            environ['XLANG_METADATA_FIXTURES'] = str(package / 'test' / 'fixtures')
        if 'test/metrics.xl' in cases:
            environ['XLANG_METRICS_FIXTURE'] = str(package / 'test' / 'fixtures' / 'metrics_fixture.ttf')
        if 'test/attachment.xl' in cases:
            environ['XLANG_ATTACHMENT_FIXTURE'] = str(package / 'test' / 'fixtures' / 'attachment_fixture.afm')
    if args.name == 'jieba':
        environ['XLANG_JIEBA_DICT'] = str(package / 'resources')
        if 'test/dictionary.xl' in cases:
            environ['XLANG_JIEBA_BAD_DICT'] = str(package / 'test/bad-dict.utf8')
        if 'test/segments.xl' in cases:
            environ['XLANG_JIEBA_FIXTURES'] = str(package / 'test')
        if test_fixtures:
            environ['XLANG_JIEBA_USER_DICT_FIXTURE'] = str(jieba_fixture)
    if args.name == 'sciter':
        for key in ('CHART', 'TREND', 'LABEL', 'ICONS'):
            environ.pop('XLANG_SCITER_' + key, None)
        environ['XLANG_SCITER_ENGINES'] = str(package / 'resources')
        if 'test/window_configuration.xl' in cases:
            sciter_window_fixtures(environ, sciter_fixtures, windows)
    results = []
    path_prefix = '中文-'
    if args.name in KV_NAMES and windows:
        path_prefix = ''
        for candidate in ('中文-', 'é-'):
            try:
                if candidate.encode('mbcs').decode('mbcs') == candidate:
                    path_prefix = candidate
                    break
            except UnicodeError:
                continue
    if args.name == 'leveldb' and 'test/leveldb_env.xl' in cases:
        environ['XLANG_LEVELDB_TEST_BASENAME'] = f'{path_prefix}renamed.bin'

    with tempfile.TemporaryDirectory(prefix=f'xlang-{args.name}-test-') as directory, ExitStack() as fixtures:
        if 'test/connect_options.xl' in cases:
            stalled_peer = fixtures.enter_context(socket.socket())
            stalled_peer.bind(('127.0.0.1', 0))
            stalled_peer.listen(8)
            environ['XLANG_RABBIT_HANDSHAKE_PORT'] = str(stalled_peer.getsockname()[1])
        work = Path(directory)
        for library in native.iterdir():
            shutil.copy2(library, work)
        if args.name == 'webview' and 'test/file_navigation.xl' in cases:
            manual = work / '出库 #4 %20.html'
            shutil.copyfile(package / 'examples/dispatch_manual.html', manual)
            environ['XLANG_WEBVIEW_MANUAL'] = str(manual)
        deploy_env = environ.copy()
        deploy_env.pop('XLANG_PACKAGE_PATH', None)
        deploy_env[library_path] = str(work)
        if args.name == 'mongodb' and 'test/json_files.xl' in cases:
            for name in ('items.json', '入库单.json'):
                (work / name).write_text('{"sku":"甲"}\n{"sku":"B"}\n', encoding='utf-8')
            environ['XLANG_MONGODB_JSON_FIXTURES'] = deploy_env['XLANG_MONGODB_JSON_FIXTURES'] = str(work)
        if windows and args.name == 'pdf' and 'test/format.xl' in cases:
            temporary = work / '临时目录'
            temporary.mkdir()
            environ['TEMP'] = deploy_env['TEMP'] = str(temporary)
        if args.name == 'pdf' and 'test/fonts.xl' in cases:
            for name, key in (('OpenSans-Regular.ttf', 'XLANG_PDF_FONT_FIXTURE'),
                              ('字体.ttf', 'XLANG_PDF_UNICODE_FONT_FIXTURE')):
                fixture = work / name
                shutil.copy2(pdf_font_fixture, fixture)
                environ[key] = deploy_env[key] = str(fixture)
        if 'test/metadata_text.xl' in cases:
            text_fixtures = work / 'pdf-text-fixtures'
            subprocess.run([sys.executable, pdf_text_generator, text_fixtures], check=True, timeout=args.timeout)
            environ['XLANG_PDF_TEXT_FIXTURES'] = deploy_env['XLANG_PDF_TEXT_FIXTURES'] = str(text_fixtures)
        if args.name == 'sciter':
            deployed_engines = work / 'resources'
            shutil.copytree(package / 'resources', deployed_engines)
            deploy_env['XLANG_SCITER_ENGINES'] = str(deployed_engines)
            if 'test/window_configuration.xl' in cases:
                deployed_fixtures = work / 'sciter-fixtures'
                shutil.copytree(sciter_fixtures, deployed_fixtures)
                sciter_window_fixtures(deploy_env, deployed_fixtures, windows)
        if 'test/attachment.xl' in cases:
            unicode_attachment = work / '字距.afm'
            shutil.copy2(environ['XLANG_ATTACHMENT_FIXTURE'], unicode_attachment)
            environ['XLANG_ATTACHMENT_UNICODE_FIXTURE'] = str(unicode_attachment)
            deploy_env['XLANG_ATTACHMENT_UNICODE_FIXTURE'] = str(unicode_attachment)

        def executable_name(case):
            path = Path(case)
            # Several examples share a file name with their tests.
            if args.name in ('sciter', 'freetype') and args.jobs > 1:
                return path.parent.name + '_' + path.stem
            return path.stem

        def inspect_imports(case, executable):
            read_write = case in ('test/rocksdb_options.xl', 'test/rocksdb_write_settings.xl')
            configuration = case in ('examples/tuning.xl', 'test/rocksdb_configuration.xl',
                                     'test/rocksdb_statistics.xl', 'test/rocksdb_maintenance.xl',
                                     'test/rocksdb_history_low.xl')
            storage = case in ('examples/cache.xl', 'test/rocksdb_cache.xl', 'test/rocksdb_tables.xl',
                               'test/rocksdb_storage_paths.xl', 'test/rocksdb_storage_limits.xl',
                               'test/rocksdb_storage_lifetime.xl')
            if args.rocksdb_imports and (read_write or configuration or storage):
                command = ['objdump', '-p'] if windows else ['nm', '-D', '--undefined-only']
                imports = subprocess.check_output([*command, str(executable)], timeout=args.timeout)
                exported = set(re.findall(r'\b(rocksdb_\w+)\b', imports.decode('utf-8', 'replace')))
                if storage:
                    names = exported & storage_symbols
                    target = storage_imports
                else:
                    group = (r'(?:read|write)options' if read_write else
                             r'(?:options|compactoptions|wait_for_compact_options|(?:fifo|universal)_compaction_options|statistics_histogram_data)')
                    names = {name for name in exported if re.fullmatch(rf'rocksdb_{group}_\w+', name)}
                    target = option_imports if read_write else configuration_imports
                return target, {'sha256': sha256(executable), 'imports': sorted(names)}

        def qualify(item):
            case, expected = item
            filename = executable_name(case) + ('.exe' if windows else '')
            with case_outputs(work, filename) as (executable, output):
                return qualify_case(case, expected, executable, output)

        def qualify_case(case, expected, executable, output):
            # Each case needs its own environment, even during the restart test.
            run_env, program_env = environ.copy(), deploy_env.copy()
            if args.name == 'mysql':
                for env in (run_env, program_env):
                    env.pop('XLANG_MYSQL_DUMP_DEBUG', None)
                    env['XLANG_MYSQL_TEST_MAINTENANCE'] = args.mysql_maintenance_only or ''
            apply_mysql_tls_profile(case, tls_profile, run_env, program_env)
            source = package / case
            run([cli, 'check', source], run_env, cli.parent, timeout=args.timeout)
            if args.name == 'mongodb' and case in ('test/isolated_users.xl', 'examples/role_audit.xl'):
                # Never aim account operations at the configured test database.
                for child in (run_env, program_env):
                    child['XLANG_MONGODB_TEST_DB'] = 'xlang_users_' + uuid.uuid4().hex
                    if case == 'test/isolated_users.xl':
                        child['XLANG_MONGODB_FIXTURE_VALUE'] = uuid.uuid4().hex
            if args.name == 'jieba' and case == 'test/dictionary_refresh.xl':
                run_env['XLANG_JIEBA_CACHE_FIXTURE'] = str(output / 'dictionary-jit.utf8')
                program_env['XLANG_JIEBA_CACHE_FIXTURE'] = str(output / 'dictionary-aot.utf8')
            if args.name in KV_NAMES:
                run_env['XLANG_KV_PATH'] = str(output / f'{path_prefix}{source.stem}-jit-db')
                program_env['XLANG_KV_PATH'] = str(output / f'{path_prefix}{source.stem}-aot-db')
            if args.name == 'leveldb' and case == 'test/leveldb_background.xl':
                run_env['TEST_TMPDIR'] = run_env['XLANG_KV_PATH']
                program_env['TEST_TMPDIR'] = program_env['XLANG_KV_PATH']
            if args.name == 'pdf':
                # Always audit the generated fixture, independent of user input.
                run_env.pop('XLANG_PDF_INPUT', None)
                program_env.pop('XLANG_PDF_INPUT', None)
                run_env['XLANG_PDF_FIXTURE'] = str(output / f'{path_prefix}{source.stem}-jit.pdf')
                program_env['XLANG_PDF_FIXTURE'] = str(output / f'{path_prefix}{source.stem}-aot.pdf')
            numeric_lines = FREETYPE_TRACES.get(case, 0) if args.name == 'freetype' else 0
            failure = ({'expected_exit': 1, 'diagnostic': 'Sciter window failure sentinel'}
                       if args.name == 'sciter' and case == 'test/window_unwind.xl' else {})
            if args.name == 'mongodb':
                if case == 'examples/catalog_budget.xl':
                    failure['storage_budget'] = True
                elif case in ('test/bson_pipe.xl', 'test/bson_owned_pipe.xl'):
                    failure['stdin'] = (b'\x0e\0\0\0\x10qty\0\r\n\x1a\0\0'
                                        b'\x05\0\0\0\0\x0f\0\0\0')
                elif case in ('test/json_pipe.xl', 'test/json_owned_pipe.xl'):
                    failure['stdin'] = '{"tag":"甲乙"}\n{"tag":'.encode('utf-8')
                elif case == 'examples/scan_dispatches.xl':
                    failure['stdin'] = '{"state":"ready","grams":750}\n{"state":"hold"}\n{"state":"ready","grams":500}\n'
                elif case == 'examples/receive_pipe.xl':
                    failure['stdin'] = ('{"units":5}\n{"units":0}\n{"units":{"$numberLong":"12"}}\n'
                                        '{"units":"4"}\n')
            if case == 'test/rocksdb_restart.xl':
                interrupt_prepared_writer([cli, 'run', source], run_env, cli.parent, args.timeout)
            prefix = []
            if args.name == 'rabbitmq' and case in ('test/block_notices.xl', 'examples/pause_orders.xl'):
                prefix = [sys.executable, package / 'test/update_peer.py', 'pressure']
            if args.name == 'rabbitmq' and case in ('test/update_secret.xl', 'examples/renew_worker.xl'):
                scenario = 'test' if case.startswith('test/') else 'worker'
                prefix = [sys.executable, package / 'test/update_peer.py', scenario]
            jit_output = check_output([*prefix, cli, 'run', source], run_env, cli.parent, expected, args.timeout,
                                      numeric_lines, **failure)
            run([cli, 'build', source, '-o', executable], run_env, cli.parent, timeout=args.timeout)
            if case == 'test/rocksdb_restart.xl':
                interrupt_prepared_writer([executable], program_env, work, args.timeout)
            aot_output = check_output([*prefix, executable], program_env, work, expected, args.timeout,
                                      numeric_lines, **failure)
            if jit_output != aot_output:
                raise RuntimeError(f'{source} printed different JIT and standalone AOT output')
            if args.name in KV_NAMES and not all(
                Path(context['XLANG_KV_PATH']).is_dir() for context in (run_env, program_env)
            ):
                raise RuntimeError(f'{source} opened a different database path')
            return case, inspect_imports(case, executable)

        execute = reporting_cases(qualify, len(cases), sys.stderr) if args.progress else qualify
        if args.jobs > 1:
            if len({executable_name(case).casefold() for case in cases}) != len(cases):
                raise RuntimeError('Concurrent cases need unique executable names and database paths')
            completed = qualify_parallel(execute, cases, args.jobs)
        else:
            completed = map(execute, cases.items())
        for case, imports in completed:
            if imports is not None:
                target, record = imports
                target[case] = record
            results.append({'case': case, 'check': True, 'jit': True, 'aot': True})

    if any(sha256(file) != expected for file, expected in hashes.items()):
        raise RuntimeError('A compiler or package input changed during qualification')
    report = {'package': args.name, 'platform': metadata['native']['platform'],
              'backend_version': metadata['native']['version'], 'installed_resolver': args.package_root is None,
              'runtime_sha256': {file.name: hashes[file] for file in engine},
              'manifest_sha256': hashes[manifest],
              'native_sha256': {file.name: hashes[file] for file in sorted(native.iterdir())},
              'resource_sha256': {file.relative_to(package).as_posix(): hashes[file] for file in files
                                  if file.is_relative_to(package / 'resources')},
              'fixture_sha256': {file.relative_to(package).as_posix(): hashes[file] for file in test_fixtures},
              'source_sha256': {file.relative_to(package).as_posix(): hashes[file] for file in files
                                if file.is_relative_to(package) and file.suffix == '.xl'},
              'results': results}
    if public_headers:
        report['header_sha256'] = {file.relative_to(package).as_posix(): hashes[file] for file in public_headers}
    if args.rocksdb_imports:
        report['option_imports'] = option_imports
        if configuration_imports:
            report['configuration_imports'] = configuration_imports
        if storage_imports:
            report['storage_imports'] = storage_imports
    if args.mysql_bulk_only:
        report['mysql_bulk_required'] = True
    if args.mysql_tls_only:
        report['mysql_tls_only'] = True
    if args.name == 'mysql' and 'test/tls_connection.xl' in cases:
        report['mysql_tls_other_ca'] = bool(os.environ.get('XLANG_MYSQL_TLS_OTHER_CA'))
        if tls_profile:
            report['mysql_dedicated_tls_profile'] = True
    if args.mysql_maintenance_only:
        report['mysql_maintenance_only'] = args.mysql_maintenance_only
    if args.mysql_metrics_only:
        report['mysql_metrics_only'] = True
    if args.mysql_encoding_only:
        report['mysql_encoding_only'] = True
    if args.mysql_attributes_only:
        report['mysql_attributes_only'] = True
    if args.mysql_local_only:
        report['mysql_local_only'] = True
    if args.mysql_pending_only:
        report['mysql_pending_only'] = True
    if args.mysql_direct_only:
        report['mysql_direct_only'] = True
    result = json.dumps(report, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(result, encoding='utf-8')
    print(result, end='')


if __name__ == '__main__':
    main()
