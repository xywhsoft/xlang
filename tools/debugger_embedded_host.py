"""Small cooperating xlc host for the DAP integration test."""
import ctypes as ct
from pathlib import Path
import sys


def run(library, name, script):
    api = ct.CDLL(str(Path(library).resolve()))
    def bind(function, result, *args):
        fn = getattr(api, function)
        fn.argtypes = args
        fn.restype = result
        return fn

    ptr, text, integer = ct.c_void_p, ct.c_char_p, ct.c_int
    context = bind("xlcCreateContext", ptr, ptr)(None)
    assert context
    try:
        assert bind("xlcSetDebugMode", integer, ptr, integer)(context, 1)
        assert bind("xlcAddSourceString", integer, ptr, text, text)(context, name.encode(), script.encode())
        if not bind("xlcRun", integer, ptr, integer, ptr)(context, 0, None):
            raise RuntimeError(bind("xlcGetLastError", text, ptr)(context))
    finally:
        bind("xlcDestroyContext", None, ptr)(context)


if __name__ == "__main__":
    run(*sys.argv[1:])
