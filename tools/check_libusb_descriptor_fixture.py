"""Verify libusb descriptor and ownership paths with identical devices in a test backend."""

import argparse
import json
import os
from pathlib import Path
import shutil
import tempfile

from check_native_extlib import check_output, run, sha256


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--timeout', type=int, default=90)
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    package = args.package_root.resolve(strict=True) / 'libusb'
    windows = os.name == 'nt'
    vendor = 'libusb-1.0.dll' if windows else 'libusb-1.0.so.0'
    bridge = 'xlang_libusb.dll' if windows else 'libxlang_libusb.so'
    linker = ['-static-libgcc'] if windows else ['-fPIC', f'-Wl,-soname,{vendor}']
    expect = 'libusb descriptor fixture ok'

    with tempfile.TemporaryDirectory(prefix='xlang-libusb-fixture-') as root:
        work = Path(root)
        clone = shutil.copytree(package, work / 'libusb')
        native = clone / 'native'
        backend = clone / 'test/descriptor_fixture.c'
        source = clone / 'test/descriptor_lifetime.xl'
        run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared', *linker,
             '-isystem', clone / 'include', backend, '-o', native / vendor],
            os.environ, work, args.timeout)
        environ = {**os.environ, 'XLANG_PACKAGE_PATH': str(work)}
        run([cli, 'check', source], environ, cli.parent, args.timeout)
        check_output([cli, 'run', source], environ, cli.parent, expect, args.timeout)

        executable = native / ('descriptors.exe' if windows else 'descriptors')
        run([cli, 'build', source, '-o', executable], environ, cli.parent, args.timeout)
        deploy = os.environ.copy()
        deploy.pop('XLANG_PACKAGE_PATH', None)
        deploy['PATH' if windows else 'LD_LIBRARY_PATH'] = str(native)
        check_output([executable], deploy, native, expect, args.timeout)

        report = {'bridge_sha256': sha256(native / bridge),
                  'original_vendor_sha256': sha256(package / 'native' / vendor),
                  'fixture_vendor_sha256': sha256(native / vendor),
                  'header_sha256': sha256(clone / 'include/libusb.h'),
                  'source_sha256': {file.name: sha256(file) for file in (backend, source)},
                  'check': True, 'jit': True, 'aot': True}
    result = json.dumps(report, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(result, encoding='utf-8')
    print(result, end='')


if __name__ == '__main__':
    main()
