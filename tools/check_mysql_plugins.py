"""Build local Connector/C plugins and exercise them in fresh processes."""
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
    provider = source.with_name('plugin_provider.c')
    native_test = source.parent.parent / 'native/plugin_test.c'
    table = package / 'include/mysql_client_plugins.h'
    sample = package / 'test/plugin_load.xl'
    registration = package / 'test/plugin_register.xl'
    terminal = package / 'examples/terminal_plugins.xl'
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('MYSQL_', 'MARIADB_', 'XLANG_MYSQL_', 'XLANG_PACKAGE_PATH'))}
    env.update(TEMP=str(root), TMP=str(root), TMPDIR=str(root))
    inputs = (source, provider, native_test, table, sample, registration, terminal,
              package / 'xlang.package.json', Path(__file__))
    files = {p.name: sha(p) for p in inputs}
    flags = ['-static-libgcc'] if windows else ['-fPIC']
    flags.extend(['-I', str(table.parent)])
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

    providers = []
    for name in ['terminal', 'alternate']:
        output = plugins / (name + ('.dll' if windows else '.so'))
        option = ['-DOTHER_VERSION'] if name == 'alternate' else []
        run(name, ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2', '-shared',
                   *flags, *option, provider, '-o', output])
        files[output.name] = sha(output)
        providers.append(output)

    for library in (package / 'native').iterdir():
        if not library.is_file():
            continue
        shutil.copyfile(library, root / library.name)
        files[library.name] = sha(library)
    if not windows:
        env['LD_LIBRARY_PATH'] = str(root)

    driver = root / ('libmariadb.dll' if windows else 'libmariadb.so.3')
    libraries = ['-lws2_32'] if windows else ['-ldl', '-pthread']
    ownership = {}
    for option in ['-O1', '-O2']:
        probe = root / ('probe.exe' if windows else 'probe')
        run('native build', ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', option,
                             *flags, native_test, driver, *libraries, '-o', probe])
        ownership[option] = {
            'program': sha(probe),
            'stdout': run('ownership', [probe, *providers], b'MySQL plugin ownership and reentry ok'),
        }

    def check(program_source, args, expected):
        program = root / (program_source.stem + ('.exe' if windows else ''))
        env['XLANG_PACKAGE_PATH'] = str(package.parent)
        runs = {'check': run('check', [cli, 'check', program_source], b'ok'),
                'jit': run('jit', [cli, 'run', program_source, '--', *args], expected),
                'build': run('build', [cli, 'build', program_source, '-o', program])}
        del env['XLANG_PACKAGE_PATH']
        runs['aot'] = run('aot', [program, *args], expected)
        if runs['jit'] != runs['aot']:
            raise ValueError(f'Plugin fixture output changed for {program_source.name}')
        return {'runs': runs, 'program': sha(program)}

    ordinary = plugins / ('xl_trace_plain.dll' if windows else 'xl_trace_plain.so')
    dynamic = check(sample, ['trace-fixture', plugins], b'MySQL two local trace plugins and init recovery ok')
    static = check(registration, ['plugin-tables', *providers, ordinary],
                   b'MySQL static plugin registration, retry and lifetime ok')
    example = check(terminal, ['--provider', providers[0]], b'Terminal ready pvio_socket Scan log Label log')
    return dict(files=files, **dynamic, registration=static, example=example, ownership=ownership, server=False)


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
