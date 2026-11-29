"""Validate a native Release build and install xlang-ls in a Linux x64 runtime."""
import argparse
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile

from lsp_profile_inputs import digest


TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parents[1]
ENGINE = ('xl', 'libxl.so', 'libxlc.so')
PROGRAM = 'xlang-ls'


def regular_digest(path, optional=False):
    try:
        mode = path.lstat().st_mode
    except FileNotFoundError:
        if optional:
            return None
        raise
    if not stat.S_ISREG(mode):
        raise ValueError(f'Expected a regular file: {path}')
    return digest(path)


def install(report, runtime, output):
    if sys.platform != 'linux' or os.uname().machine != 'x86_64':
        raise ValueError('Run the installer on Linux x86_64.')
    import fcntl

    report = report.resolve(strict=True)
    metadata = report.read_bytes()
    build = json.loads(metadata)
    if (not isinstance(build, dict) or build.get('schema') != 1 or build.get('status') != 'passed' or
            build.get('configuration') != 'Release' or build.get('serverBuilt') is not True or
            build.get('windowsApiTarget') is not None or not isinstance(build.get('outputs'), dict)):
        raise ValueError('Use the report from a completed Linux Release language-server build.')
    candidate = report.with_name(PROGRAM)
    expected = build['outputs'][PROGRAM]
    if regular_digest(candidate) != expected:
        raise ValueError('Language-server bytes differ from the build report.')

    runtime = runtime.resolve(strict=True)
    output = output.resolve()
    if output.is_relative_to(runtime):
        raise ValueError('Place the installation report outside the runtime.')
    target = runtime / PROGRAM
    lock = os.open(runtime, os.O_RDONLY | os.O_DIRECTORY)
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        engine = {name: regular_digest(runtime / name) for name in ENGINE}
        previous = regular_digest(target, optional=True)
        output.mkdir(parents=True, exist_ok=False)
        result = dict(schema=1, status='failed', platform='linux_x64', program=str(target),
                      sha256=expected, engine=engine, previousSha256=previous, buildReport=str(report),
                      buildReportSha256=digest(report), checks={})
        staged = None
        try:
            fd, name = tempfile.mkstemp(prefix='.xlang-ls-', dir=runtime)
            staged = Path(name)
            with os.fdopen(fd, 'wb') as destination, candidate.open('rb') as source:
                shutil.copyfileobj(source, destination)
                destination.flush()
                os.fchmod(destination.fileno(), 0o755)
                os.fsync(destination.fileno())
            if digest(staged) != expected:
                raise ValueError('Language-server staging copy differs from the build report.')

            compiler = runtime / 'xl'
            checks = {'compiler': [compiler, '--version']}
            for key, script in (('stdio', 'check_lsp_stdio_entry.py'), ('incremental', 'check_lsp_incremental.py')):
                checks[key] = [sys.executable, '-B', TOOLS / script, '--server', staged,
                               '--compiler', compiler, '--output', output / key]
            for key, command in checks.items():
                log = output / (key + '.log')
                with log.open('xb') as stream:
                    test = subprocess.run(command, cwd=runtime, stdout=stream,
                                          stderr=subprocess.STDOUT, timeout=90)
                result['checks'][key] = dict(exitCode=test.returncode, log=log.name)
                if test.returncode != 0:
                    raise ValueError(f'Installation check failed: {log}')

            if (report.read_bytes() != metadata or regular_digest(candidate) != expected or
                    regular_digest(staged) != expected or regular_digest(target, optional=True) != previous or
                    {name: regular_digest(runtime / name) for name in ENGINE} != engine):
                raise ValueError('Installation inputs changed during verification.')
            result['serverVersion'] = json.loads((output / 'stdio/result.json').read_bytes())['version']
            if previous == expected and os.access(target, os.X_OK):
                result['status'] = 'already-installed'
            else:
                if previous is not None:
                    backup = output / 'previous-xlang-ls'
                    shutil.copy2(target, backup)
                    if digest(backup) != previous or regular_digest(target) != previous:
                        raise ValueError('Previous language server changed while it was being saved.')
                    result['previousProgram'] = backup.name
                os.replace(staged, target)
                result['status'] = 'installed'
        except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
            result['error'] = str(error)
            raise
        finally:
            if staged is not None:
                staged.unlink(missing_ok=True)
            (output / 'install-result.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
        return result
    finally:
        os.close(lock)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-report', type=Path, required=True)
    parser.add_argument('--runtime', type=Path, default=ROOT / 'release/linux_x64')
    parser.add_argument('--output', type=Path, required=True, help='Fresh installation receipt directory outside the runtime')
    args = parser.parse_args()
    try:
        result = install(args.build_report, args.runtime, args.output)
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        parser.exit(1, f'Linux LSP installation failed: {error}\n')
    print(json.dumps(result, ensure_ascii=False))


if __name__ == '__main__':
    main()
