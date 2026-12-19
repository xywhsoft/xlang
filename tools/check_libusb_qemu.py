"""Validate a staged Linux package against a guest-only QEMU USB tablet on xHCI."""

import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import tempfile

from check_native_extlib import check_output, run, sha256


def find_tablet():
    matches = []
    for item in Path('/sys/bus/usb/devices').glob('*/product'):
        device = item.parent
        if (item.read_text().strip() == 'QEMU USB Tablet' and
                (device / 'idVendor').read_text().strip() == '0627' and
                (device / 'idProduct').read_text().strip() == '0001'):
            matches.append(device)
    if len(matches) != 1:
        raise RuntimeError('Expected one QEMU USB Tablet in this isolated Linux guest')
    device = matches[0]
    return {name: (device / name).read_text().strip()
            for name in ('product', 'idVendor', 'idProduct', 'busnum', 'devnum', 'speed')}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--timeout', type=int, default=180)
    args = parser.parse_args()
    if platform.system() != 'Linux':
        parser.error('Run this check inside the Linux QEMU guest')
    device = find_tablet()
    cli = args.cli.resolve(strict=True)
    package = args.package_root.resolve(strict=True) / 'libusb'
    manifest = package / 'xlang.package.json'
    native = package / 'native'
    bridge, vendor = native / 'libxlang_libusb.so', native / 'libusb-1.0.so.0'
    cases = {'examples/descriptor_deadline.xl': 'USB descriptor type 1',
             'test/qemu_tablet.xl': 'libusb QEMU tablet ok'}
    files = [manifest, bridge, vendor, *(package / key for key in cases)]
    hashes = {file: sha256(file) for file in files}
    env = dict(os.environ, XLANG_USB_BUS=device['busnum'], XLANG_USB_ADDRESS=device['devnum'],
               XLANG_PACKAGE_PATH=str(package.parent))
    env.pop('XLANG_LIBUSB_FIXTURE_UPSTREAM', None)
    with tempfile.TemporaryDirectory(prefix='xlang-usb-guest-') as directory:
        root = Path(directory)
        deploy = dict(env, LD_LIBRARY_PATH=directory)
        deploy.pop('XLANG_PACKAGE_PATH')
        for library in (bridge, vendor):
            shutil.copy2(library, root)
        for case, expected in cases.items():
            source = package / case
            run([cli, 'check', source], env, cli.parent, args.timeout)
            check_output([cli, 'run', source], env, cli.parent, expected, args.timeout)
            executable = root / source.stem
            run([cli, 'build', source, '-o', executable], env, cli.parent, args.timeout)
            check_output([executable], deploy, root, expected, args.timeout)
    if hashes != {file: sha256(file) for file in files}:
        raise RuntimeError('USB guest inputs changed during the check')
    out = dict(device=device, kernel=platform.release(), check=True, jit=True, aot=True,
               cases=list(cases), sha256={f.relative_to(package).as_posix(): h for f, h in hashes.items()})
    text = json.dumps(out, indent=2, sort_keys=True) + '\n'
    if args.receipt:
        args.receipt.write_text(text, encoding='utf-8')
    print(text, end='')


if __name__ == '__main__':
    main()
