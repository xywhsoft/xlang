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
    return 'point' if '*' in native else SCALARS[native]


@dataclass(frozen=True)
class Command:
    name: str
    result: str
    args: tuple
    pfn: str
    since: str = ''
    extensions: tuple = ()


def extension_flags(header):
    table = header.split('typedef struct GladGLContext {', 1)[1].split('} GladGLContext;', 1)[0]
    return re.findall(r'^    int ((?:ARB|KHR|EXT)_\w+);$', table, re.M)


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
    constants = re.findall(r'^#define (GL_\w+) (0x[\dA-Fa-f]+|\d+)$', header, re.M)
    counts = (len(commands), len(flags), len(dict(constants)))
    if types or counts not in ((344, 12, 830), (657, 19, 1386), (676, 19, 1408)):
        raise ValueError(f'Unsupported GLAD core MX input: {counts}')
    return commands, flags, constants


def read_sdk(include, source):
    record = json.loads(BASELINE.read_text(encoding='utf-8'))['generatedInputs']['GLAD']
    paths = [include / 'glad/gl.h', include / 'KHR/khrplatform.h', source]
    hashes = {path.name: hashlib.sha256(path.read_bytes()).hexdigest() for path in paths}
    if hashes not in (record['files'], CORE_46):
        lf = {p.name: hashlib.sha256(p.read_bytes().replace(b'\r\n', b'\n')).hexdigest() for p in paths}
        if lf != EXTENDED_46_LF:
            raise ValueError(f'Unexpected GLAD 2.0.8 generated input: {hashes}')
    header = paths[0].read_text(encoding='utf-8')
    commands, flags, constants = parse(header)
    extensions = extension_flags(header)
    # A promoted command may appear in both core and extension loaders.
    # Some extensions only define constants and do not have a loader.
    loaders = re.findall(r'^static void glad_gl_load_GL_(\w+)\([^\n]+\n(.*?)^}',
                         source.read_text(encoding='utf-8'), re.M | re.S)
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


def command_available(cmd):
    sources = ([cmd.since] if cmd.since else []) + list(cmd.extensions)
    condition = ' || '.join(f'gl->{source}' for source in sources)
    return f'({condition}) && gl->{cmd.name}'


def profile(flags):
    return '.'.join(flags[-1].split('_')[1:])


def generate(sdk, template):
    commands, flags, constants, extensions = sdk
    version = profile(flags)
    c = [f'/* Generated from glad/gl.h, OpenGL {version} core MX. */',
         '_Static_assert(sizeof(GLintptr) == sizeof(intptr_t), "GLintptr");',
         '_Static_assert(sizeof(GLsizeiptr) == sizeof(ptrdiff_t), "GLsizeiptr");',
         '_Static_assert(sizeof(GLuint64) == 8, "GLuint64");',
         'static const char *missing_command(const GladGLContext *gl)', '{']
    c.extend(f'    if (gl->{cmd.since} && !gl->{cmd.name}) return "gl{cmd.name}";' for cmd in commands if cmd.since)
    c.extend(['    return NULL;', '}', '', 'XL_EXPORT int xl_gl_feature(void *table, int version)', '{',
              '    const GladGLContext *gl = table;', '    switch (version) {'])
    for flag in flags:
        _, major, minor = flag.split('_')
        c.append(f'    case {int(major) * 10000 + int(minor)}: return gl->{flag};')
    c.extend(['    default: return 0;', '    }', '}', ''])
    c.extend(['XL_EXPORT int xl_gl_loaded_extension(void *table, const char *name)', '{',
              '    const GladGLContext *gl = table;', '    (void)gl;', '    (void)name;'])
    c.extend(f'    if (!strcmp(name, "GL_{flag}")) return gl->{flag};' for flag in extensions)
    c.extend(['    return 0;', '}', ''])
    c.extend(['XL_EXPORT int xl_gl_has_command(const GladGLContext *gl, const char *name)', '{'])
    c.extend(f'    if (!strcmp(name, "gl{cmd.name}")) return {command_available(cmd)};'
             for cmd in commands)
    c.extend(['    return 0;', '}', ''])
    major, minor = version.split('.')
    xl = [f'// Generated from GLAD 2.0.8 gl:core={version} --mx.',
          f'export const int GLAD_CORE_VERSION = {major}000{minor}']
    xl.extend(f'export typedef {name} = {kind}' for name, kind in SCALARS.items()
              if kind and (name != 'GLDEBUGPROC' or version == '4.6')
              and (name != 'GLuint64EXT' or extensions))
    xl.append('')
    for name, value in constants:
        number = int(value, 0)
        kind = 'uint64' if number > 2**32 - 1 else 'c_uint'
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
        if cmd.extensions or int(major) >= 4:
            if cmd.extensions:
                checked = f'self.requireCommand("gl{cmd.name}")'
            else:
                checked = f'self.requireVersion({major}000{minor}, "gl{cmd.name} requires OpenGL {major}.{minor}")'
            fallback = 'return 0;' if ret else 'return;'
            c.append(f'    if (!((GladGLContext *)table)->{cmd.name}) {fallback}')
        c.extend([f'    {prefix}{cast}((GladGLContext *)table)->{cmd.name}({", ".join(arguments)});',
                  '}', ''])
        suffix = f' as {ret}' if ret else ''
        xl_params = ', '.join(['point table', *xl_args])
        xl.append(f'extern "xl_gl_call_{cmd.name}" @no_raise func _gl{cmd.name}({xl_params}){suffix}')
        actuals = ', '.join([checked, *names])
        methods.extend([f'    func gl{cmd.name}({", ".join(xl_args)}){suffix}',
                        f'        {prefix}_gl{cmd.name}({actuals})', '    end', ''])
    if template.count(MARKER) != 1:
        raise ValueError('Missing or ambiguous GLAD method insertion point')
    return ('\n'.join(c), '\n'.join(xl) + '\n', template.replace(MARKER, '\n'.join(methods).rstrip()))
