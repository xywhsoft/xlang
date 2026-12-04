"""Check native event contention or the fixture's device string cache access."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes
import hashlib
import json
import os
from pathlib import Path
import threading


def check_cached_string_aliases(library):
    """Use the Windows fixture's overlap assertion on one USB device and two references."""
    lib = ctypes.CDLL(str(library))
    pointer, integer, size = ctypes.c_void_p, ctypes.c_int, ctypes.c_size_t

    def bind(name, result, *args):
        func = getattr(lib, name)
        func.restype = result
        func.argtypes = args
        return func

    create = bind('xl_usb_create', pointer)
    dispose = bind('xl_usb_dispose', None, pointer)
    scan = bind('xl_usb_scan', None, pointer, ctypes.POINTER(pointer), ctypes.POINTER(size), ctypes.POINTER(integer))
    scan_at = bind('xl_usb_scan_at', pointer, pointer, pointer, size)
    free_scan = bind('xl_usb_scan_free', None, pointer)
    close = bind('xl_usb_ref_close', None, pointer)
    read = bind('xl_usb_ref_device_string', integer, pointer, integer, integer,
                ctypes.POINTER(pointer), ctypes.POINTER(size))
    free = bind('xl_usb_buffer_free', None, pointer)
    ctx, scan_list, count, status = create(), pointer(), size(), integer()
    if not ctx:
        raise RuntimeError('Could not allocate fixture USB context')
    refs = []
    start = threading.Barrier(2, timeout=4)
    queries = 20

    def read_many(reference):
        start.wait()
        for iteration in range(queries):
            result, used = pointer(), size()
            required = read(reference, 0, 7, ctypes.byref(result), ctypes.byref(used))
            try:
                assert required == 10 and used.value == 4 and result.value
                assert ctypes.string_at(result, used.value) == b'A\xe4\xb8\xad'
            finally:
                free(result)

    try:
        scan(ctx, ctypes.byref(scan_list), ctypes.byref(count), ctypes.byref(status))
        assert status.value == 0 and count.value == 2
        refs = [scan_at(ctx, scan_list, 1), scan_at(ctx, scan_list, 1)]
        assert all(refs)
        with ThreadPoolExecutor(max_workers=2) as executor:
            for task in [executor.submit(read_many, ref) for ref in refs]:
                task.result(timeout=10)
        return {'device_references': 2, 'parallel_workers': 2, 'utf8_reads': queries * 2}
    finally:
        for ref in refs:
            close(ref)
        free_scan(scan_list)
        dispose(ctx)


def check_event_threads(library):
    action = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p)
    lib = ctypes.CDLL(str(library))

    def bind(name, result, *arguments):
        func = getattr(lib, name)
        func.restype = result
        func.argtypes = arguments
        return func

    pointer, integer, timeout = ctypes.c_void_p, ctypes.c_int, ctypes.c_int64
    create = bind('xl_usb_create', pointer)
    dispose = bind('xl_usb_dispose', None, pointer)
    status = bind('xl_usb_status', integer, pointer)
    with_events = bind('xl_usb_with_event_lock', integer, pointer, integer, action, pointer)
    with_waiters = bind('xl_usb_with_waiters_lock', integer, pointer, action, pointer)
    is_active = bind('xl_usb_event_handler_active', integer, pointer)
    wait = bind('xl_usb_wait_for_event', integer, pointer, timeout)
    make_flag = bind('xl_usb_event_completion_create', pointer, pointer, integer)
    get_flag = bind('xl_usb_event_completion_get', integer, pointer)
    set_flag = bind('xl_usb_event_completion_set', integer, pointer, integer)
    drive_flag = bind('xl_usb_event_completion_handle_events', integer, pointer, timeout)
    close_flag = bind('xl_usb_event_completion_close', None, pointer)

    ctx = create()
    if status(ctx):
        dispose(ctx)
        raise RuntimeError('Could not initialize libusb')
    flag = make_flag(ctx, 0)
    if not flag:
        dispose(ctx)
        raise RuntimeError('Could not allocate completion flag')

    held, checking, release = threading.Event(), threading.Event(), threading.Event()
    results = {}

    @action
    def hold_events(_):
        held.set()
        if not release.wait(6):
            return -99
        return set_flag(flag, 1)

    @action
    def wait_for_release(_):
        results['flag_before_release'] = get_flag(flag)
        checking.set()
        return wait(ctx, 5_000_000)

    @action
    def unexpected(_):
        return -99

    @action
    def wait_for_timeout(_):
        return wait(ctx, 17_000)

    dispatcher = threading.Thread(
        target=lambda: results.update(event_scope=with_events(ctx, 0, hold_events, None)), daemon=True)
    waiter = threading.Thread(
        target=lambda: results.update(wait_notification=with_waiters(ctx, wait_for_release, None)), daemon=True)
    try:
        dispatcher.start()
        if not held.wait(4):
            raise RuntimeError('Event lock was never acquired')
        results['handler_active'] = is_active(ctx)
        results['try_lock_contended'] = with_events(ctx, 1, unexpected, None)
        waiter.start()
        if not checking.wait(4):
            raise RuntimeError('Waiters lock was never acquired')
        release.set()
        for thread in (dispatcher, waiter):
            thread.join(6)
            if thread.is_alive():
                raise RuntimeError('Event lock or wait did not finish')
        results['handler_after_release'] = is_active(ctx)
        results['completion_after_release'] = get_flag(flag)
        results['handle_completed'] = drive_flag(flag, 30_000)
        results['wait_timeout'] = with_waiters(ctx, wait_for_timeout, None)
        expected = {'handler_active': 1, 'try_lock_contended': -6, 'flag_before_release': 0,
                    'event_scope': 0, 'wait_notification': 0, 'handler_after_release': 0,
                    'completion_after_release': 1, 'handle_completed': 0, 'wait_timeout': 1}
        if results != expected:
            raise RuntimeError(f'Unexpected event statuses: {results}')
        return results
    finally:
        release.set()
        if not dispatcher.is_alive() and not waiter.is_alive():
            close_flag(flag)
            dispose(ctx)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--cached-string-fixture', action='store_true')
    args = parser.parse_args()
    native = args.package_root.resolve(strict=True) / 'libusb/native'
    windows = os.name == 'nt'
    if args.cached_string_fixture and not windows:
        parser.error('The pinned Linux backend does not expose cached device string queries')
    library = native / ('xlang_libusb.dll' if windows else 'libxlang_libusb.so')
    key = os.add_dll_directory(str(native)) if windows else None
    try:
        results = check_cached_string_aliases(library) if args.cached_string_fixture else check_event_threads(library)
    finally:
        if key:
            key.close()
    report = {'bridge_sha256': hashlib.sha256(library.read_bytes()).hexdigest(), 'statuses': results}
    serialized = json.dumps(report, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(serialized, encoding='utf-8')
    print(serialized, end='')


if __name__ == '__main__':
    main()
