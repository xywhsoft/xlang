"""Run a hidden IDE task and keep its language server and compiler in the same Windows job."""

from contextlib import contextmanager
import subprocess
import sys
from tempfile import TemporaryDirectory, TemporaryFile
import time


# Do not start the IDE until job assignment succeeds. The launcher also gives
# the parent a process to wait on that never owns the GUI or its graphics state.
_LAUNCH = """
import subprocess, sys
if sys.stdin.buffer.read(1) != b'1':
    sys.exit(1)
result = subprocess.run(sys.argv[1:], stdin=subprocess.DEVNULL,
                        creationflags=subprocess.CREATE_NO_WINDOW)
sys.exit(result.returncode)
"""


@contextmanager
def task_workspace(parent):
    """Reclaim an owned task folder even when Windows releases handles asynchronously."""
    work = TemporaryDirectory(dir=parent, prefix="task-")
    try:
        yield work.name
    finally:
        deadline = time.monotonic() + 10
        while True:
            try:
                work.cleanup()
                break
            except OSError as exc:
                if getattr(exc, "winerror", None) not in (5, 32, 33, 145) or time.monotonic() >= deadline:
                    raise
                time.sleep(.05)


def _new_job():
    import ctypes as c
    from ctypes import wintypes as w

    # JOBOBJECT_EXTENDED_LIMIT_INFORMATION contains the basic limits,
    # six IO counters and four SIZE_T values.
    class BasicLimits(c.Structure):
        _fields_ = [("processTime", c.c_int64), ("jobTime", c.c_int64),
                    ("flags", w.DWORD), ("minWorkingSet", c.c_size_t),
                    ("maxWorkingSet", c.c_size_t), ("maxProcesses", w.DWORD),
                    ("affinity", c.c_size_t), ("priority", w.DWORD), ("scheduling", w.DWORD)]

    class ExtendedLimits(c.Structure):
        _fields_ = [("basic", BasicLimits), ("io", c.c_uint64 * 6), ("memory", c.c_size_t * 4)]

    kernel = c.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.argtypes = [w.LPVOID, w.LPCWSTR]
    kernel.CreateJobObjectW.restype = w.HANDLE
    kernel.SetInformationJobObject.argtypes = [w.HANDLE, c.c_int, w.LPVOID, w.DWORD]
    kernel.AssignProcessToJobObject.argtypes = [w.HANDLE, w.HANDLE]
    kernel.CloseHandle.argtypes = [w.HANDLE]
    limits = ExtendedLimits()
    limits.basic.flags = 0x2000  # JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
    job = kernel.CreateJobObjectW(None, None)
    if not job:
        raise c.WinError(c.get_last_error())
    if not kernel.SetInformationJobObject(job, 9, c.byref(limits), c.sizeof(limits)):
        error = c.WinError(c.get_last_error())
        kernel.CloseHandle(job)
        raise error
    return kernel, job


def run_hidden(args, *, cwd, env, timeout):
    """Close the private job on success, timeout or cancellation. Never target processes by name."""
    import ctypes as c

    # A grandchild holding a pipe open can otherwise prevent communicate()
    # from returning after a timeout. Only read captured files after exit.
    with TemporaryFile(dir=cwd) as stdout, TemporaryFile(dir=cwd) as stderr:
        kernel, job = _new_job()
        launcher = None
        try:
            launcher = subprocess.Popen(
                [sys.executable, "-I", "-S", "-c", _LAUNCH, *args], cwd=cwd, env=env,
                stdin=subprocess.PIPE, stdout=stdout, stderr=stderr, creationflags=subprocess.CREATE_NO_WINDOW)
            if not kernel.AssignProcessToJobObject(job, int(launcher._handle)):
                raise c.WinError(c.get_last_error())
            launcher.stdin.write(b"1")
            launcher.stdin.close()
            try:
                code = launcher.wait(timeout)
            except subprocess.TimeoutExpired:
                raise subprocess.TimeoutExpired(args, timeout) from None
        finally:
            kernel.CloseHandle(job)
            if launcher is not None:
                if not launcher.stdin.closed:
                    launcher.stdin.close()
                launcher.wait(timeout=10)
        stdout.seek(0)
        stderr.seek(0)
        return subprocess.CompletedProcess(args, code, stdout.read(), stderr.read())
