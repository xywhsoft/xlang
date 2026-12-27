"""Windows SQLite AOT regression for TinyCC PE output. Never run generated images."""

import argparse
import ctypes as ct
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[1]
TCC = ROOT / "lib/tcc"
CALLBACK = ct.CFUNCTYPE(None, ct.c_void_p, ct.c_char_p)
FAULTS = ("header", "padding", "section", "flush", "seek", "checksum", "final-flush", "close")


def run(*args):
    return subprocess.run(args, cwd=ROOT, timeout=240, check=True, stdout=subprocess.PIPE).stdout.decode()


def build(work, cc):
    dll = work / "writer.dll"
    probe = work / "probe.exe"
    flags = [cc, "-std=c11", "-O0", "-D_CRT_SECURE_NO_WARNINGS", "-I" + str(TCC)]
    run(*flags, "-shared", "-DLIBTCC_AS_DLL", "-DCONFIG_TCC_STATIC", "-Ilib/lzma",
        "test/support/tcc_pe_faults.c", TCC / "tcctools.c", TCC / "tcc_builtin_vfs.c",
        TCC / "tcc_utf8_io.c", "lib/lzma/LzmaDec.c", "tools/tcc_empty_builtin_resources.c",
        "-lws2_32", "-o", dll)
    run(*flags, "-Wall", "-Wextra", "-Werror", "test/support/tcc_pe_short_write_probe.c", "-o", probe)
    return dll, probe


def writer(lib):
    state = ct.c_void_p
    string = ct.c_char_p
    lib.tcc_new.restype = state
    lib.tcc_delete.argtypes = [state]
    lib.tcc_delete.restype = None
    lib.tcc_set_error_func.argtypes = [state, state, CALLBACK]
    lib.tcc_set_error_func.restype = None
    lib.tcc_set_output_type.argtypes = [state, ct.c_int]
    for name in ("tcc_set_options", "tcc_add_include_path", "tcc_compile_string", "tcc_output_file"):
        getattr(lib, name).argtypes = [state, string]

    def emit(path, fault):
        messages = []
        callback = CALLBACK(lambda _, text: messages.append(text.decode("utf-8", "replace")))
        ctx = lib.tcc_new()
        if not ctx:
            raise RuntimeError("tcc_new failed")
        try:
            lib.tcc_set_error_func(ctx, None, callback)
            operations = (
                (lib.tcc_set_options, b"-nostdlib -Wl,-e,entry"),
                (lib.tcc_set_output_type, 2),  # TCC_OUTPUT_EXE
                (lib.tcc_add_include_path, str(TCC / "include").encode()),
                (lib.tcc_compile_string, b"volatile unsigned char data[8192]={7}; "
                                         b"void entry(void){data[0] ^= data[sizeof(data)-1];}"),
            )
            for operation, argument in operations:
                if operation(ctx, argument) or messages:
                    raise RuntimeError((operation.__name__, messages))
            with patch.dict(os.environ, XL_TEST_PE_IO=fault):
                status = lib.tcc_output_file(ctx, str(path).encode())
            return status, messages
        finally:
            lib.tcc_delete(ctx)

    return emit


def verify(dll, probe, work, lib):
    with patch.dict(os.environ, XL_TEST_PE_IO=""):
        pipe = run(probe, dll, TCC / "include", work / "normal.exe")
    if "tcc_output_file=-1; diagnostics=1" not in pipe:
        raise RuntimeError(pipe)
    emit = writer(lib)
    out = work / "中文 SQLite"
    out.mkdir()
    target = out / "结果.exe"
    # A collision with a sibling from another invocation must not consume it.
    other = out / f".tcc-{os.getpid()}-0.tmp"
    other.write_bytes(b"occupied")
    old = b"previous build"
    for exists in (False, True):
        if exists:
            target.write_bytes(old)
        errors = {}
        for fault in FAULTS:
            status, messages = emit(target, fault)
            if status != -1 or len(messages) != 1 or "could not write" not in messages[0]:
                raise RuntimeError((fault, status, messages))
            errors[fault] = messages[0]
            if set(out.iterdir()) != ({target, other} if exists else {other}):
                raise RuntimeError(f"{fault} left an unexpected file")
            if other.read_bytes() != b"occupied" or (exists and target.read_bytes() != old):
                raise RuntimeError(f"{fault} changed an existing file")
        if errors["section"] != errors["header"] or errors["section"] == errors["close"]:
            raise RuntimeError("close masked the earlier write error")

    # A real Windows sharing violation must leave both files unchanged.
    with target.open("rb") as locked:
        status, messages = emit(target, "")
        if status != -1 or len(messages) != 1 or locked.read() != old:
            raise RuntimeError(("locked", status, messages))
    if target.read_bytes() != old or set(out.iterdir()) != {target, other}:
        raise RuntimeError("failed publication changed the target or leaked temporary files")
    status, messages = emit(target, "")
    if status or messages or target.read_bytes()[:2] != b"MZ" or target.stat().st_size <= 8192:
        raise RuntimeError(("replace", status, messages))
    if set(out.iterdir()) != {target, other} or other.read_bytes() != b"occupied":
        raise RuntimeError("unexpected output after replacement")
    return dict(pipe=pipe.strip(), faults=FAULTS, freshAndExisting=2 * len(FAULTS),
                lockedTarget=True, replaced=True, output=hashlib.sha256(target.read_bytes()).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="gcc")
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("requires Windows x64")
    base = ROOT / "build/test"
    base.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=base, prefix="sqlite-pe-") as tmp:
        work = Path(tmp)
        dll, probe = build(work, args.cc)
        lib = ct.CDLL(str(dll))
        try:
            print(json.dumps(verify(dll, probe, work, lib)))
        finally:
            # No state or callback may outlive this test-only library.
            if not ct.windll.kernel32.FreeLibrary(ct.c_void_p(lib._handle)):
                raise ct.WinError()


if __name__ == "__main__":
    main()
