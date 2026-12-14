"""Run every native fixture in an intact build_lsp_core.py --build-only build."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import time

from build_lsp_core import native_test_arguments, native_test_passed, native_test_timeout
from lsp_profile_inputs import digest, runtime_programs, verify_native_runs

ROOT = Path(__file__).resolve().parents[2]


def fixtures(build, directory):
    if (build.get('status') != 'passed' or not build.get('testsBuilt') or build.get('testsRun')
            or not build.get('serverBuilt') or build.get('testOverrides')):
        raise ValueError('Expected an unmodified --server --build-only build')
    suffix = '.exe' if os.name == 'nt' else ''
    products = {'xlang-analysis-core.a', 'xlangs.exe' if os.name == 'nt' else 'xlang-ls'}
    outputs = build['outputs']
    if not products < outputs.keys():
        raise ValueError('Missing native test programs, core archive or platform server')
    programs = {}
    for name, expected in outputs.items():
        if name in products:
            continue
        if Path(name).name != name or not name.endswith('_test' + suffix) or Path(name).stem in programs:
            raise ValueError('Unexpected native build output: ' + name)
        programs[Path(name).stem] = dict(path=directory / name, sha256=expected)
    links = [Path(cmd[cmd.index('-o') + 1]).resolve() for cmd in build['commands']
             if '-o' in cmd and '-c' not in cmd]
    expected = {directory / name for name in outputs if name != 'xlang-analysis-core.a'}
    if len(links) != len(expected) or set(links) != expected:
        raise ValueError('Linked programs differ from recorded build outputs')
    return programs


def verify_inputs(build, directory):
    for group in ('inputs', 'objectOutputs', 'outputs'):
        for name, expected in build[group].items():
            path = directory / name if group == 'outputs' else Path(name)
            if digest(path) != expected:
                raise ValueError('Build material changed: ' + str(path))


def run_one(name, program, runtime, work):
    work.mkdir()
    tmp = work / 'tmp'
    tmp.mkdir()
    env = dict(os.environ, TEMP=str(tmp), TMP=str(tmp), TMPDIR=str(tmp))
    args = native_test_arguments(name, work)
    row = dict(name=name, program=str(program['path']), programSha256=program['sha256'],
               work=str(work), arguments=args, timeout=native_test_timeout(name))
    stdout, stderr = work / 'stdout.log', work / 'stderr.log'
    with runtime_programs({name: program}, runtime) as active:
        with stdout.open('xb') as out, stderr.open('xb') as err:
            started = time.monotonic()
            try:
                process = subprocess.run([active[name]['path'], *args], env=env, cwd=work,
                                         stdout=out, stderr=err, timeout=row['timeout'])
                row['exit'] = process.returncode
            except subprocess.TimeoutExpired:
                row.update(exit=None, timedOut=True)
            row['elapsedSeconds'] = round(time.monotonic() - started, 3)
    row.update(stdoutSha256=digest(stdout), stderrSha256=digest(stderr),
               completed=native_test_passed(stdout.read_bytes()))
    row['passed'] = row['exit'] == 0 and row['completed']
    return row


def run(directory, output):
    runtime = ROOT / 'release' / ('win_x64' if os.name == 'nt' else 'linux_x64')
    if output.is_relative_to((ROOT / 'release').resolve()) or output.is_relative_to(directory):
        raise ValueError('Use a fresh evidence directory outside release/ and the build')
    report = directory / 'build-result.json'
    identity = digest(report)
    build = json.loads(report.read_bytes())
    programs = fixtures(build, directory)
    verify_inputs(build, directory)
    output.mkdir(parents=True)
    receipt = dict(schema='xlang-lsp-native-suite-1', status='running', build=str(report),
                   buildSha256=identity, runtime=str(runtime), expected=len(programs), runs=[])

    def save():
        temp = output / 'result.tmp'
        temp.write_text(json.dumps(receipt, indent=2, ensure_ascii=False) + '\n', encoding='utf8')
        temp.replace(output / 'result.json')

    save()
    try:
        for i, (name, program) in enumerate(programs.items(), 1):
            row = run_one(name, program, runtime, output / f'{i:03}')
            receipt['runs'].append(row)
            save()
            print(f"{i}/{len(programs)} {name} {'passed' if row['passed'] else 'FAILED'}", flush=True)
        if digest(report) != identity:
            raise ValueError('Build report changed during native tests')
        verify_inputs(build, directory)
        if all(row['passed'] for row in receipt['runs']):
            verify_native_runs(build, directory, dict(receipt, status='passed'))
            receipt['status'] = 'passed'
    finally:
        if receipt['status'] == 'running':
            receipt['status'] = 'failed'
        save()
    return receipt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    try:
        receipt = run(args.build.resolve(strict=True), args.output.resolve())
    except (KeyError, OSError, ValueError) as error:
        parser.exit(1, f'Native test suite failed: {error}\n')
    print(receipt['status'], sum(r['passed'] for r in receipt['runs']), '/', receipt['expected'])
    return int(receipt['status'] != 'passed')


if __name__ == '__main__':
    sys.exit(main())
