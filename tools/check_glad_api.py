"""Exercise all generated GLAD methods against typed test functions in a temporary library."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

if __package__:
    from .check_native_extlib import check_output, run, sha256
    from .generate_glad_binding import parse, xl_type
else:
    from check_native_extlib import check_output, run, sha256
    from generate_glad_binding import parse, xl_type


def sample(native, index):
    """Different values per argument, including the high bits of each integer width."""
    kind = xl_type(native)
    if kind == 'point':
        return f'({native})probe_address({index})', f'probeAddress({index})'
    numbers = {'c_uchar': 200, 'c_short': -30000, 'c_uint': 4000000000,
               'c_int': -2000000000, 'uint64': 18446744073709551000,
               'c_intptr': -7000000000, 'c_ssize': 8000000000,
               'c_double': -1.125, 'c_float': 12.25}
    number = numbers[kind] + index
    suffix = 'ULL' if kind == 'uint64' else ''
    return f'({native})({number}{suffix})', f'{kind}({number})'


def fixture(commands, constants):
    c = ["""#include <glad/gl.h>
#include <string.h>
#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static unsigned long long addresses[16];
static unsigned int called;
static int active;
static unsigned int failure;
API void *probe_address(int i) { return &addresses[i]; }
API void probe_start(void) { active = 1; called = 0; }
API unsigned int probe_finish(void) { active = 0; return failure ? 0 : called; }
"""]
    xl = ['import glad',
          'extern "probe_address" @no_raise func probeAddress(c_int index) as point',
          'extern "probe_start" @no_raise func probeStart()',
          'extern "probe_finish" @no_raise func probeFinish() as c_uint',
          'extern "probe_loader" @no_raise func probeLoader() as point',
          'extern "probe_user_loader" @no_raise func probeUserLoader() as point']
    lookups = []
    blocks = []
    for i, cmd in enumerate(commands):
        if i % 20 == 0:
            blocks.append([])
        params = ', '.join(f'{native} v{n}' for n, (native, _) in enumerate(cmd.args)) or 'void'
        c.append(f'static {cmd.result} GLAD_API_PTR check_{cmd.name}({params}) {{')
        # The loader itself only needs a version and an empty extension list.
        if cmd.name == 'GetString':
            c.append('    if (!active) return (const GLubyte *)"3.3 test";')
        if cmd.name == 'GetIntegerv':
            c.append('    if (!active) { *v1 = 0; return; }')
        c.append(f'    if (!active || called++ != {i}) failure = 1;')
        args = []
        for j, (native, _) in enumerate(cmd.args):
            expected, value = sample(native, j)
            c.append(f'    if (v{j} != {expected}) failure = 1;')
            args.append(value)
        invocation = f'gl.gl{cmd.name}({", ".join(args)})'
        if cmd.result != 'void':
            result, expected = sample(cmd.result, 14)
            c.append(f'    return {result};')
            invocation = f'assert {invocation} == {expected}'
        c.append('}')
        # Assignment to the vendor typedef ensures that the C test function
        # matches the real ABI independently of the xlang type mapping.
        lookups.append(f'    if (!strcmp(name, "gl{cmd.name}")) {{ {cmd.pfn} fn = check_{cmd.name}; '
                       'return (GLADapiproc)fn; }')
        blocks[-1].append(invocation)
    c.extend(['static GLADapiproc load(const char *name) {', *lookups, '    return NULL;', '}', """
static GLADapiproc load_user(void *data, const char *name)
{
    if (data != probe_address(15)) failure = 1;
    return load(name);
}
API void *probe_loader(void) { return (void *)load; }
API void *probe_user_loader(void) { return (void *)load_user; }
"""])
    for i, (name, raw) in enumerate(constants):
        if i % 40 == 0:
            blocks.append([])
        value = int(raw, 0)
        blocks[-1].append(f'assert uint64(glad.{name}) == uint64({value})')
    for i, group in enumerate(blocks):
        xl.extend([f'func part{i}(glad.GL gl)', *('    ' + action for action in group), 'end'])
    xl.extend(['func verify(glad.GL gl)', '    probeStart()',
               *(f'    part{i}(gl)' for i in range(len(blocks))),
               f'    assert probeFinish() == {len(commands)}', '    gl.close()', 'end',
               'func main(...)', '    verify(glad.loadGLNative(probeLoader()))',
               '    verify(glad.loadGLUserPtr(probeUserLoader(), probeAddress(15)))',
               '    print("GLAD dispatch ABI ok")', 'end'])
    return '\n'.join(c) + '\n', '\n'.join(xl) + '\n'


def check(cli, package, timeout):
    windows = os.name == 'nt'
    library = 'glad_probe.dll' if windows else 'libglad_probe.so'
    header = package / 'include/glad/gl.h'
    commands, flags, constants = parse(header.read_text(encoding='utf-8'))
    c, xl = fixture(commands, constants)
    inputs = [header, package / 'xlang.package.json', *sorted((package / 'src').glob('*.xl')),
              *sorted((package / 'native').iterdir())]
    hashes = {path: sha256(path) for path in inputs}
    with tempfile.TemporaryDirectory(prefix='xl-glad-probe-') as directory:
        work = Path(directory)
        root = work / 'packages'
        probe = root / 'glad'
        shutil.copytree(package, probe)
        native = probe / 'native'
        code, program = work / 'probe.c', work / 'probe.xl'
        code.write_text(c, encoding='utf-8', newline='\n')
        program.write_text(xl, encoding='utf-8', newline='\n')
        subprocess.run(['gcc', '-std=c11', '-shared', '-O1', '-Wall', '-Wextra', '-Werror',
                        '-static-libgcc' if windows else '-fPIC', '-I', probe / 'include',
                        code, '-o', native / library], check=True, timeout=timeout)
        manifest = probe / 'xlang.package.json'
        meta = json.loads(manifest.read_text(encoding='utf-8'))
        for key in ('links', 'loadlibs'):
            meta[key].append('native/' + library)
        manifest.write_text(json.dumps(meta), encoding='utf-8')
        env = os.environ.copy()
        env['XLANG_PACKAGE_PATH'] = str(root)
        run([cli, 'check', program], env, cli.parent, timeout=timeout)
        check_output([cli, 'run', program], env, cli.parent, 'GLAD dispatch ABI ok', timeout)
        deploy = work / 'standalone'
        shutil.copytree(native, deploy)
        exe = deploy / ('probe.exe' if windows else 'probe')
        run([cli, 'build', program, '-o', exe], env, cli.parent, timeout=timeout)
        env.pop('XLANG_PACKAGE_PATH')
        env['PATH' if windows else 'LD_LIBRARY_PATH'] = str(deploy)
        check_output([exe], env, deploy, 'GLAD dispatch ABI ok', timeout)
    if any(sha256(p) != h for p, h in hashes.items()):
        raise RuntimeError('GLAD candidate changed during the test')
    return {'commands': len(commands), 'argument_slots': sum(len(cmd.args) for cmd in commands),
            'constants': len(constants), 'version_fields': len(flags),
            'loaders': ['GLADloadfunc', 'GLADuserptrloadfunc'],
            'fixture': 'typed test entry points, no real driver',
            'check': True, 'jit': True, 'standalone_aot': True,
            'inputs': {p.relative_to(package).as_posix(): h for p, h in hashes.items()}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=180)
    args = parser.parse_args()
    receipt = check(args.cli.resolve(strict=True), args.package_root.resolve(strict=True) / 'glad', args.timeout)
    args.receipt.write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    print('GLAD dispatch ABI ok', receipt['commands'], receipt['argument_slots'], receipt['constants'])


if __name__ == '__main__':
    main()
