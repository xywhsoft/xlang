"""Compare offline GLAD queries with GLAD loaders and the emitted xlang import gates."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import tempfile

if __package__:
    from .check_native_extlib import run, sha256
    from .generate_glad_binding import read_sdk
else:
    from check_native_extlib import run, sha256
    from generate_glad_binding import read_sdk


PROGRAM = """import glad

func main(...)
    for name in glad.configuredCommands()
        string line = name
        for provider in glad.commandProviders(name)
            line += "|" + provider
        end
        line += ";"
        for option in glad.commandDefines(name)
            line += "|" + option
        end
        println(line)
    end
end
"""


def expected_rows(package, source, core_reference=None):
    # Verify the pinned header/source pair, then use actual resolver strings
    # (not the MX field names) to reconstruct the available feature routes.
    commands = read_sdk(package / 'include', source, core_reference)[0]
    providers = {'gl' + cmd.name: [] for cmd in commands}
    feature = None
    for line in source.read_text(encoding='utf-8').splitlines():
        loader = re.match(r'static void glad_gl_load_(GL_\w+)\(', line)
        if loader:
            feature = loader[1]
        if line == '}':
            feature = None
        if feature:
            for name in re.findall(r'load\(userptr, "(gl\w+)"\)', line):
                providers[name].append(feature)

    def declarations(file, pattern):
        lines = (package / 'src' / file).read_text(encoding='utf-8').splitlines()
        gates = {}
        for i, line in enumerate(lines):
            match = re.match(pattern, line)
            if not match or match[1] not in providers:
                continue
            name = match[1]
            if name in gates:
                raise ValueError(f'Duplicate declaration {name} in {file}')
            gate = lines[i - 1]
            options = []
            if gate.startswith('#if'):
                options = re.findall(r'defined\((XL_GLAD_\w+)\)', gate)
                if len(options) < 2 or options[0] != 'XL_GLAD_ALL':
                    raise ValueError(f'Bad conditional declaration of {name}')
                options = options[1:]
            gates[name] = options
        if gates.keys() != providers.keys():
            raise ValueError(f'Missing declarations in {file}: {providers.keys() - gates.keys()}')
        return gates

    gates = declarations('core.xl', r'extern "xl_gl_call_\w+".*func _(gl\w+)\(')
    if gates != declarations('glad.xl', r'    func (gl\w+)\('):
        raise ValueError('Import gates and public method gates differ')
    rows = []
    for name, sources in sorted(providers.items()):
        if not sources or len(sources) != len(set(sources)):
            raise ValueError(f'Invalid loader list for {name}')
        # GLAD reloads four entry points in later core versions. The public
        # contract lists the earliest core version and every extension.
        versions = [item for item in sources if item.startswith('GL_VERSION_')]
        extensions = [item for item in sources if item not in versions]
        sources = sorted(versions)[:1] + extensions
        if gates[name] and gates[name] != ['XL_GLAD_' + item[3:] for item in sources]:
            raise ValueError(f'Extension gates differ from the loaders for {name}')
        rows.append('|'.join([name, *sources]) + ';' + ''.join('|' + opt for opt in gates[name]))
    return rows


def check(cli, package, source, timeout, core_reference=None):
    inputs = [package / 'xlang.package.json', *sorted((package / 'src').glob('*.xl')),
              *sorted((package / 'native').iterdir())]
    hashes = {path: sha256(path) for path in inputs}
    sdk_hash = sha256(source)
    reference_hash = sha256(core_reference) if core_reference else None
    rows = expected_rows(package, source, core_reference)

    def verify(output, mode):
        given = output.splitlines()
        if len(given) != len(rows):
            raise RuntimeError(f'{mode}: got {len(given)} rows, expected {len(rows)}')
        for actual, expected in zip(given, rows):
            if actual != expected:
                raise RuntimeError(f'{mode}: got {actual!r}, expected {expected!r}')

    with tempfile.TemporaryDirectory(prefix='xl-glad-registry-') as folder:
        work = Path(folder)
        program = work / 'inventory.xl'
        program.write_text(PROGRAM, encoding='utf-8')
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent))
        run([cli, 'check', program], env, work, timeout)
        verify(run([cli, 'run', program], env, work, timeout), 'jit')
        deploy = work / 'standalone'
        shutil.copytree(package / 'native', deploy)
        exe = deploy / ('inventory.exe' if os.name == 'nt' else 'inventory')
        run([cli, 'build', program, '-o', exe], env, work, timeout)
        env.pop('XLANG_PACKAGE_PATH')
        env['PATH' if os.name == 'nt' else 'LD_LIBRARY_PATH'] = str(deploy)
        verify(run([exe], env, deploy, timeout), 'aot')
    if (any(sha256(p) != h for p, h in hashes.items()) or sha256(source) != sdk_hash or
            (core_reference and sha256(core_reference) != reference_hash)):
        raise RuntimeError('GLAD candidate changed during the test')
    return {'commands': len(rows), 'optional': sum(';|' in r for r in rows),
            'multiple_providers': sum(r.split(';')[0].count('|') > 1 for r in rows),
            'rows_sha256': hashlib.sha256('\n'.join(rows).encode()).hexdigest(),
            'core_reference_sha256': reference_hash,
            'gl_c_sha256': sdk_hash, 'check': True, 'jit': True, 'standalone_aot': True,
            'inputs': {p.relative_to(package).as_posix(): h for p, h in hashes.items()}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--source', type=Path, required=True, help='Matching GLAD gl.c')
    parser.add_argument('--glad-core-reference', type=Path, help='Pinned full core gl.h for compatibility')
    parser.add_argument('--receipt', type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=180)
    args = parser.parse_args()
    receipt = check(args.cli.resolve(), args.package_root.resolve() / 'glad', args.source, args.timeout,
                    args.glad_core_reference)
    args.receipt.write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    print('GLAD inventory ok', receipt['commands'], receipt['optional'], receipt['multiple_providers'])


if __name__ == '__main__':
    main()
