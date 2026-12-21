"""Derive the per-context xlang API from GLAD's reproducible MX output."""

from dataclasses import dataclass, replace
import hashlib
import json
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
BASELINE = ROOT / 'dev/release-materials/provenance/desktop-extlibs-upstream-20261203.json'
# Same GLAD registry as the delivery, generated with --api=gl:core=4.6
# --extensions="" c --mx. Match complete profiles, never mix header/source.
CORE_46 = {
    'gl.h': '8b5345bbe642a2f7b8cabe42bb94c23bd8577672d68076e8b6b555c0a89371ad',
    'gl.c': 'd1fd3f1ad4567c39b198c8e2773e8286221a2682e3505746ba0f70dc29f4f973',
    'khrplatform.h': '7b1e01aaa7ad8f6fc34b5c7bdf79ebf5189bb09e2c4d2e79fc5d350623d11e83',
}
# gl:core=4.6 with the extension list in the package README. The
# reproducible generator writes platform newlines to gl.h and gl.c.
EXTENDED_46_LF = {
    'gl.h': 'aa5399fdf6ca2f1ea432dc001e06a0028bbfc556d8656d4e6b01340f4c3d3091',
    'gl.c': '8897b6965375e89089525d0e3eb4b243c50856792f029e01a5ddba7b34c2d208',
    'khrplatform.h': CORE_46['khrplatform.h'],
}
# Omitting --extensions selects all 619 desktop GL extensions in 2.0.8.
ALL_46_LF = {
    'gl.h': 'd3076a3f23d91ad8a2f3b42056814cba93b94d3b2c3f743aaa9c593ce9ef40f8',
    'gl.c': '7c165cb014d1bc16056fd6ad54801071e74204a70869509fc6a0e4d4e812650c',
    'khrplatform.h': CORE_46['khrplatform.h'],
}
# Generated with --api=gl:compatibility=4.6, all extensions, --reproducible c --mx.
COMPAT_46_LF = {
    'gl.h': '13def02cf34d539cc386e64af5b6f826d5870d9a37296d96fd2f3ce785a8f34a',
    'gl.c': 'c58199d4a2ba5b7f5ba34287fab28be3552da6b4be1927126688c70f5d9fdbc1',
    'khrplatform.h': CORE_46['khrplatform.h'],
}
# The small 4.6 profile remains source-compatible without extra defines.
DEFAULT_EXTENSIONS = frozenset("""
    ARB_bindless_texture ARB_buffer_storage ARB_compute_shader ARB_direct_state_access
    ARB_gl_spirv ARB_multi_draw_indirect ARB_parallel_shader_compile
    ARB_shader_storage_buffer_object ARB_texture_filter_anisotropic ARB_texture_storage
    EXT_texture_filter_anisotropic KHR_debug KHR_parallel_shader_compile
""".split())
ALL_EXTENSION_TYPES = {
    'GLfixed': 'c_int', 'GLhandleARB': 'c_uint', 'GLintptrARB': 'c_intptr',
    'GLsizeiptrARB': 'c_ssize', 'GLeglClientBufferEXT': 'point', 'GLclampf': 'c_float',
    'GLhalfNV': 'c_ushort', 'GLDEBUGPROCAMD': 'point', 'GLDEBUGPROCARB': 'point',
    'GLclampd': 'c_double', 'GLeglImageOES': 'point', 'GLVULKANPROCNV': 'point',
    'GLint64EXT': 'int64', 'GLvdpauSurfaceNV': 'c_intptr',
}
SCALARS = {
    'void': '', 'GLboolean': 'c_uchar', 'GLbyte': 'c_schar', 'GLubyte': 'c_uchar',
    'GLshort': 'c_short', 'GLushort': 'c_ushort', 'GLchar': 'c_char',
    'GLint': 'c_int', 'GLsizei': 'c_int', 'GLuint': 'c_uint', 'GLbitfield': 'c_uint',
    'GLenum': 'c_uint', 'GLfloat': 'c_float', 'GLdouble': 'c_double',
    'GLintptr': 'c_intptr', 'GLsizeiptr': 'c_ssize', 'GLint64': 'int64',
    'GLuint64': 'uint64', 'GLuint64EXT': 'uint64', 'GLsync': 'point', 'GLDEBUGPROC': 'point',
}
MARKER = '    // Generated GLAD MX methods'


def xl_type(native):
    if '*' in native:
        return 'point'
    return SCALARS[native] if native in SCALARS else ALL_EXTENSION_TYPES[native]


@dataclass(frozen=True)
class Command:
    name: str
    result: str
    args: tuple
    pfn: str
    since: str = ''
    extensions: tuple = ()
    compatibility_only: bool = False


def extension_flags(header):
    table = header.split('typedef struct GladGLContext {', 1)[1].split('} GladGLContext;', 1)[0]
    # GL_3DFX_* starts with a digit after stripping GL_. GLAD prepends
    # an underscore to these names for the corresponding C members.
    return [name.removeprefix('_') for name in re.findall(r'^    int (\w+);$', table, re.M)
            if not name.startswith('VERSION_')]


def flag_member(name):
    return '_' + name if name[0].isdigit() else name


def parse(header):
    types = {}
    for result, pfn, params in re.findall(
            r'^typedef (.+?) \(GLAD_API_PTR \*(PFNGL\w+PROC)\)\((.+)\);$', header, re.M):
        args = []
        if params != 'void':
            for param in params.split(', '):
                match = re.fullmatch(r'(.+?) (\w+)', param)
                if not match:
                    raise ValueError(f'Unsupported parameter in {pfn}: {param}')
                args.append(match.groups())
        types[pfn] = (result, tuple(args))
    table = header.split('typedef struct GladGLContext {', 1)[1].split('} GladGLContext;', 1)[0]
    commands = []
    for pfn, name in re.findall(r'^    (PFNGL\w+PROC) (\w+);$', table, re.M):
        if pfn != f'PFNGL{name.upper()}PROC':
            raise ValueError(f'Mismatched GLAD field {pfn} {name}')
        result, args = types.pop(pfn)
        commands.append(Command(name, result, args, pfn))
    flags = re.findall(r'^    int (VERSION_\d+_\d+);$', table, re.M)
    constants = re.findall(r'^#define (GL_\w+) (0x[\dA-Fa-f]+|-?\d+)$', header, re.M)
    counts = (len(commands), len(flags), len(dict(constants)))
    if types or counts not in ((344, 12, 830), (657, 19, 1386), (676, 19, 1408), (2533, 19, 5138),
                                (2975, 19, 5636)):
        raise ValueError(f'Unsupported GLAD desktop MX input: {counts}')
    return commands, flags, constants


def read_sdk(include, source, core_reference=None):
    record = json.loads(BASELINE.read_text(encoding='utf-8'))['generatedInputs']['GLAD']
    paths = [include / 'glad/gl.h', include / 'KHR/khrplatform.h', source]
    hashes = {path.name: hashlib.sha256(path.read_bytes()).hexdigest() for path in paths}
    if hashes not in (record['files'], CORE_46):
        lf = {p.name: hashlib.sha256(p.read_bytes().replace(b'\r\n', b'\n')).hexdigest() for p in paths}
        if lf not in (EXTENDED_46_LF, ALL_46_LF, COMPAT_46_LF):
            raise ValueError(f'Unexpected GLAD 2.0.8 generated input: {hashes}')
    header = paths[0].read_text(encoding='utf-8')
    commands, flags, constants = parse(header)
    # Some drivers resolve deprecated entries even for a core context. Derive
    # the exact difference from the separately pinned full core registry.
    if any(cmd.name == 'Begin' for cmd in commands):
        if not core_reference:
            raise ValueError('Compatibility MX requires --glad-core-reference <4.6 core all-extensions gl.h>')
        data = core_reference.read_bytes().replace(b'\r\n', b'\n')
        if hashlib.sha256(data).hexdigest() != ALL_46_LF['gl.h']:
            raise ValueError('Unexpected GLAD core reference header')
        core, core_flags, core_constants = parse(data.decode('utf-8'))
        if (not set(core) <= set(commands) or core_flags != flags or
                not set(core_constants) <= set(constants)):
            raise ValueError('GLAD compatibility SDK disagrees with core API')
        names = {cmd.name for cmd in core}
        commands = [replace(cmd, compatibility_only=cmd.name not in names) for cmd in commands]
    elif core_reference:
        raise ValueError('--glad-core-reference only applies to GLAD compatibility')
    extensions = extension_flags(header)
    text = source.read_text(encoding='utf-8')
    assignments = re.findall(r'context->(\w+) = glad_gl_has_extension\([^\n]+, "GL_(\w+)"\);', text)
    if assignments != [(flag_member(name), name) for name in extensions]:
        raise ValueError('GLAD extension flags disagree with driver lookups')
    # A promoted command may appear in both core and extension loaders.
    # Some extensions only define constants and do not have a loader.
    loaders = re.findall(r'^static void glad_gl_load_GL_(\w+)\([^\n]+\n(.*?)^}',
                         text, re.M | re.S)
    since, providers = {}, {}
    for flag, block in loaders:
        if flag not in flags and flag not in extensions:
            raise ValueError(f'Unknown GLAD loader: {flag}')
        for name in re.findall(r'^    context->(\w+) = ', block, re.M):
            if flag in flags:
                since.setdefault(name, flag)
            else:
                providers.setdefault(name, []).append(flag)
    if ([name for name, _ in loaders if name in flags] != flags or
            since.keys() | providers.keys() != {cmd.name for cmd in commands}):
        raise ValueError('GLAD loaders disagree with the dispatch table')
    commands = [replace(cmd, since=since.get(cmd.name, ''), extensions=tuple(providers.get(cmd.name, ())))
                for cmd in commands]
    return commands, flags, constants, extensions


def command_sources(cmd):
    return ([cmd.since] if cmd.since else []) + list(cmd.extensions)


def command_defines(cmd):
    if cmd.since or not DEFAULT_EXTENSIONS.isdisjoint(cmd.extensions):
        return []
    return ['XL_GLAD_' + name for name in cmd.extensions]


def command_available(cmd):
    sources = command_sources(cmd)
    condition = ' || '.join(f'gl->{flag_member(source)}' for source in sources)
    return f'({condition}) && gl->{cmd.name}'


def profile(flags):
    return '.'.join(flags[-1].split('_')[1:])


def generate(sdk, template):
    commands, flags, constants, extensions = sdk
    version = profile(flags)
    legacy = [cmd for cmd in commands if cmd.compatibility_only]
    kind = 'compatibility' if legacy else 'core'
    c = [f'/* Generated from glad/gl.h, OpenGL {version} {kind} MX. */',
         f'#define XL_GL_COMPATIBILITY {int(bool(legacy))}',
         '_Static_assert(sizeof(GLintptr) == sizeof(intptr_t), "GLintptr");',
         '_Static_assert(sizeof(GLsizeiptr) == sizeof(ptrdiff_t), "GLsizeiptr");',
         '_Static_assert(sizeof(GLuint64) == 8, "GLuint64");',
         'static int filter_profile(GladGLContext *gl)', '{']
    if legacy:
        c.extend(['    GLint mask = 0;',
                  '    if (gl->GetIntegerv) gl->GetIntegerv(GL_CONTEXT_PROFILE_MASK, &mask);',
                  '    if (mask & GL_CONTEXT_COMPATIBILITY_PROFILE_BIT) return 1;'])
        c.extend(f'    gl->{cmd.name} = NULL;' for cmd in legacy)
    else:
        c.append('    (void)gl;')
    c.extend(['    return 0;', '}', '',
              'static const char *missing_command(const GladGLContext *gl, int compatibility)', '{'])
    if not legacy:
        c.append('    (void)compatibility;')
    for cmd in commands:
        if cmd.since:
            gate = 'compatibility && ' if cmd.compatibility_only else ''
            c.append(f'    if ({gate}gl->{cmd.since} && !gl->{cmd.name}) return "gl{cmd.name}";')
    c.extend(['    return NULL;', '}', '', 'XL_EXPORT int xl_gl_feature(void *table, int version)', '{',
              '    const GladGLContext *gl = table;', '    switch (version) {'])
    for flag in flags:
        _, major, minor = flag.split('_')
        c.append(f'    case {int(major) * 10000 + int(minor)}: return gl->{flag};')
    c.extend(['    default: return 0;', '    }', '}', ''])
    # Keep the public lookup keyed by name across profiles. A positional
    # index compiled into an AOT caller would change with the extension set.
    if extensions != sorted(set(extensions)) or [cmd.name for cmd in commands] != sorted({cmd.name for cmd in commands}):
        raise ValueError('Expected sorted and unique GLAD fields')
    c.append('static const char *const profile_extensions[] = {')
    c.extend(f'    "GL_{name}",' for name in extensions)
    c.extend(['    NULL', '};', 'XL_EXPORT int xl_gl_configured_count(void)', '{',
              f'    return {len(extensions)};', '}',
              'XL_EXPORT const char *xl_gl_configured_name(int index)', '{',
              '    return index >= 0 && index < xl_gl_configured_count() ? profile_extensions[index] : "";',
              '}', 'XL_EXPORT int xl_gl_loaded_extension(void *table, const char *name)', '{',
              '    const GladGLContext *gl = table;', '    (void)gl;',
              '    switch (lookup_gl_name(name, profile_extensions, xl_gl_configured_count())) {'])
    c.extend(f'    case {i}: return gl->{flag_member(flag)};' for i, flag in enumerate(extensions))
    c.extend(['    default: return 0;', '    }', '}', ''])
    c.append('static const char *const profile_commands[] = {')
    c.extend(f'    "gl{cmd.name}",' for cmd in commands)
    c.extend(['};', 'XL_EXPORT int xl_gl_command_count(void)', '{',
              f'    return {len(commands)};', '}',
              'XL_EXPORT const char *xl_gl_command_name(int index)', '{',
              '    return index >= 0 && index < xl_gl_command_count() ? profile_commands[index] : "";',
              '}', 'static int command_index(const char *name)', '{',
              '    return lookup_gl_name(name, profile_commands, xl_gl_command_count());', '}',
              'static const struct { const char *sources, *defines; } command_info[] = {'])
    for cmd in commands:
        sources = ' '.join('GL_' + name for name in command_sources(cmd))
        defines = ' '.join(command_defines(cmd))
        c.append(f'    {{"{sources}", "{defines}"}},')
    c.extend(['};', 'XL_EXPORT const char *xl_gl_command_sources(const char *name)', '{',
              '    int i = command_index(name);',
              '    return i >= 0 ? command_info[i].sources : "";', '}',
              'XL_EXPORT const char *xl_gl_command_defines(const char *name)', '{',
              '    int i = command_index(name);',
              '    return i >= 0 ? command_info[i].defines : "";', '}',
              'XL_EXPORT int xl_gl_has_command(const GladGLContext *gl, const char *name)', '{',
              '    switch (command_index(name)) {'])
    c.extend(f'    case {i}: return {command_available(cmd)};' for i, cmd in enumerate(commands))
    c.extend(['    default: return 0;', '    }', '}', ''])
    major, minor = version.split('.')
    xl = [f'// Generated from GLAD 2.0.8 gl:{kind}={version} --mx.',
          f'export const bool GLAD_COMPATIBILITY = {str(bool(legacy)).lower()}',
          f'export const int GLAD_CORE_VERSION = {major}000{minor}']
    if len(extensions) == 619:
        c.extend(['_Static_assert(sizeof(GLhandleARB) == 4, "GLhandleARB requires non-Apple GL");',
                  '_Static_assert(sizeof(GLhalfNV) == 2, "GLhalfNV");',
                  '_Static_assert(sizeof(GLint64EXT) == 8, "GLint64EXT");',
                  '_Static_assert(sizeof(GLvdpauSurfaceNV) == sizeof(intptr_t), "GLvdpauSurfaceNV");'])
        xl.extend(f'export typedef {name} = {kind}' for name, kind in ALL_EXTENSION_TYPES.items())
    xl.extend(f'export typedef {name} = {kind}' for name, kind in SCALARS.items()
              if kind and (name != 'GLDEBUGPROC' or version == '4.6')
              and (name != 'GLuint64EXT' or extensions))
    xl.append('')
    for name, value in constants:
        number = int(value, 0)
        kind = 'uint64' if number > 2**32 - 1 else 'c_uint'
        if number < 0:
            kind = 'c_int'
        if name in ('GL_TRUE', 'GL_FALSE'):
            kind = 'c_uchar'
        xl.append(f'export const {kind} {name} = {number}')
    xl.append('')
    methods = []
    for cmd in commands:
        # Preserve every indirection and qualifier at the native GL call.
        # The xlang boundary uses opaque addresses for the raw pointer slots.
        ret = xl_type(cmd.result)
        c_ret = 'void *' if ret == 'point' else cmd.result
        c_args, arguments, xl_args, names = [], [], [], []
        for native, name in cmd.args:
            kind = xl_type(native)
            param = 'arg_' + name
            xl_args.append(f'{kind} {param}')
            names.append(param)
            if kind == 'point':
                c_args.append(f'void *{param}')
                arguments.append(f'({native}){param}')
            else:
                c_args.append(f'{native} {param}')
                arguments.append(param)
        prefix = 'return ' if ret else ''
        cast = '(void *)' if ret == 'point' else ''
        params = ', '.join(['void *table', *c_args])
        _, major, minor = (cmd.since or 'VERSION_0_0').split('_')
        checked = 'self.checked()'
        c.extend([f'XL_EXPORT {c_ret} xl_gl_call_{cmd.name}({params})', '{'])
        if cmd.compatibility_only or cmd.extensions or int(major) >= 4:
            if cmd.compatibility_only or cmd.extensions:
                checked = f'self.requireCommand("gl{cmd.name}")'
            else:
                checked = f'self.requireVersion({major}000{minor}, "gl{cmd.name} requires OpenGL {major}.{minor}")'
            fallback = 'return 0;' if ret else 'return;'
            c.append(f'    if (!((GladGLContext *)table)->{cmd.name}) {fallback}')
        c.extend([f'    {prefix}{cast}((GladGLContext *)table)->{cmd.name}({", ".join(arguments)});',
                  '}', ''])
        suffix = f' as {ret}' if ret else ''
        xl_params = ', '.join(['point table', *xl_args])
        # Only the xlang declarations are conditional. All native dispatch
        # slots and driver capability queries stay present in the MX table.
        optional = command_defines(cmd)
        if optional:
            gate = '#if defined(XL_GLAD_ALL)' + ''.join(f' or defined({name})' for name in optional)
            xl.append(gate)
            methods.append(gate)
        xl.append(f'extern "xl_gl_call_{cmd.name}" @no_raise func _gl{cmd.name}({xl_params}){suffix}')
        actuals = ', '.join([checked, *names])
        methods.extend([f'    func gl{cmd.name}({", ".join(xl_args)}){suffix}',
                        f'        {prefix}_gl{cmd.name}({actuals})', '    end', ''])
        if optional:
            xl.append('#end')
            methods.append('#end')
    if template.count(MARKER) != 1:
        raise ValueError('Missing or ambiguous GLAD method insertion point')
    return ('\n'.join(c), '\n'.join(xl) + '\n', template.replace(MARKER, '\n'.join(methods).rstrip()))
