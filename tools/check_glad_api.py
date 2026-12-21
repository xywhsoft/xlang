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
    from .generate_glad_binding import extension_flags, parse, profile, xl_type
else:
    from check_native_extlib import check_output, run, sha256
    from generate_glad_binding import extension_flags, parse, profile, xl_type


def sample(native, index):
    """Different values per argument, including the high bits of each integer width."""
    kind = xl_type(native)
    if kind == 'point':
        return f'({native})probe_address({index})', f'probeAddress({index})'
    numbers = {'c_schar': -100, 'c_ushort': 60000, 'int64': -9000000000,
               'c_uchar': 200, 'c_short': -30000, 'c_uint': 4000000000,
               'c_int': -2000000000, 'uint64': 18446744073709551000,
               'c_intptr': -7000000000, 'c_ssize': 8000000000,
               'c_double': -1.125, 'c_float': 12.25}
    number = numbers[kind] + index
    suffix = 'ULL' if kind == 'uint64' else ''
    return f'({native})({number}{suffix})', f'{kind}({number})'


def fixture(commands, flags, constants, extensions=()):
    c = ["""#include <glad/gl.h>
#include <string.h>
#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static unsigned long long addresses[32];
static unsigned int called;
static int active;
static unsigned int failure;
static const char *driver;
static int incomplete;
API void probe_set(int version, int missing) {
    static const char *versions[] = {"3.3", "4.0", "4.1", "4.2", "4.3", "4.4", "4.5", "4.6"};
    driver = versions[version]; incomplete = missing;
}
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
    xl.append('extern "probe_set" @no_raise func probeSet(c_int version, c_int missing)')
    if extensions:
        c.append('static const char *extensions[] = {' + ', '.join(f'"GL_{e}"' for e in extensions) + '};')
    lookups = []
    blocks = []
    for i, cmd in enumerate(commands):
        if i % 20 == 0:
            blocks.append([])
        params = ', '.join(f'{native} v{n}' for n, (native, _) in enumerate(cmd.args)) or 'void'
        c.append(f'static {cmd.result} GLAD_API_PTR check_{cmd.name}({params}) {{')
        # Keep the synthetic extension list empty for the core-version tests.
        if cmd.name == 'GetString':
            c.append('    if (!active) return (const GLubyte *)driver;')
        if cmd.name == 'GetIntegerv':
            if any(item.name == 'Begin' for item in commands):
                c.append('    if (!active && v0 == GL_CONTEXT_PROFILE_MASK) {')
                c.append('        *v1 = incomplete == 2 ? GL_CONTEXT_COMPATIBILITY_PROFILE_BIT : GL_CONTEXT_CORE_PROFILE_BIT;')
                c.append('        return; }')
            c.append(f'    if (!active) {{ *v1 = incomplete >= 2 ? {len(extensions)} : 0; return; }}')
        if cmd.name == 'GetStringi' and extensions:
            c.append(f'    if (!active) return v1 < {len(extensions)} ? (const GLubyte *)extensions[v1] : NULL;')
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
    c.extend(['static GLADapiproc load(const char *name) {', '    if (incomplete == 1 && !strcmp(name, "glSpecializeShader")) return NULL;',
              '    if (incomplete == 3 && (!strcmp(name, "glCreateBuffers") || !strcmp(name, "glGetTextureHandleARB"))) return NULL;',
              *lookups, '    return NULL;', '}', """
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
        if value < 0:
            blocks[-1].append(f'assert glad.{name} == c_int({value})')
        else:
            blocks[-1].append(f'assert uint64(glad.{name}) == uint64({value})')
    for i, group in enumerate(blocks):
        xl.extend([f'func part{i}(glad.GL gl)', *('    ' + action for action in group), 'end'])
    xl.extend(['func verify(glad.GL gl)', '    probeStart()',
               *(f'    part{i}(gl)' for i in range(len(blocks))),
               f'    assert probeFinish() == {len(commands)}', '    gl.close()', 'end',
               'func main(...)'])
    if profile(flags) == '4.6':
        for i, command in enumerate(('BlendEquationi', 'ProgramUniform1i', 'BindImageTexture',
                                     'DispatchCompute', 'BufferStorage', 'CreateBuffers', 'SpecializeShader')):
            xl.extend([f'    probeSet({i}, 0)',
                       f'    auto gl{i} = glad.loadGLNative(probeLoader())',
                       f'    assert gl{i}.hasVersion(3, 3) and not gl{i}.hasVersion(4, {i})',
                       f'    assert gl{i}.hasCommand("glClear") and not gl{i}.hasCommand("gl{command}")',
                       f'    bool unavailable{i} = false', '    try', f'        gl{i}.glCreateBuffers(0, null)'
                       if i < 6 else f'        gl{i}.glSpecializeShader(0, null, 0, null, null)',
                       '    catch RuntimeError error', f'        unavailable{i} = true', '    end',
                       f'    assert unavailable{i}', f'    gl{i}.close()'])
        xl.extend(['    probeSet(7, 1)', '    bool missing = false', '    try',
                   '        glad.loadGLNative(probeLoader())', '    catch RuntimeError error',
                   '        missing = true', '    end', '    assert missing'])
    if extensions:
        if len(extensions) == 619:
            feature_checks = [
                '    auto configured = glad.configuredExtensions()',
                '    auto reported = extra.extensions()',
                f'    assert configured.length == {len(extensions)} and configured.length == reported.length',
                '    int extensionIndex = 0',
                '    for feature in reported',
                '        assert configured[extensionIndex] == feature',
                '        assert extra.loadedExtension(feature) and extra.hasExtension(feature)',
                '        extensionIndex += 1',
                '    end',
            ]
        else:
            # The older 13-extension package does not expose enumeration.
            feature_checks = [f'    assert extra.loadedExtension("GL_{e}") and extra.hasExtension("GL_{e}")'
                              for e in extensions]
        xl.extend(['    probeSet(0, 0)', '    auto plain = glad.loadGLNative(probeLoader())',
                   '    assert not plain.loadedExtension("GL_KHR_debug")',
                   '    assert not plain.hasCommand("glMaxShaderCompilerThreadsKHR")',
                   '    bool refused = false', '    try', '        plain.glMaxShaderCompilerThreadsKHR(0)',
                   '    catch RuntimeError error', '        refused = true', '    end',
                   '    assert refused', '    plain.close()', '    probeSet(0, 2)',
                   '    auto extra = glad.loadGLNative(probeLoader())',
                   '    assert not extra.hasVersion(4, 3) and extra.hasCommand("glDispatchCompute")',
                   '    assert extra.hasCommand("glCreateBuffers") and extra.hasCommand("glDebugMessageInsert")',
                   '    assert extra.hasCommand("glGetTextureHandleARB")',
                   '    assert extra.hasCommand("glSpecializeShaderARB") and not extra.hasCommand("glSpecializeShader")',
                   *feature_checks,
                   '    extra.close()', '    probeSet(0, 3)',
                   '    auto partial = glad.loadGLUserPtr(probeUserLoader(), probeAddress(15))',
                   '    assert partial.loadedExtension("GL_ARB_direct_state_access")',
                   '    assert not partial.hasCommand("glGetTextureHandleARB")',
                   '    assert not partial.hasCommand("glCreateBuffers")',
                   '    refused = false', '    try', '        partial.glCreateBuffers(0, null)',
                   '    catch RuntimeError error', '        refused = true', '    end',
                   '    assert refused', '    partial.close()'])
    if any(item.name == 'Begin' for item in commands):
        xl.extend(['    probeSet(7, 0)', '    auto restricted = glad.loadGLNative(probeLoader())',
                   '    assert not restricted.hasCommand("glBegin") and restricted.hasCommand("glClear")',
                   '    bool blocked = false', '    try', '        restricted.glBegin(glad.GL_QUADS)',
                   '    catch RuntimeError error', '        blocked = true', '    end',
                   '    assert blocked', '    restricted.close()'])
    xl.extend([f'    probeSet({len(flags) - 12}, {2 if extensions else 0})', '    verify(glad.loadGLNative(probeLoader()))',
               '    verify(glad.loadGLUserPtr(probeUserLoader(), probeAddress(15)))',
               '    print("GLAD dispatch ABI ok")', 'end'])
    return '\n'.join(c) + '\n', '\n'.join(xl) + '\n'


def check(cli, package, timeout):
    windows = os.name == 'nt'
    library = 'glad_probe.dll' if windows else 'libglad_probe.so'
    header = package / 'include/glad/gl.h'
    text = header.read_text(encoding='utf-8')
    commands, flags, constants = parse(text)
    extensions = extension_flags(text)
    config = json.loads((package / 'xlang.package.json').read_text(encoding='utf-8'))['native']['glad']
    kind = 'compatibility' if any(cmd.name == 'Begin' for cmd in commands) else 'core'
    if config['api'] != f'gl:{kind}={profile(flags)}':
        raise ValueError('GLAD profile disagrees with the staged manifest')
    if config['extensions'] != ['GL_' + flag for flag in extensions]:
        raise ValueError('GLAD extension flags do not match the staged manifest')
    c, xl = fixture(commands, flags, constants, extensions)
    defines = ['-DXL_GLAD_ALL'] if len(extensions) == 619 else []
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
        if defines:
            selective = work / 'selective.xl'
            selective.write_text(
                'import glad\nfunc selected(glad.GL gl)\n'
                '    gl.glDrawMeshTasksNV(0, 1)\n'
                '    gl.glTbufferMask3DFX(1)\n'
                '    gl.glBeginPerfMonitorAMD(0)\nend\nfunc main(...)\nend\n', encoding='utf-8')
            run([cli, 'check', selective, '-DXL_GLAD_NV_mesh_shader', '-DXL_GLAD_3DFX_tbuffer',
                 '-DXL_GLAD_AMD_performance_monitor'], env, cli.parent, timeout=timeout)
        run([cli, 'check', program, *defines], env, cli.parent, timeout=timeout)
        check_output([cli, 'run', program, *defines], env, cli.parent, 'GLAD dispatch ABI ok', timeout)
        deploy = work / 'standalone'
        shutil.copytree(native, deploy)
        exe = deploy / ('probe.exe' if windows else 'probe')
        run([cli, 'build', program, *defines, '-o', exe], env, cli.parent, timeout=timeout)
        env.pop('XLANG_PACKAGE_PATH')
        env['PATH' if windows else 'LD_LIBRARY_PATH'] = str(deploy)
        check_output([exe], env, deploy, 'GLAD dispatch ABI ok', timeout)
    if any(sha256(p) != h for p, h in hashes.items()):
        raise RuntimeError('GLAD candidate changed during the test')
    return {'commands': len(commands), 'argument_slots': sum(len(cmd.args) for cmd in commands),
            'constants': len(constants), 'version_fields': len(flags),
            'api': config['api'], 'extensions': config['extensions'],
            'loaders': ['GLADloadfunc', 'GLADuserptrloadfunc'],
            'fixture': 'typed test entry points, no real driver',
            'tested_versions': [profile(flags[:n]) for n in range(12, len(flags) + 1)],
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
