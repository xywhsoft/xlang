"""Check, run and deploy a native xlang package with its documented fixtures."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import uuid


CASES = {
    'leveldb': {'examples/basic.xl': 'leveldb persistence ok', 'test/boundaries.xl': 'leveldb boundaries ok'},
    'rocksdb': {'examples/basic.xl': 'rocksdb persistence ok', 'test/boundaries.xl': 'rocksdb boundaries ok'},
    'postgresql': {'examples/query.xl': 'PostgreSQL query ok', 'test/queries.xl': 'PostgreSQL queries ok'},
    'mysql': {'examples/query.xl': 'MySQL query ok', 'test/integration.xl': 'MySQL integration ok'},
    'mongodb': {'examples/query.xl': 'MongoDB query ok', 'test/integration.xl': 'MongoDB integration ok'},
    'rabbitmq': {'examples/message.xl': 'RabbitMQ message ok', 'test/integration.xl': 'RabbitMQ integration ok'},
}
REQUIRED_ENV = {
    'postgresql': ('XLANG_PG_CONNINFO',),
    'mysql': ('XLANG_MYSQL_USER',),
    'mongodb': ('XLANG_MONGODB_URI', 'XLANG_MONGODB_TEST_DB'),
    'rabbitmq': ('XLANG_RABBIT_PORT',),
}
KV_NAMES = ('leveldb', 'rocksdb')


def sha256(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def run(cmd, env, cwd, timeout=60):
    result = subprocess.run([str(arg) for arg in cmd], env=env, cwd=cwd, timeout=timeout,
                            capture_output=True, encoding='utf-8', errors='replace')
    if result.returncode:
        raise RuntimeError(f'{[str(arg) for arg in cmd]} exited {result.returncode}: '
                           f'{result.stdout.strip()} {result.stderr.strip()}')
    return result.stdout.strip()


def check_output(cmd, environ, work, expected, timeout):
    actual = run(cmd, environ, work, timeout=timeout)
    if actual != expected:
        raise RuntimeError(f'{cmd[-1]} printed {actual!r}; expected {expected!r}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('name', choices=CASES)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path)
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--timeout', type=int, default=180, help='maximum seconds for each check')
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error('--timeout must be positive')
    cli = args.cli.resolve(strict=True)
    for key in REQUIRED_ENV.get(args.name, ()):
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
    files = [*engine, manifest, *sorted(native.iterdir()), *sorted((package / 'src').glob('*.xl')),
             *(package / case for case in cases)]
    hashes = {file: sha256(file) for file in files}
    environ = os.environ.copy()
    environ.pop('XLANG_PACKAGE_PATH', None)
    if args.package_root:
        environ['XLANG_PACKAGE_PATH'] = str(package_root)
    if args.name == 'mongodb':
        environ['XLANG_MONGODB_TEST_COLLECTION'] = 'xlang_' + uuid.uuid4().hex
    if args.name == 'rabbitmq':
        environ['XLANG_RABBIT_QUEUE'] = 'xlang_' + uuid.uuid4().hex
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

    with tempfile.TemporaryDirectory(prefix=f'xlang-{args.name}-test-') as directory:
        work = Path(directory)
        for library in native.iterdir():
            shutil.copy2(library, work)
        deploy_env = environ.copy()
        deploy_env.pop('XLANG_PACKAGE_PATH', None)
        deploy_env[library_path] = str(work)
        for case, expected in cases.items():
            source = package / case
            executable = work / (source.stem + ('.exe' if windows else ''))
            run([cli, 'check', source], environ, cli.parent, timeout=args.timeout)
            if args.name in KV_NAMES:
                environ['XLANG_KV_PATH'] = str(work / f'{path_prefix}{source.stem}-jit-db')
                deploy_env['XLANG_KV_PATH'] = str(work / f'{path_prefix}{source.stem}-aot-db')
            check_output([cli, 'run', source], environ, cli.parent, expected, args.timeout)
            run([cli, 'build', source, '-o', executable], environ, cli.parent, timeout=args.timeout)
            check_output([executable], deploy_env, work, expected, args.timeout)
            if args.name in KV_NAMES and not all(
                Path(context['XLANG_KV_PATH']).is_dir() for context in (environ, deploy_env)
            ):
                raise RuntimeError(f'{source} opened a different database path')
            results.append({'case': case, 'check': True, 'jit': True, 'aot': True})

    if any(sha256(file) != expected for file, expected in hashes.items()):
        raise RuntimeError('A compiler or package input changed during qualification')
    report = {'package': args.name, 'platform': metadata['native']['platform'],
              'backend_version': metadata['native']['version'], 'installed_resolver': args.package_root is None,
              'runtime_sha256': {file.name: hashes[file] for file in engine},
              'manifest_sha256': hashes[manifest],
              'native_sha256': {file.name: hashes[file] for file in sorted(native.iterdir())},
              'source_sha256': {file.relative_to(package).as_posix(): hashes[file] for file in files
                                if file.is_relative_to(package) and file.suffix == '.xl'},
              'results': results}
    result = json.dumps(report, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(result, encoding='utf-8')
    print(result, end='')


if __name__ == '__main__':
    main()
