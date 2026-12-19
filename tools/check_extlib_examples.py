"""Check all xlang examples in one assembled 15-library tree and optionally run offline demos."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

if __package__:
    from .check_extlib_parity_progress import PACKAGES
else:
    from check_extlib_parity_progress import PACKAGES


# Each case uses only packaged fixtures and newly created temporary paths.
OFFLINE = {
    'yaml': ('region', 'west api\nwest cache\nwest mail'),
    'leveldb': ('optional_note', 'Customer note: inherited, hidden, custom, reset'),
    'rocksdb': ('read_cost', 'Snapshot 2\nRecords 330 bytes\nLabels 80 bytes'),
    'imgui': ('paste_order', 'Received 订单-2048'),
    'libusb': ('languages', '1033: Sensor\n2052: 传感器'),
    'jieba': ('dictionary_review', '3 entries, 2 tagged, 1 weighted'),
    'pdf': ('scan_rows', 'Row 1 dark 2\nRow 2 dark 0\nRow 3 dark 3\nRows 3 dark pixels 5'),
    'freetype': ('label_spacing', 'AV fits with kerning: 41 px -> 38 px'),
}


# These were added after the first combined example run. Keep older trees usable.
EXTRA_OFFLINE = {
    'yaml': ('workers', '3 workers for 6 jobs'),
    'leveldb': ('start_catalog', 'Catalog initialized once, revision 1'),
    'rocksdb': ('check_buffers', 'default 4194304\nindex 2097152\nOne buffer per family 6291456'),
    'jieba': ('highlights', '长江大桥 / 南京市 / 长江'),
}


def offline_cases(root):
    yield from OFFLINE.items()
    for name, case in EXTRA_OFFLINE.items():
        if (root / name / 'examples' / (case[0] + '.xl')).is_file():
            yield name, case


def runtime_inputs(root):
    files = [root / 'jieba/resources/user.dict.utf8', root / 'freetype/test/fixtures/spacing.pfr']
    for name in sorted({name for name, _ in offline_cases(root)}):
        files.extend(sorted((root / name / 'native').iterdir()))
    return {path.relative_to(root).as_posix(): sha256(path.read_bytes()).hexdigest() for path in files}


def run_offline(cli, root, timeout):
    if __package__:
        from .check_native_extlib import check_output, run
    else:
        from check_native_extlib import check_output, run

    results = {}
    for name, (stem, expected) in offline_cases(root):
        folder = root / name
        source = folder / 'examples' / (stem + '.xl')
        with tempfile.TemporaryDirectory(prefix='xlang-offline-') as directory:
            work = Path(directory).resolve()
            for lib in (folder / 'native').iterdir():
                shutil.copy2(lib, work)
            jit = dict(os.environ, XLANG_PACKAGE_PATH=str(root))
            aot = os.environ.copy()
            aot.pop('XLANG_PACKAGE_PATH', None)
            aot['PATH' if os.name == 'nt' else 'LD_LIBRARY_PATH'] = str(work)
            if name == 'jieba':
                shutil.copy2(folder / 'resources/user.dict.utf8', work)
                jit['XLANG_JIEBA_DICT'] = str(folder / 'resources')
                aot['XLANG_JIEBA_DICT'] = str(work)
            if name == 'freetype':
                fixture = folder / 'test/fixtures/spacing.pfr'
                jit['XLANG_PFR_FIXTURE'] = str(fixture)
                aot['XLANG_PFR_FIXTURE'] = shutil.copy2(fixture, work)
            for mode, env in (('jit', jit), ('aot', aot)):
                if name in ('leveldb', 'rocksdb'):
                    env['XLANG_KV_PATH'] = str(work / (mode + '-db'))
                if name == 'pdf':
                    env['XLANG_PDF_FIXTURE'] = str(work / (mode + '.pdf'))
            exe = work / (stem + ('.exe' if os.name == 'nt' else ''))
            actual = check_output([cli, 'run', source], jit, cli.parent, expected, timeout)
            run([cli, 'build', source, '-o', exe], jit, cli.parent, timeout)
            check_output([exe], aot, work, expected, timeout)
            for env in (jit, aot):
                if name in ('leveldb', 'rocksdb') and not Path(env['XLANG_KV_PATH']).is_dir():
                    raise RuntimeError(f'{source} did not create its temporary database')
                if name == 'pdf' and not Path(env['XLANG_PDF_FIXTURE']).read_bytes().startswith(b'%PDF-'):
                    raise RuntimeError(f'{source} did not create a PDF')
            results[source.relative_to(root).as_posix()] = {'jit': True, 'aot': True, 'stdout': actual}
    return results


def inventory(root):
    packages, inputs, examples = {}, {}, []
    for package in sorted(PACKAGES):
        folder = root / package
        manifest = folder / 'xlang.package.json'
        metadata = json.loads(manifest.read_bytes())
        if metadata['name'] != package:
            raise ValueError(f'Unexpected package name in {manifest}')
        members = sorted((folder / 'examples').rglob('*.xl'))
        if not members:
            raise ValueError(f'Missing xlang examples in {folder}')
        for path in [manifest, *(folder / name for name in metadata['artifact']['xlSources']), *members]:
            if not path.resolve().is_relative_to(folder.resolve()):
                raise ValueError(f'Unexpected source outside {folder}')
            inputs[path.relative_to(root).as_posix()] = sha256(path.read_bytes()).hexdigest()
        examples.extend(members)
        packages[package] = {'version': metadata['version'], 'examples': len(members)}
    return packages, inputs, examples


def check(cli, root, jobs, timeout, offline=False):
    native = runtime_inputs(root) if offline else {}
    packages, inputs, examples = inventory(root)
    executable = sha256(cli.read_bytes()).hexdigest()
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(root))

    def run(source):
        result = subprocess.run([cli, 'check', source], cwd=cli.parent, env=env, timeout=timeout,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                encoding='utf-8', errors='replace')
        if result.returncode:
            raise RuntimeError(f'{source}: xl check exited {result.returncode}\n{result.stdout}')
        return source.relative_to(root).as_posix()

    with ThreadPoolExecutor(max_workers=jobs) as pool:
        passed = list(pool.map(run, examples))
    runs = run_offline(cli, root, timeout) if offline else {}
    if offline and native != runtime_inputs(root):
        raise RuntimeError('Offline libraries or resources changed during the checks')
    if (packages, inputs, examples) != inventory(root) or sha256(cli.read_bytes()).hexdigest() != executable:
        raise RuntimeError('CLI, package sources or examples changed during the checks')
    return {'offline': runs, 'offlineInputsSha256': native, 'schema': 1, 'command': 'xl check', 'cliSha256': executable, 'packages': packages,
            'inputsSha256': inputs, 'passed': passed}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=300)
    parser.add_argument('--jobs', type=int, default=1)
    parser.add_argument('--run-offline', action='store_true',
                        help='Also run supported offline examples through JIT and standalone AOT')
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    if args.timeout < 1 or args.jobs < 1:
        parser.error('Timeout and job count must be positive')
    result = check(args.cli.resolve(strict=True), args.package_root.resolve(strict=True), args.jobs, args.timeout,
                   args.run_offline)
    if args.run_offline:
        print(f'JIT and standalone AOT passed for {len(result["offline"])} offline examples')
    if args.receipt:
        with args.receipt.open('x', encoding='utf-8', newline='\n') as output:
            json.dump(result, output, indent=2, sort_keys=True, ensure_ascii=False)
            output.write('\n')
    print(f'xl check passed for {len(result["passed"])} examples from {len(result["packages"])} packages')


if __name__ == '__main__':
    main()
