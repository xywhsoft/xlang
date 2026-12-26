"""Stage a postgresql package from a matching host libpq SDK and runtime."""

import argparse
import hashlib
import json
from pathlib import Path
import platform
import shutil
import subprocess


BINDING = Path(__file__).resolve().parents[1] / 'lib/bindings/postgresql'


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def windows_crt(path):
    report = subprocess.check_output(['objdump', '-p', str(path)], text=True)
    libraries = {line.split('DLL Name:', 1)[1].strip().lower()
                 for line in report.splitlines() if 'DLL Name:' in line}
    families = []
    if 'ucrtbase.dll' in libraries or any(name.startswith('api-ms-win-crt-stdio-') for name in libraries):
        families.append('ucrt')
    if 'msvcrt.dll' in libraries:
        families.append('msvcrt')
    if len(families) != 1:
        raise ValueError('libpq must declare a single supported Windows stdio runtime (UCRT or MSVCRT)')
    return families[0]


def windows_thread_runtime(native):
    # GCC's emulated TLS needs pthreads. Use the client's matching winpthreads
    # when it ships one, instead of implicitly pulling in a different CRT.
    threads = native / 'libwinpthread-1.dll'
    return ['-no-pthread', '-lgcc', threads] if threads.is_file() else []


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--libpq', type=Path, required=True)
    parser.add_argument('--headers', type=Path, required=True)
    parser.add_argument('--runtime-headers', type=Path)
    parser.add_argument('--license', type=Path, required=True)
    parser.add_argument('--native-version', required=True)
    parser.add_argument('--dependency', type=Path, action='append', default=[])
    parser.add_argument('--notice', type=Path, action='append', default=[])
    args = parser.parse_args()
    host = platform.system()
    if host not in ('Windows', 'Linux') or platform.machine().lower() not in ('x86_64', 'amd64'):
        parser.error('Expected Windows x64 or Linux x86_64')
    windows = host == 'Windows'
    platform_name = 'win_x64' if windows else 'linux_x64'
    bridge = 'xlang_pg.dll' if windows else 'libxlang_pg.so'
    client = 'libpq.dll' if windows else 'libpq.so.5'
    destination = args.package_root.resolve() / 'postgresql'
    if destination.exists():
        parser.error(f'Use a fresh package root: {destination} already exists')
    inputs = [args.libpq.resolve(strict=True), *(path.resolve(strict=True) for path in args.dependency)]
    headers = args.headers.resolve(strict=True)
    public_header = headers / 'libpq-fe.h'
    public_headers = ('libpq-fe.h', 'libpq-events.h', 'postgres_ext.h', 'libpq/libpq-fs.h')
    missing_headers = [name for name in public_headers if not (headers / name).is_file()]
    if missing_headers:
        parser.error(f'Incomplete libpq headers: {", ".join(missing_headers)}')
    if 'PQfnBounded(' not in public_header.read_text(encoding='utf-8'):
        parser.error('Use libpq built with lib/bindings/postgresql/patches/bounded-fast-path.patch')
    runtime_headers = args.runtime_headers or BINDING.parents[2] / 'release' / platform_name / 'include'
    if not (runtime_headers / '__xl_runtime/xrt_decl.h').is_file():
        parser.error('--runtime-headers must point to the matching xlang SDK include directory')
    license_file = args.license.resolve(strict=True)
    if len({path.name for path in args.notice}) != len(args.notice):
        parser.error('Use distinct notice-file names')
    notices = [path.resolve(strict=True) for path in args.notice]
    if len({client, bridge, *(path.name for path in inputs[1:])}) != len(inputs) + 1:
        parser.error('Duplicate runtime file name')
    try:
        crt = windows_crt(inputs[0]) if windows else None
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.error(str(error))

    native = destination / 'native'
    native.mkdir(parents=True)
    shutil.copy2(inputs[0], native / client)
    for dependency in inputs[1:]:
        shutil.copy2(dependency, native / dependency.name)
    options = (['-DXL_PG_BUILD_DLL', '-static-libgcc', '-Wl,--disable-auto-import', f'-mcrtdll={crt}'] if windows else
               ['-fPIC', '-Wl,-z,defs', '-Wl,-rpath,$ORIGIN'])
    subprocess.run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared',
                    *options, '-isystem', str(headers), '-isystem', str(runtime_headers.resolve()),
                    *(str(BINDING / f'native/{name}.c') for name in
                      ('pg_binding', 'pg_observers', 'pg_stdio', 'pg_credentials', 'pg_oauth')),
                    str(native / client), *(windows_thread_runtime(native) if windows else []),
                    '-o', str(native / bridge)], check=True)
    if windows and windows_crt(native / bridge) != crt:
        parser.error('The staged bridge and libpq use different Windows stdio runtimes')
    shutil.copytree(BINDING / 'src', destination / 'src')
    shutil.copytree(BINDING / 'examples', destination / 'examples')
    shutil.copytree(BINDING / 'test', destination / 'test')
    (destination / 'include').mkdir()
    for name in ('pg_binding.h', 'pg_observers.h', 'pg_stdio.h', 'pg_credentials.h', 'pg_oauth.h'):
        shutil.copy2(BINDING / 'native' / name, destination / 'include')
    for name in public_headers:
        public_header = destination / 'include' / name
        public_header.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(headers / name, public_header)
    shutil.copy2(BINDING / 'README.md', destination)
    shutil.copy2(license_file, destination / 'LICENSE.libpq')
    if notices:
        (destination / 'notices').mkdir()
        for original, file in zip(args.notice, notices):
            shutil.copy2(file, destination / 'notices' / original.name)
    manifest = {
        'format': 'xlang-package-1', 'name': 'postgresql', 'version': '2.20.0',
        'abiVersion': '1', 'kind': 'demo6-extlib',
        'artifact': {'kind': 'source', 'xlSources': ['src/postgresql.xl', 'src/execution.xl',
                                                    'src/large_object.xl', 'src/options.xl',
                                                    'src/observers.xl', 'src/diagnostics.xl', 'src/results.xl',
                                                    'src/encoding.xl', 'src/legacy.xl', 'src/stdio.xl',
                                                    'src/credentials.xl', 'src/oauth.xl', 'src/fast_path.xl',
                                                    'src/constants.xl'],
                     'includeDirs': ['include'], 'xrtModules': []},
        'coverage': {'mode': 'suite', 'tests': ['test/queries.xl', 'examples/prepared_copy.xl',
                                              'test/execution.xl', 'examples/large_object.xl',
                                              'test/objects_options.xl', 'examples/notices.xl',
                                              'test/observers.xl', 'examples/result_construction.xl',
                                              'test/text_lengths.xl', 'examples/scanner_labels.xl',
                                              'test/result_construction.xl', 'examples/probe.xl', 'test/probe_and_encoding.xl',
                                              'examples/legacy_copy.xl', 'test/legacy.xl',
                                              'examples/output_trace.xl', 'test/output_trace.xl',
                                              'examples/credentials.xl', 'test/credentials.xl',
                                              'examples/oauth.xl', 'test/oauth.xl',
                                              'examples/thread_lock.xl', 'test/thread_lock.xl',
                                              'examples/fast_path.xl', 'test/fast_path.xl',
                                              'examples/transactions.xl', 'test/transactions.xl',
                                              'examples/replenishment.xl', 'test/chunks.xl', 'test/chunk_errors.xl',
                                              'examples/receipts_csv.xl', 'test/copy_stream.xl', 'test/copy_cleanup.xl',
                                              'examples/dispatch_notice.xl', 'test/notifications.xl',
                                              'test/notification_errors.xl',
                                              'examples/label_attachment.xl', 'test/object_stream.xl',
                                              'test/object_stream_errors.xl',
                                              'test/row_stream.xl', 'test/row_stream_errors.xl', 'examples/bin_totals.xl',
                                              'examples/stock_deadline.xl', 'test/timed_query.xl',
                                              'test/timed_cancel.xl', 'test/timed_guards.xl',
                                              'examples/order_batch.xl', 'test/pipeline.xl',
                                              'test/pipeline_errors.xl', 'test/pipeline_guards.xl',
                                              'test/constants.xl']},
        'links': [f'native/{client}', f'native/{bridge}'],
        'loadlibs': [f'native/{client}', f'native/{bridge}'], 'dependencies': [],
        'native': {'singleton': False, 'loadName': bridge, 'version': args.native_version,
                   'linkage': 'dynamic', 'platform': platform_name,
                   'sha256': sha256(native / bridge)},
    }
    (destination / 'xlang.package.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    receipt = {path.name: sha256(path) for path in sorted(native.iterdir())}
    print(json.dumps({'package': str(destination), 'runtime_sha256': receipt}, indent=2))


if __name__ == '__main__':
    main()
