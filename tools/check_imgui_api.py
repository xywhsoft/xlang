"""Exercise every generated ImGui declaration without executing dummy C calls."""
from __future__ import annotations

import argparse
import ctypes
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def fixture(module):
    functions = re.findall(r'^export extern "(\w+)" .*? func (\w+)\(([^)]*)\)', module, re.M)
    aliases = dict(re.findall(r'export typedef (\w+) = (\w+)', module))
    structs = set(re.findall(r'export extern "[^"]+" struct (\w+)', module))

    def dummy(kind):
        while kind in aliases:
            kind = aliases[kind]
        if kind.endswith('?') or kind == 'point':
            return 'null'
        if kind == 'bool':
            return 'false'
        if kind == 'string':
            return '"x"'
        if kind == 'c_vararg':
            return 'c_int(0)'
        if kind.startswith('c_'):
            return kind + '(0)'
        return 'imgui.' + kind + ('()' if kind in structs else '(ptr)')

    lines = ['import imgui', '']
    calls = []
    checks = []
    for _, name, params in functions:
        args = [dummy(item.split()[0]) for item in params.split(', ') if item]
        checks.append(f'    imgui.{name}({", ".join(args)})')
    for i in range(0, len(checks), 40):
        lines.extend([f'func probe{i}(point ptr)', *checks[i:i+40], 'end', ''])
        calls.append(f'        probe{i}(ptr)')
    members = []
    for ctype, name, body in re.findall(r'export extern "([^"]+)" class (\w+) [^\n]*\n(.*?)\nend', module, re.S):
        keys = re.findall(r'@c_field get (\w+)\(', body)
        if keys:
            members.extend((ctype, key) for key in keys)
            lines.append(f'func inspect{name}(imgui.{name} item)')
            for key in keys:
                lhs = f'item.{key}' if f'@c_field let {key}(' in body else f'auto read_{key}'
                lines.append(f'    {lhs} = item.{key}')
            lines.extend(['end', ''])
            calls.append(f'        inspect{name}(imgui.{name}(ptr))')
    lines.extend(['func main(...)', '    point ptr = null',
                  '    if imgui.DearBindings_GetVersionNumber() < 0 then', *calls,
                  '    end', '    print("ImGui ABI ok")', 'end', ''])
    return '\n'.join(lines), {symbol for symbol, _, _ in functions}, members


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', required=True, type=Path)
    parser.add_argument('--cli', required=True, type=Path)
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    root, cli = args.package_root.resolve(), args.cli.resolve()
    pkg = root / 'imgui'
    module = (pkg / 'src/binding.xl').read_text(encoding='utf-8')
    fixture_src, functions, members = fixture(module)
    constants = re.findall(r'^export const c_(?:u?int|ulonglong) (\w+) = (-?\d+)$', module, re.M)
    metadata = json.loads((pkg / 'xlang.package.json').read_text(encoding='utf-8'))
    library = pkg / 'native' / metadata['native']['loadName']
    preprocessed = subprocess.check_output(
        ['gcc', '-P', '-E', '-x', 'c', '-DCIMGUI_API=XL_IMGUI_EXPORT', '-I', pkg / 'include', '-'],
        input='#include "dcimgui.h"\n', text=True)
    api = set(re.findall(r'^XL_IMGUI_EXPORT [^(;]*?\b(\w+)\s*\(', preprocessed, re.M))
    declared = set(re.findall(r'^export extern "\w+" .*? func (\w+)\(', module, re.M))
    native = ctypes.CDLL(str(library))
    missing = api - declared
    unlinked = [name for name in api if not hasattr(native, name)]
    if len(api) != 744 or missing or unlinked:
        raise ValueError(f'Found {len(api)} API entries, missing {sorted(missing)}, unlinked {unlinked}')
    env = os.environ.copy()
    env['XLANG_PACKAGE_PATH'] = str(root)
    path = 'PATH' if os.name == 'nt' else 'LD_LIBRARY_PATH'
    env[path] = os.pathsep.join([str(pkg / 'native'), str(cli.parent), env.get(path, '')])
    with tempfile.TemporaryDirectory(prefix='xl-imgui-check-') as directory:
        work = Path(directory)
        probe, emitted = work / 'probe.xl', work / 'out/probe.c'
        emitted.parent.mkdir()
        probe.write_text(fixture_src, encoding='utf-8')
        source = '#include "imgui_binding_abi.h"\n' + ''.join(
            f'_Static_assert({key} == ({value}), "{key}");\n' for key, value in constants)
        subprocess.run(['gcc', '-std=c11', '-I', pkg / 'include', '-x', 'c', '-fsyntax-only', '-'],
                       input=source, text=True, check=True, cwd=work)
        subprocess.run([cli, 'cgen', probe, '--emit', emitted], env=env, cwd=work, check=True)
        code = emitted.read_text(encoding='utf-8')
        subprocess.run(['gcc', '-std=c11', '-I', cli.parent / 'include', '-I', pkg / 'include',
                        '-fsyntax-only', emitted], cwd=work, check=True)
        missing = functions - set(re.findall(r'XLIR_NATIVE_IS_FUNCTION\(&(\w+),', code))
        absent = [f'{view}.{key}' for view, key in members
                  if f'XLIR_NATIVE_IS_TYPE((({view})0)->{key},' not in code]
        if missing or absent:
            raise ValueError(f'ABI checks missing for {sorted(missing)[:10]} {absent[:10]}')
        result = subprocess.run([cli, 'run', probe], env=env, cwd=work, check=True,
                                stdout=subprocess.PIPE, text=True)
        if result.stdout.strip() != 'ImGui ABI ok':
            raise RuntimeError(result.stdout)
        executable = work / ('abi.exe' if os.name == 'nt' else 'abi')
        subprocess.run([cli, 'build', probe, '-o', executable], env=env, cwd=work, check=True)
        for dependency in (pkg / "native").iterdir():
            shutil.copy2(dependency, work)
        env.pop('XLANG_PACKAGE_PATH')
        env[path] = str(work)
        if subprocess.check_output([executable], env=env, cwd=work, text=True).strip() != 'ImGui ABI ok':
            raise RuntimeError('Unexpected standalone ABI probe output')
    report = json.dumps(dict(exports=len(api), declarations=len(functions), fields=len(members),
                             constants=len(constants), jit=True, standalone=True), indent=2)
    print(report)
    if args.receipt:
        args.receipt.write_text(report + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
