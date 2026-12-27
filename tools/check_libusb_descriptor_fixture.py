"""Verify libusb descriptor, ownership and I/O paths with a deterministic backend."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from check_native_extlib import check_output, run, sha256
from libusb_storage_evidence import INQUIRY_SCENARIOS, INQUIRY_SOURCE


def check_storage(cli, clone, environ, deploy, timeout):
    source = clone / INQUIRY_SOURCE
    native = clone / 'native'
    exe = native / ('inquiry.exe' if os.name == 'nt' else 'inquiry')
    run([cli, 'check', source], environ, cli.parent, timeout)
    run([cli, 'build', source, '-o', exe], environ, cli.parent, timeout)
    outcomes = {}
    for scenario, (phase, error) in INQUIRY_SCENARIOS.items():
        # The mock is the only device with an address outside the USB range.
        target = dict(XLANG_QEMU_STORAGE='XLANG-LAB-01', XLANG_USB_BUS='8',
                      XLANG_USB_ADDRESS='254', XLANG_LIBUSB_FIXTURE_INQUIRY=scenario)
        for mode, command, config, cwd in (('jit', [cli, 'run', source], environ, cli.parent),
                                            ('aot', [exe], deploy, native)):
            result = subprocess.run(command, env=dict(config, **target), cwd=cwd,
                                    capture_output=True, timeout=timeout)
            output = result.stdout.decode('utf-8', 'replace').splitlines()
            lines = result.stderr.decode('utf-8', 'replace').splitlines()
            expected = [] if error else ['QEMU storage inquiry verified, 36 bytes']
            released = f'storage fixture released after {phase}'
            if (result.returncode != int(error is not None) or output != expected or
                    lines.count(released) != 1 or
                    (error and f'uncaught xlang error: RuntimeError: {error}' not in lines) or
                    (not error and lines != [released])):
                raise RuntimeError(f'USB storage {mode} {scenario} returned {result.returncode}, '
                                   f'stdout={output[:2]}, stderr={lines[:3]}')
        outcomes[scenario] = dict(releasedAfter=phase, error=error)
    return dict(case=INQUIRY_SOURCE, scope='simulated-usb', sha256=sha256(source),
                check=True, jit=True, aot=True, scenarios=outcomes)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--timeout', type=int, default=90)
    parser.add_argument('--jobs', type=int, default=1)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    cli = args.cli.resolve(strict=True)
    package = args.package_root.resolve(strict=True) / 'libusb'
    windows = os.name == 'nt'
    vendor = 'libusb-1.0.dll' if windows else 'libusb-1.0.so.0'
    bridge = 'xlang_libusb.dll' if windows else 'libxlang_libusb.so'
    linker = ['-static-libgcc'] if windows else ['-fPIC', f'-Wl,-soname,{vendor}']
    metadata = json.loads((package / 'xlang.package.json').read_bytes())
    if windows and metadata['native'].get('transferBufferAllocator') == 'ucrtbase.dll':
        linker.append('-DXL_USB_FIXTURE_UCRT')
    with tempfile.TemporaryDirectory(prefix='xlang-libusb-fixture-') as root:
        work = Path(root)
        clone = shutil.copytree(package, work / 'libusb')
        native = clone / 'native'
        backend = clone / 'test/descriptor_fixture.c'
        cases = {'test/descriptor_lifetime.xl': 'libusb descriptor fixture ok'}
        if (clone / 'src/sync_io.xl').is_file():
            cases.update({'test/synchronous.xl': 'libusb synchronous fixture ok',
                          'examples/synchronous.xl': 'libusb synchronous example ok'})
        if (clone / 'test/native_synchronous.xl').is_file():
            cases['test/native_synchronous.xl'] = 'libusb native synchronous fixture ok'
        if (clone / 'src/async_io.xl').is_file():
            cases.update({'test/asynchronous.xl': 'libusb asynchronous fixture ok',
                          'examples/asynchronous.xl': 'libusb asynchronous example ok'})
        if (clone / 'test/async_reuse.xl').is_file():
            cases['test/async_reuse.xl'] = 'libusb asynchronous reuse fixture ok'
        if (clone / 'test/async_wait.xl').is_file():
            cases.update({'test/async_wait.xl': 'libusb transfer wait ok',
                          'test/async_wait_callbacks.xl': 'libusb wait callbacks ok',
                          'examples/descriptor_deadline.xl': 'USB descriptor type 1'})
        if (clone / 'test/native_transfer.xl').is_file():
            cases['test/native_transfer.xl'] = 'libusb native transfer fixture ok'
        if (clone / 'src/events.xl').is_file():
            arrivals = ['USB event 1 at 8:9', 'USB event 1 at 8:10']
            changes = ['USB event 1 at 8:10', 'USB event 2 at 8:10'] * 10
            cases.update({'test/hotplug.xl': 'libusb hotplug fixture ok',
                          'examples/hotplug.xl': '\n'.join(arrivals + changes)})
        if (clone / 'test/event_locks.xl').is_file():
            cases.update({'test/event_locks.xl': 'libusb event locks ok',
                          'test/poll_notifiers.xl': 'libusb poll notifier fixture ok',
                          'test/event_completion.xl': 'libusb event completion fixture ok'})
        if (clone / 'test/event_timeouts.xl').is_file():
            cases['test/event_timeouts.xl'] = 'libusb event timeout fixture ok'
        supplemental = (clone / 'src/supplemental_descriptors.xl').is_file()
        environ = {**os.environ, 'XLANG_PACKAGE_PATH': str(work),
                   'XLANG_USB_BUS': '8', 'XLANG_USB_ADDRESS': '10'}
        environ.pop('XLANG_LIBUSB_FIXTURE_INQUIRY', None)
        environ.pop('XLANG_QEMU_STORAGE', None)
        libraries = []
        if supplemental:
            lines = ['BOS length 93, capabilities 7']
            lines.extend(f'Capability {kind}, payload bytes {size}' for kind, size in
                         ((2, 4), (3, 7), (10, 17), (4, 17), (5, 20), (127, 2), (1, 0)))
            cases.update({'test/bos_fixture.xl': 'libusb supplemental descriptor fixture ok',
                          'examples/bos.xl': '\n'.join(lines)})
            real = work / ('upstream-libusb.dll' if windows else 'upstream-libusb.so')
            shutil.copy2(native / vendor, real)
            environ['XLANG_LIBUSB_FIXTURE_UPSTREAM'] = str(real)
            if not windows:
                libraries.append('-ldl')
        device_queries = (clone / 'test/device_query_fixture.xl').is_file()
        if device_queries:
            cases.update({'test/device_query_fixture.xl': 'libusb device query fixture ok',
                          'examples/device_queries.xl': 'USB 8:9 has no parent\nUSB 8:10 parent 8:9'})
        if (clone / 'test/advanced_io_fixture.xl').is_file():
            environ['XLANG_USB_INTERFACE'] = '2'
            cases.update({'test/advanced_io_fixture.xl': 'libusb advanced I/O fixture ok',
                          'examples/bulk_streams.xl': 'USB stream 1 status 0, received 3 bytes'})
        if (clone / 'test/context_options_fixture.xl').is_file():
            environ['XLANG_USB_SYSTEM_HANDLE_WIDTH'] = '64' if windows else '32'
            cases['test/context_options_fixture.xl'] = 'libusb context options fixture ok'
        logging = (clone / 'test/logging_fixture.xl').is_file()
        if logging:
            cases['test/logging_fixture.xl'] = 'libusb logging fixture ok'
        if (clone / 'test/default_context_fixture.xl').is_file():
            cases['test/default_context_fixture.xl'] = 'libusb default context fixture ok'
        run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared', *linker,
             '-isystem', clone / 'include', backend, *libraries, '-o', native / vendor],
            os.environ, work, args.timeout)
        deploy = environ.copy()
        deploy.pop('XLANG_PACKAGE_PATH', None)
        deploy['PATH' if windows else 'LD_LIBRARY_PATH'] = str(native)

        def check_case(item):
            index, (case, expected) = item
            source = clone / case
            run([cli, 'check', source], environ, cli.parent, args.timeout)
            check_output([cli, 'run', source], environ, cli.parent, expected, args.timeout)
            executable = native / (f'fixture-{index}.exe' if windows else f'fixture-{index}')
            run([cli, 'build', source, '-o', executable], environ, cli.parent, args.timeout)
            check_output([executable], deploy, native, expected, args.timeout)

        with ThreadPoolExecutor(max_workers=args.jobs) as executor:
            list(executor.map(check_case, enumerate(cases.items())))

        report = {'bridge_sha256': sha256(native / bridge),
                  'original_vendor_sha256': sha256(package / 'native' / vendor),
                  'fixture_vendor_sha256': sha256(native / vendor),
                  'header_sha256': sha256(clone / 'include/libusb.h'),
                  'source_sha256': {backend.relative_to(clone).as_posix(): sha256(backend),
                                    **{case: sha256(clone / case) for case in cases}},
                  'cases': list(cases),
                  'check': True, 'jit': True, 'aot': True}
        storage = clone / 'test/storage_fixture.h'
        if storage.is_file():
            report['storageInquiry'] = check_storage(cli, clone, environ, deploy, args.timeout)
            for path in (storage, clone / report['storageInquiry']['case']):
                report['source_sha256'][path.relative_to(clone).as_posix()] = sha256(path)
        if supplemental:
            report['decoder_vendor_sha256'] = sha256(real)
        if device_queries and windows:
            thread_probe = Path(__file__).with_name('check_libusb_event_threads.py')
            output = run([sys.executable, thread_probe, '--package-root', work, '--cached-string-fixture'],
                         {**environ, 'XLANG_LIBUSB_FIXTURE_STRING_DELAY': '1'}, work, args.timeout)
            report['cached_string_thread_aliases'] = json.loads(output)
        if logging:
            log_probe = Path(__file__).with_name('check_libusb_logging_threads.py')
            output = run([sys.executable, log_probe, '--native-directory', native],
                         environ, work, args.timeout)
            report['logging_threads'] = json.loads(output)
    result = json.dumps(report, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(result, encoding='utf-8')
    print(result, end='')


if __name__ == '__main__':
    main()
