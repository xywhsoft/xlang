"""Stage a native service binding against matching client SDK inputs."""

import argparse
import hashlib
import json
from pathlib import Path
import platform
import shutil
import subprocess


ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('name', choices=('mongodb', 'mysql', 'rabbitmq'))
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--headers', type=Path, action='append', required=True)
    parser.add_argument('--library', type=Path, action='append', required=True)
    parser.add_argument('--dependency', type=Path, action='append', default=[])
    parser.add_argument('--plugin', type=Path, action='append', default=[],
                        help='Runtime-loadable MariaDB Connector/C authentication plugin')
    parser.add_argument('--notice', type=Path, action='append', required=True)
    parser.add_argument('--native-version', required=True)
    args = parser.parse_args()
    if args.plugin and args.name != 'mysql':
        parser.error('--plugin applies to mysql')
    host = platform.system()
    if host not in ('Windows', 'Linux') or platform.machine().lower() not in ('x86_64', 'amd64'):
        parser.error('Expected Windows x64 or Linux x86_64')
    windows = host == 'Windows'
    platform_name = 'win_x64' if windows else 'linux_x64'
    bridge = f'xlang_{args.name}.dll' if windows else f'libxlang_{args.name}.so'
    source = ROOT / 'lib/bindings' / args.name
    package = args.package_root.resolve() / args.name
    if package.exists():
        parser.error(f'Use a fresh package root: {package} already exists')
    runtime = [item.absolute() for item in (*args.library, *args.dependency, *args.plugin)]
    notices = [path.resolve(strict=True) for path in args.notice]
    headers = [path.resolve(strict=True) for path in args.headers]
    if len({bridge, *(path.name for path in runtime)}) != len(runtime) + 1:
        parser.error('Duplicate runtime file name')
    if len({path.name for path in args.notice}) != len(notices):
        parser.error('Use distinct notice-file names')
    for path in [*runtime, *notices, source / 'native' / f'{args.name}_binding.c']:
        if not path.is_file():
            parser.error(f'Missing native input: {path}')
    native = package / 'native'
    native.mkdir(parents=True)
    for path in runtime:
        shutil.copy2(path, native / path.name)
    platform_options = (['-DXL_SERVICE_BUILD_DLL', '-static-libgcc'] if windows else
                        ['-D_POSIX_C_SOURCE=200809L', '-fPIC', '-pthread', '-Wl,-z,defs',
                         '-Wl,--disable-new-dtags,-rpath,$ORIGIN'])
    include_options = [option for directory in headers for option in ('-isystem', str(directory))]
    libraries = [str(native / path.name) for path in args.library]
    subprocess.run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared', *platform_options,
                    *include_options, str(source / 'native' / f'{args.name}_binding.c'), *libraries,
                    '-o', str(native / bridge)], check=True)
    shutil.copytree(source / 'src', package / 'src')
    shutil.copytree(source / 'examples', package / 'examples')
    shutil.copytree(source / 'test', package / 'test')
    if (source / 'include').is_dir():
        shutil.copytree(source / 'include', package / 'include')
    shutil.copy2(source / 'README.md', package)
    (package / 'notices').mkdir()
    for original, path in zip(args.notice, notices):
        shutil.copy2(path, package / 'notices' / original.name)

    hashes = {path.name: hashlib.sha256(path.read_bytes()).hexdigest() for path in sorted(native.iterdir())}
    spec = f'native/{bridge}'
    manifest = {
        'format': 'xlang-package-1', 'name': args.name, 'version': '2.0.0',
        'abiVersion': '1', 'kind': 'demo6-extlib',
        'artifact': {'kind': 'source', 'xlSources': [f'src/{args.name}.xl'], 'xrtModules': []},
        'coverage': {'mode': 'suite', 'tests': ['test/integration.xl']},
        'links': [spec], 'loadlibs': [spec], 'dependencies': [],
        'native': {'singleton': True, 'loadName': bridge, 'version': args.native_version,
                   'linkage': 'dynamic', 'platform': platform_name, 'sha256': hashes[bridge]},
    }
    if (package / 'include').is_dir():
        manifest['artifact']['includeDirs'] = ['include']
    (package / 'xlang.package.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'package': str(package), 'runtime_sha256': hashes}, indent=2))


if __name__ == '__main__':
    main()
