"""Derive the per-context xlang API from GLAD's reproducible MX output."""

from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
BASELINE = ROOT / 'dev/release-materials/provenance/desktop-extlibs-upstream-20261203.json'
SCALARS = {
    'void': '', 'GLboolean': 'c_uchar', 'GLbyte': 'c_schar', 'GLubyte': 'c_uchar',
    'GLshort': 'c_short', 'GLushort': 'c_ushort', 'GLchar': 'c_char',
    'GLint': 'c_int', 'GLsizei': 'c_int', 'GLuint': 'c_uint', 'GLbitfield': 'c_uint',
    'GLenum': 'c_uint', 'GLfloat': 'c_float', 'GLdouble': 'c_double',
    'GLintptr': 'c_intptr', 'GLsizeiptr': 'c_ssize', 'GLint64': 'int64',
    'GLuint64': 'uint64', 'GLsync': 'point',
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
    if types or len(commands) != 344 or len(flags) != 12 or len(dict(constants)) != 830:
        raise ValueError('Incomplete GLAD OpenGL 3.3 core MX input')
    return commands, flags, constants


def read_sdk(include, source):
    record = json.loads(BASELINE.read_text(encoding='utf-8'))['generatedInputs']['GLAD']
    for path in [include / 'glad/gl.h', include / 'KHR/khrplatform.h', source]:
        if hashlib.sha256(path.read_bytes()).hexdigest() != record['files'].get(path.name):
            raise ValueError(f'Unexpected GLAD 2.0.8 generated input: {path}')
    return parse((include / 'glad/gl.h').read_text(encoding='utf-8'))


def generate(sdk, template):
    commands, flags, constants = sdk
    c = ['/* Generated from glad/gl.h, OpenGL 3.3 core MX. */',
         '_Static_assert(sizeof(GLintptr) == sizeof(intptr_t), "GLintptr");',
         '_Static_assert(sizeof(GLsizeiptr) == sizeof(ptrdiff_t), "GLsizeiptr");',
         '_Static_assert(sizeof(GLuint64) == 8, "GLuint64");',
         'static const char *missing_command(const GladGLContext *gl)', '{']
    c.extend(f'    if (!gl->{cmd.name}) return "gl{cmd.name}";' for cmd in commands)
    c.extend(['    return NULL;', '}', '', 'XL_EXPORT int xl_gl_feature(void *table, int version)', '{',
              '    const GladGLContext *gl = table;', '    switch (version) {'])
    for flag in flags:
        _, major, minor = flag.split('_')
        c.append(f'    case {int(major) * 10000 + int(minor)}: return gl->{flag};')
    c.extend(['    default: return 0;', '    }', '}', ''])
    xl = ['// Generated from GLAD 2.0.8 gl:core=3.3 --mx.']
    xl.extend(f'export typedef {name} = {kind}' for name, kind in SCALARS.items() if kind)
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
        c.extend([f'XL_EXPORT {c_ret} xl_gl_call_{cmd.name}({params})', '{',
                  f'    {prefix}{cast}((GladGLContext *)table)->{cmd.name}({", ".join(arguments)});',
                  '}', ''])
        suffix = f' as {ret}' if ret else ''
        xl_params = ', '.join(['point table', *xl_args])
        xl.append(f'extern "xl_gl_call_{cmd.name}" @no_raise func _gl{cmd.name}({xl_params}){suffix}')
        actuals = ', '.join(['self.checked()', *names])
        methods.extend([f'    func gl{cmd.name}({", ".join(xl_args)}){suffix}',
                        f'        {prefix}_gl{cmd.name}({actuals})', '    end', ''])
    if template.count(MARKER) != 1:
        raise ValueError('Missing or ambiguous GLAD method insertion point')
    return ('\n'.join(c), '\n'.join(xl) + '\n', template.replace(MARKER, '\n'.join(methods).rstrip()))
