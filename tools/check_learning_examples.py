"""Check the learning catalog and run its lessons with an installed xlang runtime."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from runtime_layout import runtime_directory


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'examples/learn'
TRACKS = ('language', 'stdlib', 'extlibs')


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load_catalog():
    catalog = json.loads((SOURCE / 'catalog.json').read_text(encoding='utf-8'))
    if catalog['schema'] != 1:
        raise ValueError('Unsupported learning catalog schema')

    lessons = catalog['lessons']
    paths = set()
    for lesson in lessons:
        path = Path(lesson['path'])
        if (path.is_absolute() or len(path.parts) != 3 or path.parts[0] not in TRACKS
                or '..' in path.parts or path.suffix != '.xl' or path in paths):
            raise ValueError(f'Invalid or duplicate lesson path: {path}')
        if (path.parts[0] == 'extlibs') != ('extension' in lesson):
            raise ValueError(f'Invalid extension prerequisite for {path}')
        if not lesson['stdout'].endswith('\n'):
            raise ValueError(f'Expected output must end with a newline: {path}')
        paths.add(path)

    sources = {path.relative_to(SOURCE) for path in SOURCE.rglob('*.xl')}
    if paths != sources:
        raise ValueError(f'Catalog/source mismatch: missing {paths - sources}, unlisted {sources - paths}')
    return lessons


def install_lessons(runtime):
    destination = runtime / 'examples/learn'
    for source in sorted(path for path in SOURCE.rglob('*') if path.is_file()):
        target = destination / source.relative_to(SOURCE)
        target.parent.mkdir(parents=True, exist_ok=True)
        if not target.exists() or digest(source) != digest(target):
            shutil.copyfile(source, target)
    return destination


def update_runtime_index(runtime):
    index = runtime / 'examples/README.md'
    entry = '[从范例学 xlang](learn/README.md) 提供逐课运行和练习。'
    if not index.exists():
        index.write_text(f'# xlang 范例\n\n{entry}\n', encoding='utf-8')
        return
    original = index.read_bytes()
    if b'(learn/README.md)' not in original:
        line_end = b'\r\n' if b'\r\n' in original else b'\n'
        heading, separator, rest = original.partition(line_end)
        index.write_bytes(heading + (separator or line_end) + line_end
                          + entry.encode('utf-8') + line_end + rest)


def check_extension(runtime, extension):
    name = extension['name']
    required = extension['version']
    path = runtime / 'extlibs' / name / 'xlang.package.json'
    if not path.is_file():
        raise ValueError(f'Install {name} {required} in {runtime / "extlibs"}')
    manifest = json.loads(path.read_text(encoding='utf-8-sig'))
    if (manifest['name'], manifest['version']) != (name, required):
        raise ValueError(f'Requires {name} {required}, found {manifest["name"]} {manifest["version"]}')
    return path, manifest


def run_command(command, work, env):
    result = subprocess.run(
        [str(part) for part in command],
        cwd=work,
        env=env,
        capture_output=True,
        text=True,
        encoding='utf-8',
        errors='replace',
        timeout=60,
    )
    if result.returncode:
        raise ValueError(f'{command[-1]} exited {result.returncode}\n{result.stdout}{result.stderr}')
    return result.stdout


def run_aot(compiler, source, work, env, package):
    standalone = work / 'standalone'
    standalone.mkdir()
    if package:
        manifest_path, manifest = package
        for relative in manifest.get('loadlibs', ()):
            library = manifest_path.parent / relative
            shutil.copyfile(library, standalone / library.name)

    executable = standalone / ('lesson.exe' if os.name == 'nt' else 'lesson')
    run_command([compiler, 'build', source, '-o', executable], work, env)
    standalone_env = env.copy()
    standalone_env.pop('XLANG_PACKAGE_PATH', None)
    if os.name != 'nt':
        standalone_env['LD_LIBRARY_PATH'] = str(standalone)
    return run_command([executable], standalone, standalone_env)


def check_output(actual, expected):
    if actual != expected:
        raise ValueError(f'expected {expected!r}, got {actual!r}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runtime', type=Path, default=runtime_directory(ROOT))
    parser.add_argument('--track', choices=TRACKS, action='append')
    parser.add_argument('--install', action='store_true', help='Copy the lessons into this runtime and check the copies')
    parser.add_argument('--aot', action='store_true', help='Also build and execute each lesson as a standalone program')
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()

    runtime = args.runtime.resolve(strict=True)
    compiler = runtime / ('xl.exe' if os.name == 'nt' else 'xl')
    if not compiler.is_file():
        parser.error(f'Missing xlang compiler at {compiler}')

    selected = set(args.track or TRACKS)
    lessons = load_catalog()
    source_root = install_lessons(runtime) if args.install else SOURCE
    libraries = ('xl.dll', 'xlc.dll') if os.name == 'nt' else ('libxl.so', 'libxlc.so')
    report = {'schema': 1, 'platform': 'win_x64' if os.name == 'nt' else 'linux_x64',
              'installed': args.install,
              'runtimeSha256': {name: digest(runtime / name) for name in (compiler.name, *libraries)},
              'catalogSha256': digest(source_root / 'catalog.json'), 'lessons': []}
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(runtime / 'extlibs'))

    with tempfile.TemporaryDirectory(prefix='xlang-learning-') as directory:
        for lesson in lessons:
            relative = Path(lesson['path'])
            if relative.parts[0] not in selected:
                continue
            source = source_root / relative
            work = Path(directory) / relative.with_suffix('')
            work.mkdir(parents=True)
            row = {'path': lesson['path'], 'sha256': digest(source), 'passed': False}
            report['lessons'].append(row)
            try:
                package = None
                if 'extension' in lesson:
                    package = check_extension(runtime, lesson['extension'])
                    row['packageManifestSha256'] = digest(package[0])
                run_command([compiler, 'check', source], work, env)
                check_output(run_command([compiler, 'run', source], work, env), lesson['stdout'])
                row['check'] = row['jit'] = True
                if args.aot:
                    check_output(run_aot(compiler, source, work, env, package), lesson['stdout'])
                    row['aot'] = True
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
    print(f'{passed}/{len(rows)} lessons passed')
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
