"""Stage leveldb or rocksdb from a matching native C API SDK and library."""

import argparse
import hashlib
import json
from pathlib import Path
import platform
import shutil
import subprocess


BINDING = Path(__file__).resolve().parents[1] / 'lib/bindings/kv_native'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=('leveldb', 'rocksdb'))
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--library', type=Path, required=True)
    parser.add_argument('--headers', type=Path, required=True)
    parser.add_argument('--license', type=Path, required=True)
    parser.add_argument('--native-version', required=True)
    parser.add_argument('--dependency', type=Path, action='append', default=[])
    parser.add_argument('--notice', type=Path, action='append', default=[])
    args = parser.parse_args()
    host = platform.system()
    if host not in ('Windows', 'Linux') or platform.machine().lower() not in ('x86_64', 'amd64'):
        parser.error('Expected Windows x64 or Linux x86_64')
    windows = host == 'Windows'
    leveldb = args.engine == 'leveldb'
    platform_name = 'win_x64' if windows else 'linux_x64'
    bridge = f'xlang_{args.engine}.dll' if windows else f'libxlang_{args.engine}.so'
    destination = args.package_root.resolve() / args.engine
    if destination.exists():
        parser.error(f'Use a fresh package root: {destination} already exists')
    library = args.library.absolute()
    native_files = [library, *(path.absolute() for path in args.dependency)]
    headers = args.headers.resolve(strict=True)
    public_headers = [headers / args.engine / 'c.h']
    if leveldb:
        public_headers.append(headers / 'leveldb/export.h')
    for required in [*native_files, *public_headers, args.license, *args.notice]:
        if not required.is_file():
            parser.error(f'Missing SDK file: {required}')
    if len({bridge, *(path.name for path in native_files)}) != len(native_files) + 1:
        parser.error('Duplicate runtime file name')

    native = destination / 'native'
    native.mkdir(parents=True)
    for file in native_files:
        shutil.copy2(file, native / file.name)
    options = (['-DXL_KV_BUILD_DLL', '-static-libgcc'] if windows else
               ['-fPIC', '-Wl,-z,defs', '-Wl,--disable-new-dtags,-rpath,$ORIGIN',
                f'-Wl,-rpath-link,{native}'])
    native_sources = [BINDING / 'native/kv_binding.c']
    if leveldb:
        native_sources.append(BINDING / 'native/leveldb_dependencies.c')
    else:
        options.append('-DXL_KV_ROCKSDB')
    subprocess.run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared',
                    *options, '-isystem', str(headers), *map(str, native_sources),
                    str(native / library.name), '-o', str(native / bridge)], check=True)

    files = {'src/database.xl.in': 'src/database.xl', 'examples/basic.xl.in': 'examples/basic.xl',
             'test/boundaries.xl.in': 'test/boundaries.xl', 'README.md': 'README.md',
             'include/kv_binding_abi.h.in': f'include/{args.engine}_binding_abi.h'}
    methods = ''
    if leveldb:
        files.update({name: name for name in ('src/leveldb_advanced.xl', 'src/leveldb_admin.xl',
                                               'src/leveldb_dependencies.xl', 'include/leveldb_dependencies_abi.h',
                                               'include/leveldb_advanced_abi.h', 'include/leveldb_admin_abi.h',
                                               'examples/snapshot.xl', 'test/leveldb_resources.xl',
                                               'examples/maintenance.xl', 'test/leveldb_admin.xl',
                                               'examples/dependencies.xl', 'test/leveldb_providers.xl',
                                               'test/leveldb_providers.h', 'test/leveldb_providers.cc')})
        methods = (BINDING / 'src/leveldb_methods.xl.in').read_text(encoding='utf-8').rstrip()
    for template, staged in files.items():
        path = destination / staged
        path.parent.mkdir(parents=True, exist_ok=True)
        text = (BINDING / template).read_text(encoding='utf-8')
        if template == 'src/database.xl.in':
            text = text.replace('\n@ENGINE_METHODS@', methods)
        path.write_text(text.replace('@ENGINE@', args.engine).replace('@UPPER@', args.engine.upper()),
                        encoding='utf-8', newline='\n')
    if leveldb:
        include = destination / 'include/leveldb'
        include.mkdir()
        for header in public_headers:
            shutil.copy2(header, include / header.name)
        with (destination / 'README.md').open('a', encoding='utf-8', newline='\n') as readme:
            readme.write((BINDING / 'leveldb.md').read_text(encoding='utf-8'))
    shutil.copy2(args.license, destination / f'LICENSE.{args.engine}')
    if args.notice:
        if len({file.name for file in args.notice}) != len(args.notice):
            parser.error('Use distinct notice-file names')
        notices = destination / 'notices'
        notices.mkdir()
        for file in args.notice:
            shutil.copy2(file, notices / file.name)
    hashes = {path.name: hashlib.sha256(path.read_bytes()).hexdigest() for path in sorted(native.iterdir())}
    sources = ['src/database.xl']
    tests = ['test/boundaries.xl']
    links = [f'native/{bridge}']
    if leveldb:
        sources.extend(('src/leveldb_advanced.xl', 'src/leveldb_admin.xl', 'src/leveldb_dependencies.xl'))
        tests.extend(('test/leveldb_resources.xl', 'test/leveldb_admin.xl', 'test/leveldb_providers.xl'))
        links.append(f'native/{library.name}')
    manifest = {
        'format': 'xlang-package-1', 'name': args.engine, 'version': '2.3.0' if leveldb else '2.0.0',
        'abiVersion': '1', 'kind': 'demo6-extlib',
        'artifact': {'kind': 'source', 'xlSources': sources,
                     'includeDirs': ['include'], 'xrtModules': []},
        'coverage': {'mode': 'suite', 'tests': tests},
        'links': links, 'loadlibs': links, 'dependencies': [],
        'native': {'singleton': False, 'loadName': bridge, 'version': args.native_version,
                   'linkage': 'dynamic', 'platform': platform_name, 'sha256': hashes[bridge]},
    }
    (destination / 'xlang.package.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'package': str(destination), 'runtime_sha256': hashes}, indent=2))


if __name__ == '__main__':
    main()
