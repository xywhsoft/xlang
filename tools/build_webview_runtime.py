"""Build webview 0.12.0 and its diagnostic constructor as a single runtime."""

import argparse
import hashlib
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'lib/bindings/webview'
HEADERS = {
    'win_x64': 'b1ff6e11431d031e5f7917e5301f4bcdf3910a2763a0720abfd291994eee7f7b',
    'linux_x64': 'b7ee9f1d01a136d7cb58865cb6154d54cbe0e40392a949ce802268db7ba67d7e',
}
WEBVIEW2_SHA256 = '557d5c751148732242b6ced2dbf99d35bed4c4cb471fa50ccf2069a342244cf4'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--headers', type=Path, required=True, help='SDK root containing webview/webview.h')
    parser.add_argument('--webview2-headers', type=Path, help='Microsoft.Web.WebView2 1.0.1150.38 build/native/include')
    parser.add_argument('--output', type=Path, required=True, help='directory for the new shared library')
    parser.add_argument('--check', action='store_true', help='also exercise exception chains and early cancellation')
    args = parser.parse_args()
    windows = os.name == 'nt'
    header = args.headers / 'webview/webview.h'
    digest = hashlib.sha256(header.read_bytes().replace(b'\r\n', b'\n')).hexdigest()
    if digest != HEADERS['win_x64' if windows else 'linux_x64']:
        parser.error('Expected webview 0.12.0 with the GTK size patch applied only on Linux')
    options = ['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', '-isystem', args.headers]
    if windows:
        if not args.webview2_headers or hashlib.sha256(
                (args.webview2_headers / 'WebView2.h').read_bytes()).hexdigest() != WEBVIEW2_SHA256:
            parser.error('Supply the Microsoft.Web.WebView2 1.0.1150.38 headers')
        options.extend(['-isystem', args.webview2_headers, '-static', '-static-libgcc', '-static-libstdc++'])
        libs = ['-ladvapi32', '-lole32', '-lshell32', '-lshlwapi', '-luser32', '-lversion', '-luuid', '-lgdi32']
        output = args.output / 'libwebview-0.12.dll'
        shared = ['-shared']
    else:
        if args.webview2_headers:
            parser.error('WebView2 headers are only used on Windows')
        def pkg_config(flag):
            return shlex.split(subprocess.check_output(
                ['pkg-config', flag, 'gtk+-3.0', 'webkit2gtk-4.1'], text=True))
        options.extend(['-fPIC', '-fvisibility=hidden', *pkg_config('--cflags')])
        libs = [*pkg_config('--libs'), '-ldl', '-pthread']
        output = args.output / 'libwebview.so'
        shared = ['-shared', '-Wl,-z,defs,-soname,libwebview.so']
    if output.exists():
        parser.error(f'Use a fresh runtime destination: {output}')
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.output) as temp:
        library = Path(temp) / output.name
        subprocess.run([*options, *shared, SOURCE / 'native/webview_runtime.cc', *libs, '-o', library], check=True)
        if args.check:
            fixture = Path(temp) / ('diagnostics.exe' if windows else 'diagnostics')
            subprocess.run([*options, SOURCE / 'test/diagnostics.cc', *libs, '-o', fixture], check=True)
            subprocess.run([fixture.resolve()], check=True, timeout=30)
        library.rename(output)
    print(hashlib.sha256(output.read_bytes()).hexdigest(), output)


if __name__ == '__main__':
    main()
