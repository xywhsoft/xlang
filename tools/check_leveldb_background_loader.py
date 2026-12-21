"""Verify that LevelDB keeps native background callback code loaded."""

import _ctypes
import argparse
from contextlib import nullcontext
import ctypes
import json
import os
from pathlib import Path
import tempfile
import threading

from check_native_extlib import sha256


Pointer = ctypes.c_void_p
Retain = ctypes.CFUNCTYPE(ctypes.c_bool, Pointer)
Work = ctypes.CFUNCTYPE(None, Pointer, Pointer)


class OwnershipRef(ctypes.Structure):
    _fields_ = [('data', Pointer), ('ops', Pointer)]


class Owner(ctypes.Structure):
    _fields_ = [('reference', OwnershipRef), ('hold', Retain), ('drop', Retain)]


def check_resident(bridge, windows):
    if windows:
        get_module = ctypes.windll.kernel32.GetModuleHandleW
        get_module.argtypes = [ctypes.c_wchar_p]
        get_module.restype = Pointer
        if not get_module(bridge.name):
            raise RuntimeError(f'LevelDB unloaded {bridge.name} while worker code must remain resident')
    else:
        resident = ctypes.CDLL(str(bridge), mode=os.RTLD_NOLOAD | os.RTLD_NOW)
        _ctypes.dlclose(resident._handle)


def exercise_database(bridge, vendor, windows):
    library = ctypes.CDLL(str(bridge))
    pointer, text, size, integer = ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_int

    def method(name, result, *args):
        call = getattr(library, 'xl_leveldb_' + name)
        call.argtypes = list(args)
        call.restype = result
        return call

    create = method('open', pointer, text, integer, integer, integer)
    valid = method('valid', integer, pointer)
    put = method('put', pointer, pointer, text, size, text, size)
    compact = method('compact', None, pointer, text, size, text, size, integer, integer)
    close = method('close', None, pointer)
    with tempfile.TemporaryDirectory(prefix='leveldb-loader-') as directory:
        db = create(str(Path(directory) / 'sample').encode(), 1, 1, 0)
        try:
            if not valid(db) or put(db, b'key', 3, b'value', 5):
                raise RuntimeError('Unable to populate the scheduler fixture')
            compact(db, b'', 0, b'', 0, 0, 0)
        finally:
            close(db)
    check_resident(vendor, windows)
    unload = _ctypes.FreeLibrary if windows else _ctypes.dlclose
    unload(library._handle)
    check_resident(vendor, windows)


def exercise(bridge, windows):
    library = ctypes.CDLL(str(bridge))
    schedule = library.xl_leveldb_env_schedule
    start = library.xl_leveldb_env_start_thread
    for submit in (schedule, start):
        submit.argtypes = [Pointer, Work, Pointer, ctypes.POINTER(Owner)]
        submit.restype = ctypes.c_int

    token = ctypes.c_int()
    address = ctypes.addressof(token)
    entered = [threading.Event(), threading.Event()]
    release = threading.Event()
    dropped = threading.Event()
    guard = threading.Lock()
    retained = []
    released = []
    executed = []

    @Retain
    def reject(reference):
        return False

    @Retain
    def hold(reference):
        with guard:
            retained.append(reference)
        return True

    @Retain
    def drop(reference):
        with guard:
            released.append(reference)
            if len(released) == 2:
                dropped.set()
        return True

    @Work
    def work(argument, context):
        index = context - 1
        entered[index].set()
        if release.wait(30):
            with guard:
                executed.append((context, argument))

    refused = Owner(OwnershipRef(address, None), reject, drop)
    if schedule(None, work, 1, ctypes.byref(refused)) == 0:
        raise RuntimeError('A failed callback retain was accepted')
    owner = Owner(OwnershipRef(address, None), hold, drop)
    if schedule(address, work, 1, ctypes.byref(owner)) != 0:
        raise RuntimeError('Schedule rejected the callback')
    if start(None, work, 2, ctypes.byref(owner)) != 0:
        raise RuntimeError('StartThread rejected the callback')
    try:
        if not all(event.wait(15) for event in entered):
            raise RuntimeError('One or more callbacks did not start')
        unload = _ctypes.FreeLibrary if windows else _ctypes.dlclose
        unload(library._handle)
        check_resident(bridge, windows)
    finally:
        release.set()
    if not dropped.wait(15):
        raise RuntimeError('One or more callbacks did not release their owner')
    with guard:
        if executed not in ([(1, address), (2, None)], [(2, None), (1, address)]):
            raise RuntimeError(f'Unexpected callback arguments or delivery count: {executed!r}')
        if retained != [address, address] or released != [address, address]:
            raise RuntimeError('Callback owner was not retained and released exactly once per task')


def exercise_tracked(bridge, windows):
    library = ctypes.CDLL(str(bridge))
    submit = library.xl_leveldb_env_submit_tracked
    submit.argtypes = [Pointer, ctypes.c_int, Pointer, Work, Pointer, ctypes.POINTER(Owner)]
    submit.restype = Pointer
    wait = library.xl_leveldb_work_wait
    wait.argtypes = [Pointer, ctypes.c_int]
    wait.restype = ctypes.c_int
    close = library.xl_leveldb_work_close
    close.argtypes = [Pointer]
    close.restype = None

    dropping = threading.Event()
    release = threading.Event()
    calls = []

    @Retain
    def reject(reference):
        return False

    @Retain
    def hold(reference):
        calls.append(('hold', reference))
        return True

    @Work
    def work(argument, context):
        calls.append(('work', argument, context))

    @Retain
    def drop(reference):
        dropping.set()
        if release.wait(30):
            calls.append(('drop', reference))
        return True

    refused = Owner(OwnershipRef(1, None), reject, drop)
    owner = Owner(OwnershipRef(1, None), hold, drop)
    if wait(None, 0) != -1:
        raise RuntimeError('Null ticket accepted')
    close(None)
    for dedicated in (0, 1):
        if submit(None, dedicated, 2, work, 3, ctypes.byref(refused)):
            raise RuntimeError('Tracked work accepted a failed retain')
        ticket = submit(None, dedicated, 2, work, 3, ctypes.byref(owner))
        if not ticket:
            raise RuntimeError('Could not submit tracked work')
        try:
            try:
                if not dropping.wait(15):
                    raise RuntimeError('Tracked work did not start releasing its closure')
                if wait(ticket, -1) != -1 or wait(ticket, 0) != 0 or wait(ticket, 1) != 0:
                    raise RuntimeError('Completion published before closure release')
            finally:
                release.set()
            if wait(ticket, 15000) != 1 or wait(ticket, 0) != 1:
                raise RuntimeError('Missing or transient completion after closure release')
            if calls != [('hold', 1), ('work', 2, 3), ('drop', 1)]:
                raise RuntimeError('Tracked work ownership or callback order mismatch')
        finally:
            close(ticket)
        dropping.clear()
        release.clear()
        calls.clear()
    unload = _ctypes.FreeLibrary if windows else _ctypes.dlclose
    unload(library._handle)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', required=True, type=Path)
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    windows = os.name == 'nt'
    native = args.package_root.resolve(strict=True) / 'leveldb/native'
    bridge = native / ('xlang_leveldb_sst.dll' if windows else 'libxlang_leveldb_sst.so')
    database = native / ('xlang_leveldb.dll' if windows else 'libxlang_leveldb.so')
    vendor = native / ('libleveldb.dll' if windows else 'libleveldb.so.1d')
    with os.add_dll_directory(str(native)) if windows else nullcontext():
        # Run this first. The explicit scheduling path also pins the vendor.
        exercise_database(database, vendor, windows)
        exercise(bridge, windows)
        exercise_tracked(bridge, windows)
    receipt = json.dumps({'bridge_sha256': sha256(bridge), 'schedule': True, 'start_thread': True,
                          'retained_after_unload': True, 'owner_lifetime': True, 'tracked_after_drop': True,
                          'database_sha256': sha256(database), 'vendor_sha256': sha256(vendor),
                          'database_scheduler_resident': True}, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(receipt, encoding='utf-8')
    print(receipt, end='')


if __name__ == '__main__':
    main()
