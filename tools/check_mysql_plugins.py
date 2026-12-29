"""Build two local Connector/C test plugins and exercise them in fresh processes."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verify(cli, package, sdk, includes, root):
    windows = os.name == 'nt'
    plugins = root / 'test plugins'
    plugins.mkdir()
    source = Path(__file__).resolve().parents[1] / 'lib/bindings/mysql/test/plugin_fixture.c'
    sample = package / 'test/plugin_load.xl'
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('MYSQL_', 'MARIADB_', 'XLANG_MYSQL_', 'XLANG_PACKAGE_PATH'))}
    env.update(TEMP=str(root), TMP=str(root), TMPDIR=str(root))
    files = {p.name: sha(p) for p in [source, sample, package / 'xlang.package.json', Path(__file__)]}
    flags = ['-static-libgcc'] if windows else ['-fPIC']
    for folder in [sdk, *includes]:
        flags.extend(['-isystem', str(folder)])

    def run(stage, command, expected=None):
        result = subprocess.run(list(map(str, command)), env=env, cwd=root, timeout=1200, capture_output=True)
        if result.returncode or (expected and result.stdout.strip() != expected):
            raise RuntimeError(f'Unexpected result for {stage} ({result.returncode})')
        return hashlib.sha256(result.stdout).hexdigest()

    for name in ['xl_trace_plain', 'xl_trace_label']:
        output = plugins / (name + ('.dll' if windows else '.so'))
        option = ['-DEXPECT_OPTION'] if name.endswith('label') else []
        run(name, ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2', '-shared',
                   *flags, *option, source, '-o', output])
        files[output.name] = sha(output)

    program = root / ('customer.exe' if windows else 'customer')
    args = ['trace-fixture', plugins]
    expected = b'MySQL two local trace plugins and init recovery ok'
    env['XLANG_PACKAGE_PATH'] = str(package.parent)
    runs = {'check': run('check', [cli, 'check', sample], b'ok'),
            'jit': run('jit', [cli, 'run', sample, '--', *args], expected),
            'build': run('build', [cli, 'build', sample, '-o', program])}
    del env['XLANG_PACKAGE_PATH']
    for library in (package / 'native').iterdir():
        if not library.is_file():
            continue
        shutil.copyfile(library, root / library.name)
        files[library.name] = sha(library)
    if not windows:
        env['LD_LIBRARY_PATH'] = str(root)
    runs['aot'] = run('aot', [program, *args], expected)
    if runs['jit'] != runs['aot']:
        raise ValueError('Trace fixture output changed between JIT and AOT')
    return dict(files=files, runs=runs, program=sha(program), server=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('cli', 'package-root', 'sdk-root', 'receipt'):
        parser.add_argument('--' + key, required=True, type=Path)
    parser.add_argument('-I', dest='includes', action='append', type=Path, default=[])
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='xlang-mysql-plugins-') as directory:
        root = Path(directory).resolve()
        if root.parent != Path(tempfile.gettempdir()).resolve():
            raise RuntimeError('Unexpected fixture parent')
        receipt = verify(args.cli.resolve(), args.package_root.resolve() / 'mysql', args.sdk_root.resolve(),
                         [p.resolve() for p in args.includes], root)
    args.receipt.write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf8')
    print('MySQL local plugins passed static, JIT and standalone checks')


if __name__ == '__main__':
    main()
