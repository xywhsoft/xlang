"""Generate typed xlang declarations from the pinned Dear Bindings C ABI."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import re

LOCK = (Path(__file__).resolve().parents[1] /
        'dev/release-materials/provenance/desktop-extlibs-upstream-20261203.json')
SOURCES = ('dcimgui.cpp', 'imgui.cpp', 'imgui_draw.cpp', 'imgui_widgets.cpp', 'imgui_tables.cpp', 'imgui_demo.cpp')
HEADERS = ('imgui.h', 'imconfig.h', 'imgui_internal.h', 'imstb_rectpack.h', 'imstb_textedit.h', 'imstb_truetype.h')
IMGUI_DIGEST = '225cff60b2fcce9510e83fd2cc4a8ee6e25d55843393d53c11ba1ce5906eb8ca'
ABI = 'imgui_binding_abi.h'
BY_VALUE = {'ImVec2', 'ImVec4', 'ImColor', 'ImTextureRef'}
PRIMITIVES = {
    'bool': 'bool', 'char': 'c_char', 'signed char': 'c_schar', 'unsigned char': 'c_uchar',
    'signed short': 'c_short', 'unsigned short': 'c_ushort', 'int': 'c_int', 'signed int': 'c_int',
    'unsigned int': 'c_uint', 'signed long long': 'c_longlong', 'unsigned long long': 'c_ulonglong',
    'float': 'c_float', 'double': 'c_double', 'size_t': 'c_size', 'void*': 'point', 'void': '',
}
ENUMS = ('ImTextureStatus', 'ImTextureFormat', 'ImGuiSelectionRequestType')
NONNULL = {'ImGui_GetIO', 'ImGui_GetPlatformIO', 'ImGui_GetStyle'}
CALLBACK = re.compile(r'\(\*(\w+)\)')
MACROS = {
    'IMGUI_VERSION_NUM': 19250, 'DEAR_BINDINGS_VERSION_NUMBER': 29,
    'IM_UNICODE_CODEPOINT_INVALID': 0xFFFD, 'IM_UNICODE_CODEPOINT_MAX': 0xFFFF,
    'IM_COL32_R_SHIFT': 0, 'IM_COL32_G_SHIFT': 8, 'IM_COL32_B_SHIFT': 16, 'IM_COL32_A_SHIFT': 24,
    'IM_COL32_A_MASK': 0xFF000000, 'IM_COL32_WHITE': 0xFFFFFFFF, 'IM_COL32_BLACK': 0xFF000000,
    'IM_COL32_BLACK_TRANS': 0, 'IM_DRAWLIST_TEX_LINES_WIDTH_MAX': 32, 'ImFontAtlasRectId_Invalid': -1,
    'ImTextureID_Invalid': 0,
}


DESKTOP_FILES = {
    'imgui_impl_glfw.cpp': '55ca44134b8e917e21eddd3326ca45131b26e7c5cacedd3da58c0e75a97fc7e8',
    'imgui_impl_glfw.h': '188b64887c7bd933b821b5d2082c1dfbdb1e2797a8521be033ff8f23c6a747ac',
    'imgui_impl_opengl3.cpp': '50f73906f253bd2c4f1bfbd57e6e6b8be5207b82aac67be237e382f93f7e2ba8',
    'imgui_impl_opengl3.h': 'd70bf0cfe8254b06574ec20ae2353bd7517c2650a366248f73b71b1c1a5f925f',
    'imgui_impl_opengl3_loader.h': '450794ebfe16264d6e9026f7be923fe460f3c4e668b6ce7e0f70c5eda46358b8',
}


def desktop_sources(root: Path, glfw: Path, runtime: Path, windows: bool):
    dependencies = {root / 'backends' / name: digest for name, digest in DESKTOP_FILES.items()}
    if windows:
        expected = ('glfw3.dll', '534ab15c88593f5846f819a6cf9b32b3592477bf40ca207188efe08a90c5b270',
                    '95ecc16e4875bca18cff863232d5dbb623f3457b05f07efd26fe8bc8a06345b6',
                    'd301085c2a998345c0f80127d8e67d4394f1c7b12ca9c2cf3b73b7fa15c804ae')
    else:
        expected = ('libglfw.so.3', 'a31afcf6e9e56275a60b411f66c77fb6ee19d3272e35727bbc49c2d5128337ec',
                    'aa370985f6b493bbe0358a36ab49f5780a6397c0209c6d98a62143dea595b73c',
                    '40035881fdc02a9ab265c2086338f749a0411e1c15b68fada678fa34e8bd8958')
    if runtime.name != expected[0]:
        raise ValueError(f'Expected GLFW runtime named {expected[0]}')
    dependencies.update({runtime: expected[1], glfw / 'GLFW/glfw3.h': expected[2],
                         glfw / 'GLFW/glfw3native.h': expected[3]})
    for path, digest in dependencies.items():
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f'Unexpected ImGui desktop SDK input: {path}')
    return [source for source in dependencies if source.suffix == '.cpp']


def desktop_module(source: Path) -> str:
    module = (source / 'src/imgui.xl').read_text(encoding='utf-8')
    template = (source / 'native/desktop.xl.in').read_text(encoding='utf-8')
    declarations, methods = template.split('// Context members\n')
    if module.count('    // Optional desktop backend') != 1 or module.count('    // Desktop frame guard') != 1:
        raise ValueError('Missing or ambiguous ImGui desktop insertion point')
    module = module.replace('    // Optional desktop backend', methods.rstrip())
    module = module.replace('    // Desktop frame guard',
                            '    if self.desktop then throw RuntimeError "Use desktopFrame" end')
    return declarations + module.replace('    // Record the first CPU frame', '    self.cpuStarted = true')


def read_sdk(root: Path) -> dict:
    expected = json.loads(LOCK.read_text(encoding='utf-8'))['generatedInputs']['DearBindings']
    for name, digest in expected.items():
        if hashlib.sha256((root / name).read_bytes()).hexdigest() != digest:
            raise ValueError(f'Dear Bindings input differs from pinned {name}')
    digest = hashlib.sha256()
    for name in sorted((*HEADERS, *SOURCES[1:])):
        digest.update(name.encode() + b'\0' + hashlib.sha256((root / name).read_bytes()).digest())
    if digest.hexdigest() != IMGUI_DIGEST:
        raise ValueError('Expected unmodified Dear ImGui 1.92.5 sources and configuration')
    return json.loads((root / 'dcimgui.json').read_text(encoding='utf-8'))


def fields(record, records):
    for item in record.get('fields', []):
        # The default configuration keeps obsolete members (including the TexRef union).
        if any(test['condition'] == 'ifdef' for test in item.get('conditionals', [])):
            continue
        if item['name'].startswith('__anonymous_type'):
            yield from fields(records[item['name']], records)
        else:
            yield item


def arguments(func):
    for arg in func['arguments']:
        yield '...' if arg['is_varargs'] else arg['type']['declaration']


class Binding:
    def __init__(self, sdk):
        self.sdk = sdk
        self.records = {item['name']: item for item in sdk['structs']}
        self.scalars = dict(PRIMITIVES)
        self.views = {'VoidPtr': 'void*'}
        self.aliases = []
        self.adapters = []
        self.functions = []
        self.definitions = []
        self.pointers = {}
        self.stats = dict(functions=0, vaList=0, constants=0, fields=0, stringAlternatives=0)
        for name in ENUMS:
            self.scalar(name, 'c_uint')
        for item in sdk['typedefs']:
            name, target = item['name'], item['type']['declaration']
            if target == 'ImWchar32':  # IMGUI_USE_WCHAR32 is off.
                continue
            if CALLBACK.search(target):
                self.views[name] = name
            elif target in self.records:
                self.aliases.append(f'export typedef {name} = {target}')
            else:
                self.scalar(name, self.scalars[target])
        for name in self.records:
            if not name.startswith('__anonymous_type') and name not in BY_VALUE:
                self.views[name] = name + '*'

    def scalar(self, name, target):
        self.scalars[name] = name
        self.aliases.append(f'export typedef {name} = {target}')

    def type_name(self, decl, raw=True):
        if decl in self.scalars:
            return self.scalars[decl]
        if decl in BY_VALUE:
            return decl
        if decl in self.views:
            return decl + '?'
        if decl == 'const char*' and not raw:
            return 'string'
        if decl in ('...', 'va_list'):
            return 'c_vararg'
        decl = re.sub(r'\[.*\]$', '*', decl)
        callback = CALLBACK.search(decl)
        if callback:
            name = 'Callback_' + callback[1]
        elif decl == 'const char*':
            name = 'CString'
        elif decl.endswith('*') and decl[:-1] in self.records and decl[:-1] not in BY_VALUE:
            return decl[:-1] + '?'
        elif decl.endswith('*'):
            name = ''.join(s[:1].upper() + s[1:] for s in decl.replace('*', ' Ptr ').split())
        else:
            raise ValueError(f'Unhandled declaration {decl}')
        if name not in self.views:
            c_name = 'XL_' + name
            typedef = CALLBACK.sub(f'(*{c_name})', decl) if callback else f'{decl} {c_name}'
            self.definitions.append(f'typedef {typedef};')
            self.views[name] = c_name
            if not callback:
                self.pointers[name] = decl
        return name + '?'

    def declare(self, symbol, name, params, result, span=None):
        tail = f' as {result}' if result else ''
        attrs = ' @c_result("cstring")' if result == 'string?' else ''
        if span is not None:
            attrs += f' @c_span({span},"const char*","size_t")'
        self.functions.append(f'export extern "{symbol}" @header("{ABI}") @no_raise{attrs} '
                              f'func {name}({", ".join(params)}){tail}')

    def text_span(self, name, types, ret, index, combo):
        # Two unrelated xlang strings cannot serve as a begin/end pointer pair.
        args = [f'a{i}' for i in range(len(types))]
        params = [f'{t} {a}' for t, a in zip(types, args)]
        start = args[index]
        if combo:
            params.insert(index + 1, 'size_t length')
        else:
            params[index + 1] = 'size_t length'
            args[index + 1] = f'{start} + length'
        symbol = 'xl_span_' + name
        self.adapters.append(f'static inline {ret} {symbol}({", ".join(params)}) {{')
        if combo:
            # One explicit NUL plus the trailing terminator of the xlang string.
            self.adapters.append(f'    if (!length || {start}[length - 1]) return false;')
        prefix = 'return ' if ret != 'void' else ''
        self.adapters.extend([f'    {prefix}{name}({", ".join(args)});', '}'])
        return symbol

    def function(self, fn):
        symbol = name = fn['name']
        types = list(arguments(fn))
        ret = fn['return_type']['declaration']
        self.stats['functions'] += 1
        if 'va_list' in types:
            # A va_list is private to its calling ABI. Build it in C at the call site.
            self.stats['vaList'] += 1
            symbol = 'xl_' + name
            args = [f'a{i}' for i in range(len(types) - 1)]
            params = ', '.join(f'{t} {a}' for a, t in zip(args, types))
            prefix = f'{ret} result = ' if ret != 'void' else ''
            suffix = 'return result;' if prefix else ''
            self.adapters.extend([f'static inline {ret} {symbol}({params}, ...) {{',
                                  f'    va_list ap; va_start(ap, {args[-1]});',
                                  f'    {prefix}{name}({", ".join(args)}, ap);',
                                  f'    va_end(ap); {suffix}', '}'])
        for raw in (False, True):
            if raw and 'const char*' not in [ret, *types]:
                break
            params = []
            for i, decl in enumerate(types):
                kind = self.type_name(decl, raw)
                label = fn['arguments'][i]['name']
                params.append(kind if kind == 'c_vararg' else f'{kind} arg_{label}')
            result = self.type_name(ret, raw)
            if result == 'string':
                result = 'string?'
            if name in NONNULL:
                result = result.rstrip('?')
            span = None
            target = symbol
            if raw:
                self.definitions.append(f'#define xl_raw_{name} {symbol}')
                target = 'xl_raw_' + name
            elif name == 'ImGui_LoadIniSettingsFromMemory':
                span = 0
                params.pop()
            else:
                for i, arg in enumerate(fn['arguments']):
                    if types[i] == 'const char*' and arg['name'].endswith('_end'):
                        span = i - 1
                        params.pop(i)
                        target = self.text_span(name, types, ret, span, False)
                    if arg['name'] == 'items_separated_by_zeros':
                        span = i
                        target = self.text_span(name, types, ret, span, True)
            self.declare(target, name + ('Raw' if raw else ''), params, result, span)
            self.stats['stringAlternatives'] += int(raw)

    def record(self, name, record):
        value = name in BY_VALUE
        members = []
        for item in fields(record, self.records):
            key, decl = item['name'], item['type']['declaration']
            self.stats['fields'] += 1
            if name.startswith('ImVector_') and key == 'Data':
                pointer = decl[:-1] if decl.endswith('**') else decl
                address = '' if decl.endswith('**') else '&'
                api = name + '_At'
                self.adapters.extend([
                    f'static inline {pointer} xl_{api}({name}* p, int i) {{',
                    f'    return p && i >= 0 && i < p->Size && p->Data ? {address}p->Data[i] : NULL;', '}'])
                self.declare('xl_' + api, api, [f'{name} owner', 'c_int index'], self.type_name(pointer))
            if '[' in decl or (decl in self.records and decl not in BY_VALUE):
                # Return addresses into the owner. Embedded vectors must never be copied.
                target = decl.split('[')[0]
                api = name + '_' + key
                expr = f'p->{key}' if '[' in decl else f'&p->{key}'
                self.adapters.append(f'static inline {target}* xl_{api}({name}* p) {{ return {expr}; }}')
                self.declare('xl_' + api, api, [f'{name} owner'], self.type_name(target + '*').rstrip('?'))
                continue
            kind = 'VoidPtr?' if decl == 'void*' else self.type_name(decl)
            if value:
                members.append(f'    {kind} {key}')
            elif item.get('width'):
                # C has no offsetof for a bit field.
                api = name + '_' + key
                self.adapters.extend([f'static inline {decl} xl_get_{api}({name}* p) {{ return p->{key}; }}',
                                      f'static inline void xl_set_{api}({name}* p, {decl} v) {{ p->{key} = v; }}'])
                self.declare('xl_get_' + api, 'get_' + api, [f'{name} owner'], kind)
                self.declare('xl_set_' + api, 'set_' + api, [f'{name} owner', f'{kind} value'], '')
            else:
                members.extend([f'    extern "{key}" @c_field get {key}() as {kind}',
                                f'    extern "{key}" @c_field let {key}({kind} value)'])
        return members

    def pointer_helpers(self, members):
        for name, decl in list(self.pointers.items()):
            target = decl[:-1].removeprefix('const ')
            if target in self.records and target not in BY_VALUE:
                # Keep const views read-only. C callers can also pass mutable storage as const.
                members[name] = [line for line in members[target] if '@c_field get' in line]
                self.adapters.append(f'static inline {decl} xl_as{name}({target}* p) {{ return p; }}')
                self.declare('xl_as' + name, 'as' + name, [f'{target} item'], name)
            elif target != 'void' and not target.endswith(('*', 'const')):
                kind = self.type_name(target)
                self.adapters.append(f'static inline {target} xl_read{name}({decl} p, size_t i) {{ return p[i]; }}')
                self.declare('xl_read' + name, 'read' + name, [f'{name} p', 'c_size i'], kind)
                if not decl.startswith('const '):
                    self.adapters.append(f'static inline void xl_write{name}({decl} p, size_t i, {target} v) '
                                         '{ p[i] = v; }')
                    self.declare('xl_write' + name, 'write' + name, [f'{name} p', 'c_size i', f'{kind} v'], '')

    def generate(self):
        for fn in self.sdk['functions']:
            if fn['name'] != 'ImStrv_FromCharStr':  # IMGUI_HAS_IMSTR is off.
                self.function(fn)
        members = {name: self.record(name, rec) for name, rec in self.records.items()
                   if not name.startswith('__anonymous_type')}
        self.pointer_helpers(members)
        xl = ['// Generated from the pinned dcimgui.json. Raw pointers borrow caller storage.']
        xl.extend(['export const string IMGUI_VERSION = "1.92.5"', 'export const string DEAR_BINDINGS_VERSION = "0.29"',
                   'export const bool IMGUI_HAS_TABLE = true', 'export const bool IMGUI_HAS_TEXTURES = true',
                   'export const string IMGUI_PAYLOAD_TYPE_COLOR_3F = "_COL3F"',
                   'export const string IMGUI_PAYLOAD_TYPE_COLOR_4F = "_COL4F"'])
        for name, value in MACROS.items():
            kind = 'c_uint' if name.startswith('IM_COL32_') else 'c_int'
            if name == 'ImTextureID_Invalid':
                kind = 'c_ulonglong'
            xl.append(f'export const {kind} {name} = {value}')
        self.adapters.extend(['static inline ImU32 xl_rgba(ImU8 r, ImU8 g, ImU8 b, ImU8 a) {',
                              '    return IM_COL32(r, g, b, a);', '}',
                              'static inline ImDrawCallback xl_reset_state(void) { return ImDrawCallback_ResetRenderState; }'])
        self.declare('xl_rgba', 'IM_COL32', ['ImU8 r', 'ImU8 g', 'ImU8 b', 'ImU8 a'], 'ImU32')
        self.declare('xl_reset_state', 'ImDrawCallback_ResetRenderState', [], 'ImDrawCallback')
        for enum in self.sdk['enums']:
            for elem in enum['elements']:
                kind = 'c_uint' if enum['name'] in ENUMS else 'c_int'
                xl.append(f'export const {kind} {elem["name"]} = {elem["value"]}')
                self.stats['constants'] += 1
        xl.extend(self.aliases)
        for name in sorted(BY_VALUE):
            # Packed POD arrays require the C name to match dcimgui.h's struct tag.
            native = 'ImVec2_t' if name == 'ImVec2' else name
            xl.extend([f'export extern "{native}" struct {name} @header("{ABI}")', *members[name], 'end'])
        for name, target in self.views.items():
            xl.extend([f'export extern "{target}" class {name} @header("{ABI}") @lifetime("caller")',
                       '    native point handle', *members.get(name, []), 'end'])
        xl.extend(self.functions)
        header = ['#ifndef XL_IMGUI_BINDING_ABI_H', '#define XL_IMGUI_BINDING_ABI_H',
                  '#include "dcimgui.h"', 'typedef ImVec2 ImVec2_t;', *self.definitions, *self.adapters, '#endif']
        return '\n'.join(xl) + '\n', '\n'.join(header) + '\n', self.stats
