"""Smoke-test the actual bundled server and compiler, without a reference installation."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

from lsp_profile_inputs import digest


TOOLS = Path(__file__).resolve().parent
RELEASE = TOOLS.parents[1] / 'release'
SUITES = (
    'stdio_entry', 'incremental', 'native_analysis', 'frontend_cancel',
    'declaration', 'standard_rename', 'import_recovery', 'empty_expression',
    'collection_completion', 'property_completion', 'protocol_methods',
    'signature_help', 'indexed_signature', 'inlay_parameters', 'initializer_verification',
)


def check(runtime, output, version, expected):
    runtime = runtime.resolve(strict=True)
    output = output.resolve()
    if output.is_relative_to(runtime) or output.is_relative_to(RELEASE.resolve()):
        raise ValueError('Put test results outside the runtime and release tree.')
    windows = sys.platform == 'win32'
    server = runtime / ('xlang-ls.exe' if windows else 'xlang-ls')
    compiler = runtime / ('xl.exe' if windows else 'xl')
    libraries = ('xl.dll', 'xlc.dll') if windows else ('libxl.so', 'libxlc.so')
    files = (server, compiler, *(runtime / name for name in libraries))
    before = {p.name: digest(p) for p in files}
    if before[server.name] != expected.lower():
        raise ValueError('The installed server differs from the selected package.')
    output.mkdir(parents=True)
    temp = output / 'tmp'
    temp.mkdir()
    env = dict(os.environ, TMP=str(temp), TEMP=str(temp), TMPDIR=str(temp))
    env.pop('PYTHONOPTIMIZE', None)  # The protocol fixtures use assertions.
    report = dict(status='failed', runtime=str(runtime), inputs=before, checks=[])
    try:
        for name in SUITES:
            script = TOOLS / f'check_lsp_{name}.py'
            folder = output / name
            command = [sys.executable, '-B', '-X', 'utf8', str(script),
                       '--server', str(server), '--output', str(folder)]
            if name in ('stdio_entry', 'incremental'):
                command.extend(('--compiler', str(compiler)))
            if name in ('signature_help', 'frontend_cancel'):
                command.extend(('--expect-server-version', version))
            log = output / (name + '.log')
            with log.open('xb') as stream:
                result = subprocess.run(command, cwd=runtime, env=env, stdout=stream,
                                        stderr=subprocess.STDOUT, timeout=240)
            if result.returncode:
                raise ValueError(f'{name} failed, see {log}')
            receipt = folder / 'result.json'
            row = json.loads(receipt.read_bytes())
            if row['status'] != 'passed' or row.get('serverSha256', expected.lower()) != expected.lower():
                raise ValueError(f'Invalid acceptance result for {name}')
            if name == 'stdio_entry':
                if row['version'] != version or row['serverSha256'] != before[server.name]:
                    raise ValueError('The running server does not match the requested version and digest.')
                report['version'] = row['version']
            if any(digest(p) != before[p.name] for p in files):
                raise ValueError(f'Runtime inputs changed during {name}')
            report['checks'].append(dict(suite=name, resultSha256=digest(receipt), logSha256=digest(log)))
            print(name, 'passed', flush=True)
        report['status'] = 'passed'
    finally:
        (output / 'result.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runtime', type=Path,
                        default=RELEASE / ('win_x64' if sys.platform == 'win32' else 'linux_x64'))
    parser.add_argument('--version', required=True, help='Expected language server version')
    parser.add_argument('--sha256', required=True, help='Expected uncompressed language server SHA-256')
    parser.add_argument('--output', type=Path, required=True, help='New evidence directory outside release/')
    args = parser.parse_args()
    try:
        check(args.runtime, args.output, args.version, args.sha256)
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        parser.exit(1, str(error) + '\n')


if __name__ == '__main__':
    main()
