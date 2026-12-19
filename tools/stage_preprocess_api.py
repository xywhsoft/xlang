"""Install macro and compiler debug declarations into the selected, externally supplied C SDK."""
from pathlib import Path
import sys


def stage(directory):
    for prefix in ('xl', 'xlc'):
        api = prefix.upper()
        path = directory / (prefix + '.h')
        text = path.read_bytes()
        if b"2 = linux_x64. */" in text:
            text = text.replace(b"2 = linux_x64. */", b"2 = linux_x64, 3 = android_arm64. */")
            path.write_bytes(text)
        anchor = f'{api}_API int {prefix}SetWorkDir('.encode()
        if prefix == 'xlc' and b'xlcSetProfile(' not in text:
            if text.count(anchor) != 1:
                raise ValueError(f'Unrecognized {path}')
            ending = b'\r\n' if b'\r\n' in text else b'\n'
            declare = (b'/* Per-context profiling for xlcEmitExe, xlcRun and xlcRelocateModule. NULL disables. */'
                       + ending + b'XLC_API int xlcSetProfile(XLC_Context* ctx, const char* settingsJson);' + ending)
            text = text.replace(anchor, declare + anchor)
            path.write_bytes(text)
        if prefix == 'xlc' and b'xlcSetDebugMode(' not in text:
            if text.count(anchor) != 1:
                raise ValueError(f'Unrecognized {path}')
            ending = b'\r\n' if b'\r\n' in text else b'\n'
            declare = (b'/* Opt in to JIT probes for xlcRun and compiled modules in this context. */'
                       + ending + b'XLC_API int xlcSetDebugMode(XLC_Context* ctx, int enabled);' + ending)
            text = text.replace(anchor, declare + anchor)
            path.write_bytes(text)
        if f'{prefix}SetMacro('.encode() in text:
            continue
        if text.count(anchor) != 1:
            raise ValueError(f'Unrecognized {path}')
        lines = [
            '/* Object-like macros, copied per context. A NULL value removes a name. */',
            f'{api}_API int {prefix}SetMacro({api}_Context* ctx, const char* name, const char* value);',
            f'{api}_API void {prefix}ClearMacros({api}_Context* ctx);',
        ]
        if prefix == 'xlc':
            lines += ['/* Preview target 0 = native, 1 = win_x64, 2 = linux_x64, 3 = android_arm64. */',
                      'XLC_API int xlcPreprocess(XLC_Context* ctx, const char* output, int target, int dumpMacros, int json);']
        eol = b'\r\n' if b'\r\n' in text else b'\n'
        path.write_bytes(text.replace(anchor, eol.join(x.encode() for x in lines) + eol + anchor))


if __name__ == '__main__':
    stage(Path(sys.argv[1]))
