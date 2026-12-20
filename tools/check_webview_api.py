"""Audit webview 0.12.0 C declarations, binary linkage and qualified xlang entry points."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess


# Keep the ABI contracts independent of the vendor header used for compilation.
ERROR = 'webview_error_t'
VIEW = 'webview_t'
TEXT = 'const char *'
SIGNATURES = {
    'create': (VIEW, 'int', 'void *'),
    'destroy': (ERROR, VIEW),
    'run': (ERROR, VIEW),
    'terminate': (ERROR, VIEW),
    'dispatch': (ERROR, VIEW, 'void (*)(webview_t, void *)', 'void *'),
    'get_window': ('void *', VIEW),
    'get_native_handle': ('void *', VIEW, 'webview_native_handle_kind_t'),
    'set_title': (ERROR, VIEW, TEXT),
    'set_size': (ERROR, VIEW, 'int', 'int', 'webview_hint_t'),
    'navigate': (ERROR, VIEW, TEXT),
    'set_html': (ERROR, VIEW, TEXT),
    'init': (ERROR, VIEW, TEXT),
    'eval': (ERROR, VIEW, TEXT),
    'bind': (ERROR, VIEW, TEXT, 'void (*)(const char *, const char *, void *)', 'void *'),
    'unbind': (ERROR, VIEW, TEXT),
    'return': (ERROR, VIEW, TEXT, 'int', TEXT),
    'version': ('const webview_version_info_t *', 'void'),
}

# The managed reply posts a cancellable action. The original C export is
# checked separately since it retains a pointer until the GUI loop runs.
ROUTES = {
    'create': ('session_create', 'tryCreate', 'status'),
    'destroy': ('session_close', 'closeStatus', 'status'),
    'run': ('run', 'run', 'integration'),
    'terminate': ('session_stop', 'stop', 'integration'),
    'dispatch': ('session_dispatch', 'dispatch', 'integration'),
    'get_window': ('window', 'nativeWindow', 'integration'),
    'get_native_handle': ('native_handle', 'nativeHandle', 'integration'),
    'set_title': ('title', 'title', 'integration'),
    'set_size': ('size', 'size', 'integration'),
    'navigate': ('url', 'navigateStatus', 'status'),
    'set_html': ('html', 'html', 'integration'),
    'init': ('init', 'init', 'integration'),
    'eval': ('eval', 'evalStatus', 'status'),
    'bind': ('bind', 'bind', 'integration'),
    'unbind': ('unbind', 'unbind', 'integration'),
    'return': ('session_return', 'returnStatus', 'status'),
    'version': ('version', 'version', 'integration'),
}
VERSION_FIELDS = {
    'version.major': (0, 4), 'version.minor': (4, 4), 'version.patch': (8, 4),
    'version_number': (12, 32), 'pre_release': (44, 48), 'build_metadata': (92, 48),
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def contracts(header, source):
    public = header.split('#ifndef WEBVIEW_HEADER\n', 1)[0]
    declarations = re.findall(r'^WEBVIEW_API\s+[\w *]+?\bwebview_(\w+)\s*\(', public, re.M)
    if len(declarations) != len(SIGNATURES) or set(declarations) != set(SIGNATURES) or ROUTES.keys() != SIGNATURES.keys():
        raise ValueError('WebView C API inventory changed')
    lines = ['#include <webview/webview.h>']

    def check(expr, name):
        lines.append(f'_Static_assert({expr}, "{name}");')

    check('sizeof(void *) == 8 && sizeof(webview_t) == 8', 'x64 webview_t')
    check('sizeof(webview_version_t) == 12 && sizeof(webview_version_info_t) == 140', 'version records')
    for typ in ('webview_hint_t', 'webview_native_handle_kind_t', 'webview_error_t'):
        check(f'sizeof({typ}) == 4', typ)
    for field, (offset, size) in VERSION_FIELDS.items():
        check(f'__builtin_offsetof(webview_version_info_t, {field}) == {offset} && '
              f'sizeof(((webview_version_info_t *)0)->{field}) == {size}', field)
    for name, (result, *args) in SIGNATURES.items():
        check(f'__builtin_types_compatible_p(__typeof__(&webview_{name}), {result} (*)({", ".join(args)}))', name)
    enums = set(re.findall(r'^  (WEBVIEW_(?:HINT|NATIVE_HANDLE_KIND|ERROR)_\w+)\b', public, re.M))
    expected = enums | {'WEBVIEW_VERSION_' + field for field in
                        ('MAJOR', 'MINOR', 'PATCH', 'NUMBER', 'PRE_RELEASE', 'BUILD_METADATA')}
    values = re.findall(r'^export const (c_uint|c_int|string) (WEBVIEW_\w+) = (-?\d+|"[^"]*")$', source, re.M)
    if len(enums) != 15 or len(values) != len(expected) or {v[1] for v in values} != expected:
        raise ValueError('Missing or extra WebView constants')
    for kind, name, value in values:
        string = name in ('WEBVIEW_VERSION_NUMBER', 'WEBVIEW_VERSION_BUILD_METADATA', 'WEBVIEW_VERSION_PRE_RELEASE')
        if kind != ('string' if string else 'c_int' if name in enums else 'c_uint'):
            raise ValueError(f'Unexpected xlang type for {name}')
        check(f'__builtin_strcmp({name}, {value}) == 0' if string else f'{name} == {value}', name)
        if name.startswith('WEBVIEW_ERROR_'):
            check(f'WEBVIEW_SUCCEEDED({name}) == ({value} >= 0) && WEBVIEW_FAILED({name}) == ({value} < 0)', name)
    return '\n'.join(lines) + '\n', {name: json.loads(value) for _, name, value in values}


def symbols(path, windows, imports=False):
    listing = subprocess.check_output(['objdump', '-p' if windows else '-T', path.resolve()],
                                      encoding='utf-8', errors='replace', timeout=60)
    if windows:
        if imports:
            entries = re.split(r'DLL Name:\s*', listing)
            entry = next((part for part in entries if part.lower().startswith('libwebview-0.12.dll\n')), None)
            if not entry:
                raise ValueError('Missing webview DLL import table')
            listing = entry.partition('The Export Tables')[0]
        else:
            listing = listing.partition('[Ordinal/Name Pointer] Table')[2].split('The Function Table', 1)[0]
    else:
        listing = '\n'.join(row for row in listing.splitlines() if ('*UND*' in row) == imports)
    return set(re.findall(r'\b(?:xl_)?webview_\w+\b', listing))


def code(text):
    return re.sub(r'"(?:\\.|[^"\\])*"|//[^\n]*', '', text)


def called(body, method, alias):
    """Follow the named helpers used by this binding, without counting calls in another method."""
    def block(signature):
        match = re.search(r'^([ \t]*)' + signature + r'\(.*?^\1end\b', body, re.M | re.S)
        return match[0] if match else ''

    part = block(r'(?:(?:private|static|export) )?func ' + method)
    if method == 'tryCreate':
        if 'Window(debug, host, false)' not in part:
            return False
        part = block('private create')
    helper = {'dispatch': 'dispatchAction', 'bind': 'bindHandler', 'run': 'runWindow'}.get(method)
    if helper:
        if not re.search(rf'\b{helper}\(', part):
            return False
        part = block(r'(?:private )?func ' + helper)
    return re.search(rf'\b{alias}\(', part) is not None


def routes(package, source, qualified, imports, runtime, bridge):
    public = {'webview_' + name for name in SIGNATURES}
    for actual, label in ((imports, 'import'), (runtime, 'export')):
        if not public <= actual:
            raise ValueError(f'Missing webview {label}: {sorted(public - actual)}')
    foreign = re.findall(r'^extern "(xl_webview_\w+)" .*?\bfunc (\w+)\(', source, re.M)
    aliases = dict(foreign)
    if len(aliases) != len(foreign) or not aliases.keys() <= bridge:
        raise ValueError('Missing or duplicate bridge declaration')
    if 'xl_webview_return' not in bridge:
        raise ValueError('Missing native webview_return wrapper')
    body = code(source)
    mapping = {}
    for name, (link, method, test) in ROUTES.items():
        symbol = 'xl_webview_' + link
        alias = aliases.get(symbol)
        case = f'test/{test}.xl'
        if not alias or not called(body, method, alias):
            raise ValueError(f'Missing xlang entry for {symbol}')
        if case not in qualified or f'.{method}(' not in code((package / case).read_text(encoding='utf-8')):
            raise ValueError(f'Missing qualified use of {method} in {case}')
        mapping['webview_' + name] = dict(bridge=symbol, alias=alias, method=method, case=case)
    mapping['webview_return'].update(nativeWrapper='xl_webview_return',
                                     managedAdapter='Cancellable GUI dispatch and evaluation of the copied reply')
    return mapping


def verify(folder, headers, receipt, compiler):
    package = folder / 'webview'
    manifest = package / 'xlang.package.json'
    meta = json.loads(manifest.read_bytes())
    proof = json.loads(receipt.read_bytes())
    platform = meta['native']['platform']
    if (meta['name'] != 'webview' or proof['package'] != 'webview' or platform != proof['platform'] or
            platform not in ('win_x64', 'linux_x64') or proof['manifest_sha256'] != digest(manifest)):
        raise ValueError('Mismatched WebView qualification receipt')
    windows = platform == 'win_x64'
    native = package / 'native'
    bridge = native / ('xlang_webview.dll' if windows else 'libxlang_webview.so')
    runtime = native / ('libwebview-0.12.dll' if windows else 'libwebview.so')
    if any(proof['native_sha256'].get(p.name) != digest(p) for p in (bridge, runtime)):
        raise ValueError('Native libraries changed after qualification')
    passed = {r['case'] for r in proof['results'] if all(r[key] is True for key in ('check', 'jit', 'aot'))}
    names = {'src/webview.xl'} | {f'test/{test}.xl' for _, _, test in ROUTES.values()}
    for name in names:
        if proof['source_sha256'].get(name) != digest(package / name):
            raise ValueError(f'Unverified source: {name}')
    header = headers / 'webview/webview.h'
    sdk = header.read_bytes().replace(b'\r\n', b'\n')
    sha = hashlib.sha256(sdk).hexdigest()
    if sha not in ('b1ff6e11431d031e5f7917e5301f4bcdf3910a2763a0720abfd291994eee7f7b',
                   'b7ee9f1d01a136d7cb58865cb6154d54cbe0e40392a949ce802268db7ba67d7e'):
        raise ValueError('Expected a pinned webview 0.12.0 header')
    source = (package / 'src/webview.xl').read_text(encoding='utf-8')
    assertions, constants = contracts(sdk.decode('utf-8'), source)
    target = 'x86_64-w64-windows-gnu' if windows else 'x86_64-unknown-linux-gnu'
    subprocess.run([compiler, '--target=' + target, '-std=c11', '-Werror', '-fsyntax-only',
                    '-I', headers, '-x', 'c', '-'], input=assertions.encode('utf-8'), check=True, timeout=60)
    mapping = routes(package, source, passed, symbols(bridge, windows, True),
                     symbols(runtime, windows), symbols(bridge, windows))
    return dict(package='webview', version=meta['version'], platform=platform, headerSha256=sha,
                receiptSha256=digest(receipt), manifestSha256=digest(manifest), runtimeSha256=digest(runtime),
                bridgeSha256=digest(bridge), versionFields=VERSION_FIELDS, constants=constants, functions=mapping,
                scope='Pinned C signatures, version layout, constants, linked symbols, xlang declarations '
                      'and representative passing tests. No inference of exhaustive runtime branch coverage.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--headers', type=Path, required=True, help='SDK include directory containing webview/webview.h')
    parser.add_argument('--qualification', type=Path, required=True, help='check_native_extlib.py webview receipt')
    parser.add_argument('--compiler', default='clang')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    result = verify(args.package_root, args.headers, args.qualification, args.compiler)
    args.output.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(result['platform'], len(result['functions']), 'functions,', len(result['constants']), 'constants,',
          len(result['versionFields']), 'version fields')


if __name__ == '__main__':
    main()
