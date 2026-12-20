"""Drive check_libusb_qemu.py --hotplug in an isolated Linux guest.

The initrd runs the checker under /debug with stdout on ttyS0 and reports
RESULT=0 only after validating its receipt. No host USB devices are passed.
"""

import argparse
import json
from pathlib import Path
import queue
import subprocess
import tarfile
import threading
import time


def drive(process, console, timeout):
    incoming = queue.Queue()
    deadline = time.monotonic() + timeout

    def reader():
        for line in process.stdout:
            incoming.put(line)
        incoming.put(None)

    threading.Thread(target=reader, daemon=True).start()

    def receive():
        try:
            line = incoming.get(timeout=max(0, min(30, deadline - time.monotonic())))
        except queue.Empty as error:
            raise TimeoutError('No response from the QEMU monitor') from error
        if not line:
            raise RuntimeError('QEMU monitor closed')
        return json.loads(line)

    def execute(name, **params):
        request = {'execute': name, 'id': name, 'arguments': params}
        process.stdin.write(json.dumps(request).encode('ascii') + b'\n')
        process.stdin.flush()
        while True:
            reply = receive()
            if 'event' in reply:
                continue
            if reply.get('id') != name or 'return' not in reply:
                raise RuntimeError(f'Failed {name}: {reply}')
            return

    if 'QMP' not in receive():
        raise RuntimeError('Missing QEMU monitor greeting')
    execute('qmp_capabilities')
    expected = [('jit', 'remove'), ('jit', 'replace'), ('aot', 'remove'), ('aot', 'replace')]
    completed = []
    while process.poll() is None:
        if time.monotonic() >= deadline:
            raise TimeoutError(f'Guest timed out after {completed}')
        time.sleep(0.1)
        if not console.is_file():
            continue
        data = console.read_bytes().replace(b'\r', b'')
        lines = data.split(b'\n')[:-1]
        requests = [tuple(line.decode('ascii').split()[1:]) for line in lines
                    if line.startswith(b'XL_USB_TABLET ')]
        if requests != expected[:len(requests)] or len(requests) < len(completed):
            raise RuntimeError(f'Unexpected guest requests: {requests}')
        for mode, operation in requests[len(completed):]:
            if operation == 'remove':
                execute('device_del', id='tablet')
            else:
                execute('device_add', driver='usb-tablet', id='tablet', bus='xhci.0', port='1')
            completed.append((mode, operation))
            print('OK', mode, operation, flush=True)
    lines = console.read_bytes().splitlines()
    if process.returncode or completed != expected or b'RESULT=0' not in lines:
        raise RuntimeError(f'Guest failed after {completed}. See {console}')


def verify_archive(path, storage=False, audio=False):
    with tarfile.open(path) as archive:
        member = archive.getmember('hotplug.json')
        if not member.isfile() or member.size > 1024 * 1024:
            raise ValueError('Expected a small hotplug.json file')
        result = json.load(archive.extractfile(member))
    if not all(result.get(mode) is True for mode in ('check', 'jit', 'aot')):
        raise ValueError('Incomplete QEMU tablet qualification')
    if 'test/qemu_hotplug.xl' not in result['cases'] or [r['mode'] for r in result['hotplug']] != ['jit', 'aot']:
        raise ValueError('Missing hotplug cases')
    if storage:
        disk = result.get('storage', {})
        if ([disk.get(key) for key in ('idVendor', 'idProduct', 'serial')] != ['46f4', '0001', 'XLANG-LAB-01']
                or 'examples/storage_inquiry.xl' not in result['cases']
                or 'examples/storage_inquiry.xl' not in result['sha256']):
            raise ValueError('Incomplete QEMU storage qualification')
    if audio:
        info = result.get('audio', {})
        if ([info.get(key) for key in ('product', 'idVendor', 'idProduct', 'serial', 'speed')]
                != ['QEMU USB Audio', '46f4', '0002', 'XLANG-ISO-01', '12']
                or 'test/qemu_audio.xl' not in result['cases'] or 'test/qemu_audio.xl' not in result['sha256']
                or result.get('isochronous') != {'endpoint': 1, 'packets': 8, 'bytesPerPacket': 192, 'bytes': 1536}):
            raise ValueError('Incomplete QEMU audio qualification')
    previous = result['device']
    for record in result['hotplug']:
        before, after = record['before'], record['after']
        if (record['requests'] != ['remove', 'replace'] or record['result'] != 'libusb QEMU disconnect and reconnect ok'
                or before != previous or before['busnum'] != after['busnum'] or before['devnum'] == after['devnum']):
            raise ValueError(f'Invalid tablet transition: {record}')
        for device in (before, after):
            if (device['product'], device['idVendor'], device['idProduct']) != ('QEMU USB Tablet', '0627', '0001'):
                raise ValueError('Expected a QEMU tablet')
        previous = after
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for switch in ('qemu', 'kernel', 'initrd', 'console', 'archive'):
        parser.add_argument('--' + switch, type=Path, required=True)
    parser.add_argument('--firmware', type=Path)
    parser.add_argument('--timeout', type=int, default=3600)
    parser.add_argument('--storage', action='store_true',
                        help='Attach read-only synthetic USB storage for a guest running --hotplug --storage')
    parser.add_argument('--audio', action='store_true',
                        help='Attach a USB audio device backed by a silent sink in a guest using --audio')
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error('--timeout must be positive')
    if args.console.resolve() == args.archive.resolve() or args.console.exists() or args.archive.exists():
        parser.error('Choose separate, new console and archive paths')
    # QEMU options use a doubled comma to escape a comma inside a file path.
    cmd = [args.qemu, '-machine', 'q35', '-accel', 'tcg,thread=multi', '-cpu', 'max',
           '-smp', '2', '-m', '4096', '-kernel', args.kernel, '-initrd', args.initrd,
           '-append', 'no_timer_check quiet console=ttyS0 rdinit=/debug panic=1 nokaslr',
           '-display', 'none', '-monitor', 'none', '-qmp', 'stdio', '-nic', 'none', '-no-reboot',
           '-chardev', 'file,id=tty,path=' + str(args.console).replace(',', ',,'),
           '-serial', 'chardev:tty', '-device', 'qemu-xhci,id=xhci',
           '-device', 'usb-tablet,id=tablet,bus=xhci.0,port=1', '-device', 'virtio-serial-pci',
           '-chardev', 'file,id=output,path=' + str(args.archive).replace(',', ',,'),
           '-device', 'virtserialport,chardev=output,name=output']
    if args.storage:
        cmd.extend(['-blockdev', 'driver=null-co,node-name=lab,size=16777216,read-only=on',
                    '-device', 'usb-storage,bus=xhci.0,drive=lab,serial=XLANG-LAB-01'])
    if args.audio:
        cmd.extend(['-audiodev', 'none,id=silent', '-device',
                    'usb-audio,id=audio,bus=xhci.0,port=3,audiodev=silent,serial=XLANG-ISO-01'])
    if args.firmware:
        cmd.extend(['-L', args.firmware])
    with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
        try:
            drive(process, args.console, args.timeout)
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
    verify_archive(args.archive, storage=args.storage, audio=args.audio)


if __name__ == '__main__':
    main()
