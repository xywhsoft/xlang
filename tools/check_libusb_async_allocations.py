"""Inject asynchronous libusb allocation failures against a pinned SDK without opening a device."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from check_libusb_api import SDK, sha256

BINDING = Path(__file__).resolve().parents[1] / 'lib/bindings/libusb'
ALLOCATION_FAILURES = 23
MARKER = f'libusb async {ALLOCATION_FAILURES} allocation failures, owner refusal and submission rollback ok'


def verify(root, runtime, compiler, sanitize):
    package = root.resolve() / 'libusb'
    runtime = runtime.resolve()
    metadata = package / 'xlang.package.json'
    manifest = json.loads(metadata.read_bytes())
    windows = os.name == 'nt'
    platform = 'win_x64' if windows else 'linux_x64'
    if manifest['name'] != 'libusb' or manifest['native']['platform'] != platform:
        raise ValueError('Select a native libusb package for this platform')
    sdk, digest = SDK[platform]
    header = package / 'include/libusb.h'
    vendor = package / 'native' / ('libusb-1.0.dll' if windows else 'libusb-1.0.so.0')
    if sha256(header) != digest:
        raise ValueError('Unexpected libusb SDK header')
    abi = BINDING / 'include/libusb_async_abi.h'
    if sha256(package / 'include' / abi.name) != sha256(abi):
        raise ValueError('The package and bridge must have matching asynchronous transfer declarations')
    native = BINDING / 'native'
    unit = native / 'async_allocation_test.c'
    flags = ['-Wall', '-Wextra', '-Werror', '-O1' if sanitize else '-O2']
    if not windows:
        flags.extend(['-pthread', '-D_POSIX_C_SOURCE=200809L'])
    if sanitize:
        flags.extend(['-fsanitize=address,undefined', '-fno-omit-frame-pointer'])

    with tempfile.TemporaryDirectory(prefix='xlang-usb-faults-') as folder:
        work = Path(folder)
        library = work / vendor.name
        shutil.copyfile(vendor, library)
        if sha256(library) != sha256(vendor):
            raise ValueError('libusb changed while staging the test')
        environment = os.environ.copy()
        if not windows:
            environment['LD_LIBRARY_PATH'] = str(work)
        if sanitize:
            environment.update(ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
        exe = work / ('probe.exe' if windows else 'probe')
        subprocess.run([compiler, '-std=c11', *flags, '-isystem', header.parent, '-isystem', runtime,
                        unit, library, '-o', exe], check=True, timeout=600)
        output = subprocess.check_output([exe], cwd=work, env=environment, text=True, timeout=120)
        if output.strip() != MARKER:
            raise ValueError('Missing asynchronous allocation checks')

    inputs = [unit, native / 'libusb_async.c', native / 'libusb_internal.h', abi, header, vendor, metadata,
              runtime / '__xl_runtime/xrt_decl.h', Path(__file__), Path(__file__).with_name('check_libusb_api.py')]
    return dict(platform=platform, sdk=sdk, version=manifest['version'], allocationFailures=ALLOCATION_FAILURES,
                isoSnapshotReservation=True,
                ownerRefusal=True, submissionRollback=True, sanitizer=sanitize,
                scope='Real libusb transfer allocation. Simulated stream, DMA, submission and completion. No hardware.',
                inputsSha256={path.name: sha256(path) for path in inputs})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--runtime-include', type=Path, required=True)
    parser.add_argument('--compiler', default='gcc')
    parser.add_argument('--sanitize', action='store_true')
    parser.add_argument('--receipt', type=Path, required=True)
    args = parser.parse_args()
    result = verify(args.package_root, args.runtime_include, args.compiler, args.sanitize)
    args.receipt.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(result['platform'], result['sdk'], MARKER)


if __name__ == '__main__':
    main()
