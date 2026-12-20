"""Validate QEMU USB devices in a Linux guest or check the storage example startup guard."""

import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import tempfile
import subprocess
import time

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


def find_storage():
    matches = []
    for item in Path('/sys/bus/usb/devices').glob('*/serial'):
        if item.read_text().strip() != 'XLANG-LAB-01':
            continue
        device = item.parent
        info = {name: (device / name).read_text().strip()
                for name in ('product', 'serial', 'idVendor', 'idProduct', 'busnum', 'devnum', 'speed')}
        if info['idVendor'] == '46f4' and info['idProduct'] == '0001':
            matches.append(info)
    if len(matches) != 1:
        raise RuntimeError('Expected one dedicated QEMU USB disk with serial XLANG-LAB-01')
    return matches[0]


def find_audio():
    matches = []
    for item in Path('/sys/bus/usb/devices').glob('*/serial'):
        if item.read_text().strip() != 'XLANG-ISO-01':
            continue
        device = item.parent
        info = {name: (device / name).read_text().strip()
                for name in ('product', 'serial', 'idVendor', 'idProduct', 'busnum', 'devnum', 'speed')}
        if (info['product'], info['idVendor'], info['idProduct'], info['speed']) == (
                'QEMU USB Audio', '46f4', '0002', '12'):
            matches.append(info)
    if len(matches) != 1:
        raise RuntimeError('Expected one dedicated full-speed QEMU USB audio device')
    return matches[0]


def hotplug_run(command, env, cwd, control, mode, timeout):
    # The guest emits fixed requests to its serial console. The host driver
    # controls only the virtual tablet attached to this private QEMU process.
    control.unlink(missing_ok=True)
    deadline = time.monotonic() + timeout
    before = find_tablet()
    child_env = dict(env, XLANG_QEMU_TABLET_CONTROL=str(control),
                     XLANG_USB_BUS=before['busnum'], XLANG_USB_ADDRESS=before['devnum'])
    sequence = []
    with tempfile.TemporaryFile() as output:
        with subprocess.Popen(command, cwd=cwd, env=child_env, stdout=output, stderr=subprocess.STDOUT) as proc:
            try:
                while proc.poll() is None:
                    if time.monotonic() > deadline:
                        raise TimeoutError(f'{mode} tablet test timed out after {sequence}')
                    if control.is_file():
                        action = control.read_text(encoding='utf-8')
                        if not sequence or action != sequence[-1]:
                            if sequence + [action] not in (['remove'], ['remove', 'replace']):
                                raise RuntimeError(f'Unexpected request {action!r}')
                            sequence.append(action)
                            print(f'XL_USB_TABLET {mode} {action}', flush=True)
                    time.sleep(0.03)
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
        output.seek(0)
        message = output.read().decode('utf-8', 'replace').strip()
    if proc.returncode or message != 'libusb QEMU disconnect and reconnect ok' or sequence != ['remove', 'replace']:
        raise RuntimeError(f'{mode} exited {proc.returncode} after {sequence}: {message}')
    after = find_tablet()
    if after['busnum'] != before['busnum'] or after['devnum'] == before['devnum']:
        raise RuntimeError(f'Expected a new device on the same bus: {before}, {after}')
    return {'mode': mode, 'before': before, 'after': after, 'requests': sequence, 'result': message}


def check_storage_guard(cli, package, timeout):
    """Check the opt-in guard without enumerating or opening any USB devices."""
    case = 'examples/storage_inquiry.xl'
    source = package / case
    expected = 'Run in the isolated check_libusb_qemu.py --storage guest'
    libraries = list((package / 'native').iterdir())
    inputs = [source, package / 'xlang.package.json', *libraries, *(package / 'src').glob('*.xl')]
    hashes = {p: sha256(p) for p in inputs}
    clean = {k: v for k, v in os.environ.items() if not k.upper().startswith('XLANG_')}
    jit = dict(clean, XLANG_PACKAGE_PATH=str(package.parent))
    with tempfile.TemporaryDirectory(prefix='xlang-storage-guard-') as directory:
        work = Path(directory)
        exe = work / ('guard.exe' if os.name == 'nt' else 'guard')
        run([cli, 'check', source], jit, cli.parent, timeout=timeout)
        check_output([cli, 'run', source], jit, work, expected, timeout)
        run([cli, 'build', source, '-o', exe], jit, cli.parent, timeout=timeout)
        for library in libraries:
            shutil.copy2(library, work)
        clean['PATH' if os.name == 'nt' else 'LD_LIBRARY_PATH'] = directory
        check_output([exe], clean, work, expected, timeout)
    if hashes != {p: sha256(p) for p in inputs}:
        raise RuntimeError('USB guard inputs changed during the check')
    return dict(scope='storage-startup-only', cases=[case], check=True, jit=True, aot=True,
                expected=expected, cliSha256=sha256(cli), toolSha256=sha256(Path(__file__)),
                sha256={p.relative_to(package).as_posix(): h for p, h in hashes.items()})


def output_receipt(out, receipt):
    text = json.dumps(out, indent=2, sort_keys=True) + '\n'
    if receipt:
        receipt.write_text(text, encoding='utf-8')
    print(text, end='')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--timeout', type=int, default=180)
    parser.add_argument('--hotplug', action='store_true',
                        help='Also run the disconnect test with the QEMU host driver and guest udevd')
    parser.add_argument('--storage', action='store_true',
                        help='Also query a read-only QEMU usb-storage disk with serial XLANG-LAB-01')
    parser.add_argument('--audio', action='store_true',
                        help='Send silent ISO packets to the isolated QEMU USB audio device')
    parser.add_argument('--storage-guard', action='store_true',
                        help='Only check the storage example exit without a guest or device access')
    args = parser.parse_args()
    if args.timeout < 1:
        parser.error('--timeout must be positive')
    cli = args.cli.resolve(strict=True)
    package = args.package_root.resolve(strict=True) / 'libusb'
    if args.storage_guard:
        if args.storage or args.hotplug or args.audio:
            parser.error('--storage-guard cannot be combined with guest device checks')
        output_receipt(check_storage_guard(cli, package, args.timeout), args.receipt)
        return
    if platform.system() != 'Linux':
        parser.error('Run this check inside the Linux QEMU guest')
    device = find_tablet()
    manifest = package / 'xlang.package.json'
    native = package / 'native'
    bridge, vendor = native / 'libxlang_libusb.so', native / 'libusb-1.0.so.0'
    cases = {'examples/descriptor_deadline.xl': 'USB descriptor type 1',
             'test/qemu_tablet.xl': 'libusb QEMU tablet ok'}
    files = [manifest, bridge, vendor, *(package / key for key in cases)]
    hotplug = package / 'test/qemu_hotplug.xl'
    if args.hotplug:
        files.append(hotplug)
    if args.storage:
        storage = find_storage()
        storage_case = 'examples/storage_inquiry.xl'
        files.append(package / storage_case)
    if args.audio:
        audio = find_audio()
        audio_case = 'test/qemu_audio.xl'
        files.append(package / audio_case)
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

        def example(case, expected, jit_env, aot_env):
            source = package / case
            run([cli, 'check', source], jit_env, cli.parent, args.timeout)
            check_output([cli, 'run', source], jit_env, cli.parent, expected, args.timeout)
            executable = root / source.stem
            run([cli, 'build', source, '-o', executable], jit_env, cli.parent, args.timeout)
            check_output([executable], aot_env, root, expected, args.timeout)

        for case, expected in cases.items():
            example(case, expected, env, deploy)
        if args.storage:
            target = dict(XLANG_QEMU_STORAGE=storage['serial'], XLANG_USB_BUS=storage['busnum'],
                          XLANG_USB_ADDRESS=storage['devnum'])
            example(storage_case, 'QEMU storage inquiry verified, 36 bytes', dict(env, **target), dict(deploy, **target))
            if storage != find_storage():
                raise RuntimeError('USB storage changed during the check')
        if args.audio:
            target = dict(XLANG_QEMU_AUDIO=audio['serial'], XLANG_USB_BUS=audio['busnum'],
                          XLANG_USB_ADDRESS=audio['devnum'])
            example(audio_case, 'QEMU audio sent 8 ISO packets, 1536 bytes', dict(env, **target),
                    dict(deploy, **target))
            if audio != find_audio():
                raise RuntimeError('USB audio device changed during the check')
        if args.hotplug:
            run([cli, 'check', hotplug], env, cli.parent, args.timeout)
            executable = root / hotplug.stem
            run([cli, 'build', hotplug, '-o', executable], env, cli.parent, args.timeout)
            control = root / 'tablet-request'
            runs = [hotplug_run([cli, 'run', hotplug], env, cli.parent, control, 'jit', args.timeout),
                    hotplug_run([executable], deploy, root, control, 'aot', args.timeout)]
    if hashes != {file: sha256(file) for file in files}:
        raise RuntimeError('USB guest inputs changed during the check')
    out = dict(device=device, kernel=platform.release(), check=True, jit=True, aot=True,
               cases=list(cases), sha256={f.relative_to(package).as_posix(): h for f, h in hashes.items()})
    if args.hotplug:
        out['cases'].append('test/qemu_hotplug.xl')
        out['hotplug'] = runs
    if args.storage:
        out['cases'].append(storage_case)
        out['storage'] = storage
    if args.audio:
        out['cases'].append(audio_case)
        out['audio'] = audio
        out['isochronous'] = {'endpoint': 1, 'packets': 8, 'bytesPerPacket': 192, 'bytes': 1536}
    output_receipt(out, args.receipt)


if __name__ == '__main__':
    main()
