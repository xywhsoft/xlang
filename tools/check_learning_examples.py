"""Check the learning catalog and run its lessons with an installed xlang runtime."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from runtime_layout import runtime_directory


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'examples/learn'
TRACKS = ('language', 'stdlib', 'extlibs')
PLATFORMS = ('win_x64', 'linux_x64')
DATA_SUFFIXES = ('.json', '.jsonl', '.csv', '.txt', '.gltf', '.ttf', '.png')
COMPANION_SUFFIXES = ('.xl', '.c', *DATA_SUFFIXES)
LOCAL_SERVICES = ('mongodb', 'mysql', 'postgresql', 'rabbitmq')
GRAPHICS_PREREQUISITES = ('desktop', 'offscreen')


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def example_package_files(chapter, name):
    package = chapter / 'packages' / name
    manifest = package / 'xlang.package.json'
    metadata = json.loads(manifest.read_text(encoding='utf-8'))
    artifact = metadata.get('artifact', {})
    if metadata.get('name') != name or artifact.get('kind') != 'source':
        raise ValueError(f'Invalid source package fixture: {manifest}')
    files = [manifest]
    for key, suffix in (('xlSources', '.xl'), ('cSources', '.c')):
        for relative in artifact.get(key, ()):
            path = Path(relative)
            source = package / path
            if path.name != relative or path.suffix != suffix or not source.resolve().is_relative_to(package.resolve()):
                raise ValueError(f'Invalid {key} entry in {manifest}: {relative}')
            files.append(source)
    return files


def load_catalog(chapters=()):
    catalog = json.loads((SOURCE / 'catalog.json').read_text(encoding='utf-8'))
    if catalog['schema'] != 1:
        raise ValueError('Unsupported learning catalog schema')

    lessons = catalog['lessons']
    scope = set(chapters)
    if scope:
        known = {'/'.join(row['path'].split('/')[:2]) for row in lessons}
        if scope - known:
            raise ValueError(f'Unknown chapter: {", ".join(sorted(scope - known))}')

    def selected(path):
        return not scope or '/'.join(path.parts[:2]) in scope

    paths = set()
    support = set()
    if scope:
        lessons = [row for row in lessons if selected(Path(row['path']))]
    for lesson in lessons:
        path = Path(lesson['path'])
        if (path.is_absolute() or len(path.parts) < 3 or path.parts[0] not in TRACKS
                or '..' in path.parts or path.suffix != '.xl' or path in paths):
            raise ValueError(f'Invalid or duplicate lesson path: {path}')
        if (path.parts[0] == 'extlibs') != ('extension' in lesson):
            raise ValueError(f'Invalid extension prerequisite for {path}')
        platforms = lesson.get('platforms', PLATFORMS)
        if not platforms or not set(platforms).issubset(PLATFORMS):
            raise ValueError(f'Invalid lesson platforms for {path}: {platforms}')
        if 'localService' in lesson and lesson['localService'] not in LOCAL_SERVICES:
            raise ValueError(f'Unknown local service for {path}: {lesson["localService"]}')
        if 'graphics' in lesson and lesson['graphics'] not in GRAPHICS_PREREQUISITES:
            raise ValueError(f'Unknown graphics prerequisite for {path}: {lesson["graphics"]}')
        if 'examplePackage' in lesson:
            package = lesson['examplePackage']
            if (not isinstance(package, dict) or package.keys() - {'name', 'aotOnly', 'scripts'}
                    or not isinstance(package.get('name'), str) or not re.fullmatch(r'[a-z][a-z0-9_]*', package['name'])
                    or not isinstance(package.get('aotOnly', False), bool) or 'extension' in lesson or 'host' in lesson):
                raise ValueError(f'Invalid examplePackage for {path}: {package}')
            support.update(file.relative_to(SOURCE) for file in example_package_files(SOURCE / path.parent, package['name']))
            scripts = package.get('scripts', [])
            if not isinstance(scripts, list) or any(not isinstance(name, str) or Path(name).name != name
                                                   or Path(name).suffix != '.xl' for name in scripts):
                raise ValueError(f'Invalid examplePackage scripts for {path}: {scripts}')
            support.update(path.parent / name for name in scripts)
        if not lesson['stdout'].endswith('\n'):
            raise ValueError(f'Expected output must end with a newline: {path}')
        if 'stdin' in lesson and not isinstance(lesson['stdin'], str):
            raise ValueError(f'Expected a string for stdin: {path}')
        stderr = lesson.get('stderr', '')
        if not isinstance(stderr, str) or (stderr and not stderr.endswith('\n')):
            raise ValueError(f'Expected stderr must be empty or end with a newline: {path}')
        alternatives = lesson.get('alternateStderr', {})
        if (not isinstance(alternatives, dict) or not set(alternatives).issubset(platforms)
                or (alternatives and 'stderr' not in lesson)
                or any(not isinstance(msg, str) or not msg.endswith('\n') for msg in alternatives.values())):
            raise ValueError(f'Invalid platform stderr alternative for {path}')
        paths.add(path)
        files = lesson.get('files', ())
        host = lesson.get('host')
        if host is not None and (host not in files or Path(host).suffix != '.c'):
            raise ValueError(f'Invalid C host for {path}: {host}')
        for name in files:
            file = Path(name)
            if file.name != name or file.suffix not in COMPANION_SUFFIXES:
                raise ValueError(f'Invalid accompanying file for {path}: {name}')
            support.add(path.parent / file)

    sources = {path.relative_to(SOURCE) for path in SOURCE.rglob('*')
               if path != SOURCE / 'catalog.json' and path.suffix in COMPANION_SUFFIXES}
    if scope:
        sources = {path for path in sources if selected(path)}
    expected = paths | support
    if expected != sources:
        raise ValueError(f'Catalog/source mismatch: missing {expected - sources}, unlisted {sources - expected}')

    links = set()
    for index in SOURCE.rglob('README.md'):
        for link in re.findall(r'\]\(([^)]+\.xl)\)', index.read_text(encoding='utf-8')):
            links.add((index.parent / link).resolve().relative_to(SOURCE))
    # A chapter's lessons may be linked by a shared index in a different chapter.
    if scope:
        links = {path for path in links if selected(path)}
    if paths - links or links - sources:
        raise ValueError(f'Learning index mismatch: missing {paths - links}, broken {links - sources}')
    return lessons


def install_lessons(runtime):
    destination = runtime / 'examples/learn'
    for source in sorted(path for path in SOURCE.rglob('*') if path.is_file()):
        target = destination / source.relative_to(SOURCE)
        target.parent.mkdir(parents=True, exist_ok=True)
        if not target.exists() or digest(source) != digest(target):
            shutil.copyfile(source, target)
    return destination


def add_index_entry(index, entry, target, legacy_labels=()):
    original = index.read_bytes()
    content = original
    line_end = b'\r\n' if b'\r\n' in original else b'\n'
    if target.encode('utf-8') not in content:
        heading, separator, rest = content.partition(line_end)
        content = heading + (separator or line_end) + line_end + entry.encode('utf-8') + line_end + rest
    for old, new in legacy_labels:
        content = content.replace(old.encode('utf-8'), new.encode('utf-8'))
    if content != original:
        index.write_bytes(content)


def update_runtime_index(runtime):
    root = runtime / 'examples'
    index = root / 'README.md'
    entry = '[从范例学 xlang](learn/README.md) 提供逐课运行和练习。'
    if not index.exists():
        index.write_text(f'# xlang 范例\n\n{entry}\n', encoding='utf-8')
    else:
        add_index_entry(index, entry, '(learn/README.md)', (
            ('**新人从这里开始**', '原版教程索引'),
            ('## 推荐学习路径', '## 原版教程与专题路径'),
        ))

    legacy = root / 'tutorial/README.md'
    if legacy.is_file():
        add_index_entry(
            legacy,
            '顺序学习请从[语言课程](../learn/language/README.md)开始。'
            'C 宿主的当前命令见[共享库教程](../learn/language/08-interop/README.md)。',
            '(../learn/language/README.md)',
            (
                ('xlang 的**主要学习入口**', 'xlang 的原版教程'),
                ('学语言走本目录', '原版用法示例保留在本目录'),
                ('生成 C/H 后和 `host_export.c` 一起编译验证', '生成 C/H，并用当前 ABI 回归夹具编译验证'),
                ('生成 C/H 后并用当前 ABI 回归夹具编译验证', '生成 C/H，并用当前 ABI 回归夹具编译验证'),
            ),
        )
        add_index_entry(
            legacy,
            '查找某一课的当前版本时，请看[原版教程对照](../learn/language/legacy-topics.md)。',
            '(../learn/language/legacy-topics.md)',
        )

    regression_suite = root / 'feature_suite/README.md'
    if regression_suite.is_file() and (regression_suite.parent / '00_language_basics.xl').is_file():
        add_index_entry(
            regression_suite,
            '从[语言课程](../learn/language/README.md)逐课学习。'
            '按[功能套件对照](../learn/language/regression-topics.md)查找同一主题。',
            '(../learn/language/regression-topics.md)',
        )

    legacy_language = root / 'language/README.md'
    if legacy_language.is_file():
        add_index_entry(
            legacy_language,
            '查找逐课入口请看[语言速查范例对照](../learn/language/quick-reference-topics.md)。',
            '(../learn/language/quick-reference-topics.md)',
            (
                ('教学课程请走 [../tutorial/](../tutorial/README.md)。',
                 '原版入门讲义见[教程目录](../tutorial/README.md)。'),
            ),
        )

    legacy_stdlib = root / 'stdlib/README.md'
    if legacy_stdlib.is_file():
        add_index_entry(
            legacy_stdlib,
            '逐课练习请从[标准库课程](../learn/stdlib/README.md)开始。'
            '查阅[专题对照](../learn/stdlib/legacy-topics.md)可找到相关课程。',
            '(../learn/stdlib/README.md)',
            (
                ('**状态**：`regex` 命名空间在 0.6.2 运行时尚未启用，当前 `run` 报 `no such symbol`，待 xregex 工作线接入后恢复。',
                 '该文件保留早期接口，当前 0.6.2 检查会报告符号缺失。'
                 '当前写法见[正则入门课](../learn/stdlib/01-text/04_find_number.xl)。'),
            ),
        )

    legacy_apps = root / 'apps/README.md'
    if legacy_apps.is_file():
        add_index_entry(
            legacy_apps,
            '从[综合应用课程](../learn/stdlib/22-applications/README.md)开始练习。'
            '按[原版应用对照](../learn/stdlib/legacy-apps.md)查找对应课程。',
            '(../learn/stdlib/legacy-apps.md)',
        )

    legacy_extlibs = root / 'extlibs/README.md'
    if legacy_extlibs.is_file() and (legacy_extlibs.parent / 'data_format').is_dir():
        add_index_entry(
            legacy_extlibs,
            '逐课练习见[扩展库课程](../learn/extlibs/README.md)。'
            '也可以从[专题对照](../learn/extlibs/legacy-topics.md)查看原版脚本和新课的对应关系。',
            '(../learn/extlibs/README.md)',
        )

    legacy_foundation = root / 'foundation/README.md'
    if legacy_foundation.is_file():
        add_index_entry(
            legacy_foundation,
            '从[运行基础课程](../learn/stdlib/24-runtime-foundations/README.md)分步练习。'
            '按[原版范例对照](../learn/stdlib/24-runtime-foundations/legacy-windows.md)查找对应短课。',
            '(../learn/stdlib/24-runtime-foundations/legacy-windows.md)',
        )

    legacy_packages = root / 'embedded_package/README.md'
    if legacy_packages.is_file():
        add_index_entry(
            legacy_packages,
            '从[编译包课程](../learn/stdlib/25-compiled-packages/README.md)分步练习。'
            '按[原版范例对照](../learn/stdlib/25-compiled-packages/legacy-windows.md)查找对应短课。',
            '(../learn/stdlib/25-compiled-packages/legacy-windows.md)',
        )

    legacy_template = root / 'templates/hello/README.md'
    if legacy_template.is_file():
        add_index_entry(
            legacy_template,
            '从[项目模板课程](../../learn/stdlib/26-project-templates/README.md)分步练习。'
            '按[原版模板对照](../../learn/stdlib/26-project-templates/legacy-windows.md)查找相应课例。',
            '(../../learn/stdlib/26-project-templates/legacy-windows.md)',
        )

    if (root / 'extlibs/redis_live.xl').is_file() and (root / 'extlibs/cli.xl').is_file():
        add_index_entry(
            index,
            '查阅 [Linux 原版扩展范例对照](learn/extlibs/legacy-linux.md)可找到对应短课。',
            '(learn/extlibs/legacy-linux.md)',
        )

    legacy_xge = root / 'xge/README.md'
    if legacy_xge.is_file():
        crosswalk = '[XGE example crosswalk](../learn/extlibs/xge/legacy-topics.md)'
        audio_entry = 'The [XGE audio example crosswalk](../learn/extlibs/xge/legacy-topics.md) leads to the first audio lessons.'
        geometry_entry = f'The {crosswalk} links to geometry and audio lessons.'
        current_entry = f'The {crosswalk} links to short lessons.'
        add_index_entry(
            legacy_xge,
            current_entry,
            '(../learn/extlibs/xge/legacy-topics.md)',
            ((audio_entry, current_entry), (geometry_entry, current_entry)),
        )

    legacy_xge3d = root / 'xge3d/README.md'
    if legacy_xge3d.is_file():
        add_index_entry(
            legacy_xge3d,
            'The [XGE3D example crosswalk](../learn/extlibs/xge3d/legacy-topics.md) links to camera, scene and collision lessons.',
            '(../learn/extlibs/xge3d/legacy-topics.md)',
        )

    legacy_xui = root / 'xui/README.md'
    if legacy_xui.is_file():
        add_index_entry(
            legacy_xui,
            '从[原版范例对照](../learn/extlibs/xui/legacy-topics.md)进入控件布局、指针事件和测量短课。',
            '(../learn/extlibs/xui/legacy-topics.md)',
        )

    legacy_http = root / 'http_apps/README.md'
    if legacy_http.is_file():
        add_index_entry(
            legacy_http,
            '逐课练习见 [HTTP 扩展路线与原版对照](../learn/extlibs/xhttp/README.md)。'
            '从 URL、查询参数和正文开始，最后在回环连接上收发表单。',
            '(../learn/extlibs/xhttp/README.md)',
            (
                ('**运行状态（2026-11）**', '**原版脚本运行记录（2026-11）**'),
                ('在 `release/win_x64` 下运行（待 xhttp 接入后可用）', '原版命令存档，现行练习请从上方课程入口运行'),
            ),
        )


def check_extension(runtime, extension, *, package_root=None):
    package_root = package_root or runtime / 'extlibs'
    name = extension['name']
    required = extension['version']
    path = package_root / name / 'xlang.package.json'
    if not path.is_file():
        raise ValueError(f'Install {name} {required} in {package_root}')
    manifest = json.loads(path.read_text(encoding='utf-8-sig'))
    if (manifest['name'], manifest['version']) != (name, required):
        raise ValueError(f'Requires {name} {required}, found {manifest["name"]} {manifest["version"]}')
    abi = extension.get('abiVersion')
    if abi is not None and manifest.get('abiVersion') != abi:
        raise ValueError(f'Requires {name} ABI {abi}, found {manifest.get("abiVersion")}')
    return path, manifest


def extension_inputs(runtime, root_requirement, *, package_root=None):
    pending = [root_requirement]
    resolved = {}
    while pending:
        path, manifest = check_extension(runtime, pending.pop(), package_root=package_root)
        if path not in resolved:
            resolved[path] = manifest
            pending.extend(manifest.get('dependencies', ()))
    return resolved


def extension_runtime_files(requirement, packages):
    roots = {manifest['name']: path.parent.resolve() for path, manifest in packages.items()}
    files = {}
    for entry in requirement['runtimeFiles']:
        if isinstance(entry, str):
            package, name = requirement['name'], entry
        elif (isinstance(entry, dict) and entry.keys() == {'package', 'path'}
              and isinstance(entry['package'], str) and isinstance(entry['path'], str)):
            package, name = entry['package'], entry['path']
        else:
            raise ValueError(f'Invalid runtime file entry for {requirement["name"]}: {entry}')
        if package not in roots:
            raise ValueError(f'Runtime file package is outside the dependency graph of {requirement["name"]}: {package}')
        root = roots[package]
        relative = Path(name)
        source = root / relative
        if (relative.anchor or '..' in relative.parts or not source.is_file()
                or not source.resolve().is_relative_to(root)):
            raise ValueError(f'Missing or invalid runtime file for {package}: {name}')
        files[Path('extlibs') / package / relative] = source
    return files


def run_command(command, work, env, *, stdin_text=None, expected_stderr=None, timeout=180):
    result = subprocess.run(
        [str(part) for part in command],
        cwd=work,
        env=env,
        input=stdin_text,
        capture_output=True,
        text=True,
        encoding='utf-8',
        errors='replace',
        timeout=timeout,
    )
    if result.returncode:
        raise ValueError(f'{subprocess.list2cmdline([str(part) for part in command])} exited {result.returncode}\n{result.stdout}{result.stderr}')
    if expected_stderr is not None:
        accepted = expected_stderr if isinstance(expected_stderr, tuple) else (expected_stderr,)
        if result.stderr not in accepted:
            raise ValueError(f'expected stderr {expected_stderr!r}, got {result.stderr!r}')
        if result.stderr != accepted[0]:
            print(f'NOTE {work.name}: {result.stderr.rstrip()}', flush=True)
    return result.stdout


def run_aot(compiler, source, linked_sources, data_files, arguments, work, env, packages, runtime_files,
            *, stdin_text=None, expected_stderr=None):
    standalone = work / 'standalone'
    standalone.mkdir()
    for data_file in data_files:
        shutil.copyfile(data_file, standalone / data_file.name)
    for relative, file in runtime_files.items():
        destination = standalone / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(file, destination)
    libraries = set()
    for manifest_path, manifest in packages.items():
        for relative in manifest.get('loadlibs', ()):
            library = manifest_path.parent / relative
            libraries.add(library)
            if library.parent.resolve().is_relative_to(manifest_path.parent.resolve()):
                # A native package may keep the bridge's loader dependencies beside it.
                for sibling in library.parent.iterdir():
                    name = sibling.name.lower()
                    if sibling.is_file() and (name.endswith(('.dll', '.so')) or '.so.' in name):
                        libraries.add(sibling)
    for library in sorted(libraries):
        destination = standalone / library.name
        if destination.exists():
            if digest(destination) != digest(library):
                raise ValueError(f'Conflicting standalone libraries named {library.name}')
        else:
            shutil.copyfile(library, destination)

    executable = standalone / ('lesson.exe' if os.name == 'nt' else 'lesson')
    # Building and linking the generated bindings can take several minutes for XUI.
    run_command([compiler, 'build', source, *linked_sources, '-o', executable], work, env, timeout=480)
    standalone_env = env.copy()
    standalone_env.pop('XLANG_PACKAGE_PATH', None)
    if os.name != 'nt':
        standalone_env['LD_LIBRARY_PATH'] = str(standalone)
    return run_command([executable, *arguments], standalone, standalone_env,
                       stdin_text=stdin_text, expected_stderr=expected_stderr)


def run_c_host(compiler, cc, source, host, work, env, *, stdin_text=None, expected_stderr=None):
    # Generate a header for the same library the independent C program calls.
    windows = os.name == 'nt'
    library = 'lesson.dll' if windows else 'liblesson.so'
    executable = work / ('host.exe' if windows else 'host')
    run_command([compiler, 'build', source, '-shared', '--emit-header', 'lesson.h', '-o', library],
                work, env)
    link = ['-DXL6_USE_SHARED', library] if windows else ['-L.', '-l:liblesson.so', '-Wl,-rpath,$ORIGIN']
    run_command([cc, '-std=c11', '-Wall', '-Wextra', '-Werror', '-I.', host, *link, '-o', executable],
                work, env)
    host_env = env.copy()
    host_env.pop('XLANG_PACKAGE_PATH', None)
    return run_command([executable], work, host_env, stdin_text=stdin_text, expected_stderr=expected_stderr)


def check_output(actual, expected):
    if actual != expected:
        raise ValueError(f'expected {expected!r}, got {actual!r}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runtime', type=Path)
    parser.add_argument('--package-root', type=Path,
                        help='Root for extension manifests, dependencies and XLANG_PACKAGE_PATH (default: runtime/extlibs)')
    parser.add_argument('--track', choices=TRACKS, action='append')
    parser.add_argument('--chapter', action='extend', nargs='+', default=[], metavar='TRACK/CHAPTER',
                        help='Check and run named chapters, e.g. extlibs/xmail extlibs/xhttp. '
                             'Installation still validates and copies the full catalog.')
    parser.add_argument('--lesson', action='append', metavar='CATALOG_PATH',
                        help='Run a specific indexed lesson, repeat for several')
    parser.add_argument('--install', action='store_true', help='Copy the lessons into this runtime and check the copies')
    parser.add_argument('--aot', action='store_true', help='Also build and execute each xlang entry as a standalone program')
    parser.add_argument('--with-local-services', action='store_true',
                        help='Include lessons that require a running local service (see the lesson prerequisites)')
    parser.add_argument('--with-graphics', action='store_true',
                        help='Include lessons that need a desktop or offscreen graphics backend')
    parser.add_argument('--cc', default='gcc', help='C compiler for independent host lessons (default: gcc)')
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()

    runtime = (args.runtime or runtime_directory(ROOT)).resolve(strict=True)
    compiler = runtime / ('xl.exe' if os.name == 'nt' else 'xl')
    if not compiler.is_file():
        parser.error(f'Missing xlang compiler at {compiler}')

    package_root = args.package_root.resolve() if args.package_root else runtime / 'extlibs'
    if args.package_root and not package_root.is_dir():
        parser.error(f'Not a package directory: {package_root}')
    selected = set(args.track or TRACKS)
    if args.install and args.chapter:
        load_catalog()  # install_lessons copies every track
    lessons = load_catalog(args.chapter)
    selected_lessons = set(args.lesson or ())
    missing = selected_lessons - {lesson['path'] for lesson in lessons}
    if missing:
        parser.error(f'Unknown lesson: {", ".join(sorted(missing))}')
    source_root = install_lessons(runtime) if args.install else SOURCE
    libraries = ('xl.dll', 'xlc.dll') if os.name == 'nt' else ('libxl.so', 'libxlc.so')
    platform = 'win_x64' if os.name == 'nt' else 'linux_x64'
    report = {'schema': 1, 'platform': platform,
              'installed': args.install,
              'runtimeSha256': {name: digest(runtime / name) for name in (compiler.name, *libraries)},
              'catalogSha256': digest(source_root / 'catalog.json'), 'lessons': [], 'skipped': []}
    if args.chapter:
        report['chapters'] = sorted(set(args.chapter))
    if args.package_root:
        report['packageRoot'] = str(package_root)
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package_root))

    for lesson in lessons:
        relative = Path(lesson['path'])
        if relative.parts[0] not in selected or (selected_lessons and lesson['path'] not in selected_lessons):
            continue
        supported = lesson.get('platforms', PLATFORMS)
        if platform not in supported:
            report['skipped'].append({'path': lesson['path'], 'platforms': supported})
            continue
        service = lesson.get('localService')
        if service and not args.with_local_services:
            report['skipped'].append({'path': lesson['path'], 'localService': service})
            print(f'SKIP {lesson["path"]}: requires local {service} and --with-local-services', flush=True)
            continue
        graphics = lesson.get('graphics')
        if graphics and not args.with_graphics:
            report['skipped'].append({'path': lesson['path'], 'graphics': graphics})
            print(f'SKIP {lesson["path"]}: requires {graphics} graphics and --with-graphics', flush=True)
            continue
        fixture = lesson.get('examplePackage', {})
        aot_only = fixture.get('aotOnly', False)
        if aot_only and not args.aot:
            report['skipped'].append({'path': lesson['path'], 'aotOnly': True})
            print(f'SKIP {lesson["path"]}: requires --aot for an executable provider', flush=True)
            continue
        source = source_root / relative
        row = {'path': lesson['path'], 'passed': False}
        report['lessons'].append(row)
        try:
            row['sha256'] = digest(source)
            # Release each standalone build and its runtime copies before starting the next lesson.
            with tempfile.TemporaryDirectory(prefix='xlang-learning-') as directory:
                work = Path(directory) / relative.with_suffix('')
                work.mkdir(parents=True)
                packages = {}
                runtime_files = {}
                lesson_env = env
                scripts = [source.parent / name for name in fixture.get('scripts', ())]
                if fixture:
                    lesson_env = dict(env, XLANG_PACKAGE_PATH=str(source.parent / 'packages'))
                    package_files = example_package_files(source.parent, fixture['name'])
                    row['examplePackageFiles'] = {file.relative_to(source.parent).as_posix(): digest(file)
                                                  for file in package_files}
                if scripts:
                    row['deploymentFiles'] = {file.name: digest(file) for file in scripts}
                if 'extension' in lesson:
                    requirement = lesson['extension']
                    packages = extension_inputs(runtime, requirement, package_root=package_root)
                    row['packageManifestSha256'] = digest(next(iter(packages)))
                    row['packageInputs'] = {path.parent.name: digest(path) for path in packages}
                    if requirement.get('runtimeFiles'):
                        runtime_files = extension_runtime_files(requirement, packages)
                        row['packageRuntimeFiles'] = {path.as_posix(): digest(file)
                                                      for path, file in runtime_files.items()}
                companions = [source.parent / name for name in lesson.get('files', ())]
                if companions:
                    row['files'] = {file.name: digest(file) for file in companions}
                run_command([compiler, 'check', source], work, lesson_env)
                row['check'] = True
                # An explicit empty string supplies EOF. Omission keeps inherited stdin.
                stdin_text = lesson.get('stdin')
                stderr = lesson.get('stderr')
                alternative = lesson.get('alternateStderr', {}).get(platform)
                if alternative:
                    stderr = (stderr, alternative)
                if 'host' in lesson:
                    output = run_c_host(compiler, args.cc, source, source.parent / lesson['host'], work, lesson_env,
                                        stdin_text=stdin_text, expected_stderr=stderr)
                    check_output(output, lesson['stdout'])
                    row['host'] = True
                else:
                    linked_sources = [file for file in companions if file.suffix == '.c']
                    data_files = [file for file in companions if file.suffix in DATA_SUFFIXES] + scripts
                    for data_file in data_files:
                        shutil.copyfile(data_file, work / data_file.name)
                    arguments = lesson.get('args', [])
                    command = [compiler, 'run', source, *linked_sources]
                    if arguments:
                        command += ['--', *arguments]
                    if not aot_only:
                        # JIT also generates and compiles XUI's bindings before executing the lesson.
                        jit_timeout = 480 if lesson.get('extension', {}).get('name') == 'xui' else 180
                        output = run_command(command, work, lesson_env, stdin_text=stdin_text,
                                             expected_stderr=stderr, timeout=jit_timeout)
                        check_output(output, lesson['stdout'])
                        row['jit'] = True
                    if args.aot:
                        output = run_aot(compiler, source, linked_sources, data_files, arguments, work, lesson_env,
                                         packages, runtime_files, stdin_text=stdin_text, expected_stderr=stderr)
                        check_output(output, lesson['stdout'])
                        row['aot'] = True
                if stderr is not None:
                    row['stderrVerified'] = True
            row['passed'] = True
            print(f'PASS {lesson["path"]}', flush=True)
        except (OSError, ValueError, subprocess.TimeoutExpired) as error:
            row['error'] = str(error)
            print(f'FAIL {lesson["path"]}: {error}', flush=True)

    rows = report['lessons']
    passed = sum(row['passed'] for row in rows)
    report['passed'] = bool(rows) and passed == len(rows)
    if args.install and report['passed']:
        update_runtime_index(runtime)
        report['indexSha256'] = digest(runtime / 'examples/README.md')
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
    platform_skips = sum('platforms' in row for row in report['skipped'])
    service_skips = sum('localService' in row for row in report['skipped'])
    graphics_skips = sum('graphics' in row for row in report['skipped'])
    aot_skips = sum('aotOnly' in row for row in report['skipped'])
    print(f'{passed}/{len(rows)} lessons passed, {platform_skips} for other platforms, '
          f'{service_skips} require local services, {graphics_skips} require graphics, {aot_skips} require --aot')
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
