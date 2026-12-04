"""Verify libusb default-context sharing, native reference balance and concurrent leases."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes
import json
import os
from pathlib import Path
import threading

from check_native_extlib import sha256


def verify(native, windows):
    bridge_path = native / ('xlang_libusb.dll' if windows else 'libxlang_libusb.so')
    bridge = ctypes.CDLL(str(bridge_path))
    upstream = ctypes.CDLL(str(native / ('libusb-1.0.dll' if windows else 'libusb-1.0.so.0')))
    pointer, integer = ctypes.c_void_p, ctypes.c_int

    def bind(library, name, result, *parameters):
        fn = getattr(library, name)
        fn.argtypes = parameters
        fn.restype = result
        return fn

    native_init = bind(upstream, 'libusb_init_context', integer, pointer, pointer, integer)
    native_exit = bind(upstream, 'libusb_exit', None, pointer)
    native_list = bind(upstream, 'libusb_get_device_list', ctypes.c_ssize_t, pointer,
                       ctypes.POINTER(pointer))
    native_free = bind(upstream, 'libusb_free_device_list', None, pointer, integer)
    allocate = bind(bridge, 'xl_usb_context_allocate', pointer)
    initialize = bind(bridge, 'xl_usb_init_default_prepared', integer, pointer, pointer, integer,
                      ctypes.POINTER(pointer))
    acquire = bind(bridge, 'xl_usb_acquire_default_context', pointer)
    dispose = bind(bridge, 'xl_usb_dispose', None, pointer)

    def enumerate_default():
        devices = pointer()
        try:
            assert native_list(None, ctypes.byref(devices)) >= 0
        finally:
            native_free(devices, 1)

    def open_default():
        candidate = allocate()
        assert candidate
        result = pointer()
        try:
            assert initialize(candidate, None, 0, ctypes.byref(result)) == 0
            assert result.value
            return result.value
        finally:
            if candidate != result.value:
                dispose(candidate)

    assert not acquire()
    assert native_init(None, None, 0) == 0
    try:
        anchor = open_default()
        try:
            # Keep both construction paths active while other threads acquire
            # and release the same managed default context.
            gate = threading.Barrier(4, timeout=10)

            def leases(index):
                gate.wait()
                for serial in range(32):
                    current = open_default() if serial % 2 == index % 2 else acquire()
                    try:
                        assert current == anchor
                    finally:
                        dispose(current)
                return 32

            with ThreadPoolExecutor(max_workers=4) as workers:
                operations = sum(workers.map(leases, range(4)))
        finally:
            dispose(anchor)
        assert not acquire()
        enumerate_default()
    finally:
        native_exit(None)

    native_log_level = 5
    class OptionValue(ctypes.Union):
        _fields_ = [('ival', integer), ('log', pointer)]

    class Option(ctypes.Structure):
        _fields_ = [('option', ctypes.c_uint), ('value', OptionValue)]

    invalid = Option(0, OptionValue(ival=native_log_level))
    # A stray native initialization reference would cause libusb to reuse
    # the default context and ignore this invalid option.
    assert native_init(None, ctypes.byref(invalid), 1) == -2
    return {'bridge_sha256': sha256(bridge_path), 'parallel_wrappers': operations,
            'caller_native_context_survived': True, 'native_init_exit_balanced': True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    native = args.package_root.resolve(strict=True) / 'libusb/native'
    windows = os.name == 'nt'
    if windows:
        with os.add_dll_directory(str(native)):
            report = verify(native, windows)
    else:
        report = verify(native, windows)
    result = json.dumps(report, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(result, encoding='utf-8')
    print(result, end='')


if __name__ == '__main__':
    main()
