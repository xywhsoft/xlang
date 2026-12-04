"""Check that libusb retains a callback snapshot during concurrent replacement."""

import argparse
import ctypes
import json
import os
from pathlib import Path
import threading


pointer = ctypes.c_void_p
integer = ctypes.c_int
callback = ctypes.CFUNCTYPE(integer, pointer, integer, pointer, pointer)
ownership = ctypes.CFUNCTYPE(ctypes.c_bool, pointer)


class Owner(ctypes.Structure):
    _fields_ = [('data', pointer), ('ops', pointer),
                ('hold', ownership), ('drop', ownership)]


def verify(native_dir):
    windows = os.name == 'nt'
    bridge = ctypes.CDLL(str(native_dir / ('xlang_libusb.dll' if windows else 'libxlang_libusb.so')))
    vendor = ctypes.CDLL(str(native_dir / ('libusb-1.0.dll' if windows else 'libusb-1.0.so.0')))

    def bind(library, name, result, *arguments):
        function = getattr(library, name)
        function.argtypes = arguments
        function.restype = result
        return function

    create = bind(bridge, 'xl_usb_create', pointer)
    dispose = bind(bridge, 'xl_usb_dispose', None, pointer)
    context_status = bind(bridge, 'xl_usb_status', integer, pointer)
    set_level = bind(bridge, 'xl_usb_set_log_level', integer, pointer, integer)
    set_callback = bind(bridge, 'xl_usb_set_log_callback', integer, pointer, integer,
                        callback, pointer, ctypes.POINTER(Owner))
    emit = bind(vendor, 'xl_usb_fixture_log', None)
    entered = threading.Event()
    finished = threading.Event()
    dropped = threading.Event()
    old_messages = []
    new_messages = []
    owner_calls = []

    @ownership
    def hold(data):
        owner_calls.append(('hold', data))
        return data != 3

    @ownership
    def drop(data):
        owner_calls.append(('drop', data))
        if data == 1:
            dropped.set()
        return True

    @callback
    def original(context, level, message, _):
        old_messages.append((context is None, level, ctypes.string_at(message)))
        if context is not None:
            entered.set()
            return 0 if finished.wait(8) else -99
        return 0

    @callback
    def replacement(context, level, message, _):
        new_messages.append((context is None, level, ctypes.string_at(message)))
        return 0

    before = Owner(1, None, hold, drop)
    after = Owner(2, None, hold, drop)
    fail_hold = Owner(3, None, hold, drop)
    worker = threading.Thread(target=emit, daemon=True)
    context = create()
    assert context and context_status(context) == 0
    try:
        assert set_level(context, 2) == 0
        assert set_callback(context, 3, original, None, ctypes.byref(before)) == 0
        worker.start()
        assert entered.wait(8)
        assert set_callback(context, 3, replacement, None, ctypes.byref(after)) == 0
        assert set_callback(context, 3, replacement, None, ctypes.byref(fail_hold)) == -99
        assert not dropped.is_set()
        finished.set()
        worker.join(8)
        assert not worker.is_alive() and dropped.is_set()
        emit()
        expected = [(True, 2, b'fixture worker log'), (False, 2, b'fixture worker log')]
        assert old_messages == new_messages == expected
        assert owner_calls == [('hold', 1), ('hold', 2), ('hold', 3), ('drop', 1)]
    finally:
        finished.set()
        if worker.ident:
            worker.join(8)
        try:
            assert not worker.is_alive()
            dispose(context)
        finally:
            assert set_callback(None, 1, callback(), None, None) == 0
    assert owner_calls[-1] == ('drop', 2)
    return {'concurrent_replacement': True, 'hold_failure_preserved_registration': True,
            'old_dispatches': len(old_messages), 'new_dispatches': len(new_messages)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--native-directory', type=Path, required=True)
    native = parser.parse_args().native_directory.resolve(strict=True)
    if os.name == 'nt':
        with os.add_dll_directory(str(native)):
            result = verify(native)
    else:
        result = verify(native)
    print(json.dumps(result))


if __name__ == '__main__':
    main()
