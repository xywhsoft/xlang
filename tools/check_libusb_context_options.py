"""Check libusb locale concurrency and system-handle rejection on the native ABI."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes
import json
import os
from pathlib import Path

from check_native_extlib import sha256


def verify(bridge_path, windows):
    bridge = ctypes.CDLL(str(bridge_path))

    def bind(name, result, *parameters):
        function = getattr(bridge, name)
        function.argtypes = parameters
        function.restype = result
        return function

    ptr = ctypes.c_void_p
    integer = ctypes.c_int
    create = bind('xl_usb_create', ptr)
    dispose = bind('xl_usb_dispose', None, ptr)
    context_status = bind('xl_usb_status', integer, ptr)
    allocate = bind('xl_usb_device_allocate', ptr)
    close_device = bind('xl_usb_device_close', None, ptr)
    wrap = bind('xl_usb_wrap_sys_device_prepared', integer, ptr, ptr, ctypes.c_ssize_t)
    set_locale = bind('xl_usb_set_locale', integer, ctypes.c_char_p)
    message = bind('xl_usb_error_message', ctypes.c_char_p, integer)

    locales = (b'en', b'de', b'fr', b'ru')
    translations = set()
    for locale in locales:
        assert set_locale(locale) == 0
        translations.add(message(-7).decode('utf-8'))
    assert len(translations) == len(locales)

    def read_translations(locale):
        for _ in range(200):
            assert set_locale(locale) == 0
            assert message(-7).decode('utf-8') in translations
        return 200

    with ThreadPoolExecutor(len(locales)) as workers:
        calls = sum(workers.map(read_translations, locales))
    assert set_locale(b'en') == 0

    context = create()
    descriptor = None
    try:
        assert context and context_status(context) == 0
        if not windows:
            descriptor = os.open('/dev/null', os.O_RDONLY)
        try:
            device = allocate()
            assert device
            try:
                wrapped = wrap(device, context, descriptor if descriptor is not None else 0x100000025)
                assert wrapped < 0
                if windows:
                    assert wrapped == -12
            finally:
                close_device(device)
            if descriptor is not None:
                os.fstat(descriptor)
        finally:
            if descriptor is not None:
                os.close(descriptor)
    finally:
        dispose(context)

    return {'bridge_sha256': sha256(bridge_path),
            'parallel_locale_read_pairs': calls,
            'distinct_utf8_translations': len(translations),
            'non_usb_handle_status': wrapped,
            'caller_descriptor_remained_open': True if descriptor is not None else None}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    windows = os.name == 'nt'
    native = args.package_root.resolve(strict=True) / 'libusb/native'
    bridge = native / ('xlang_libusb.dll' if windows else 'libxlang_libusb.so')
    if windows:
        with os.add_dll_directory(str(native)):
            report = verify(bridge, windows)
    else:
        report = verify(bridge, windows)
    result = json.dumps(report, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(result, encoding='utf-8')
    print(result, end='')


if __name__ == '__main__':
    main()
