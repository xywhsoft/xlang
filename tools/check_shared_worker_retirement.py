"""Block a Windows thread during FLS cleanup and check the real DLL unload gate."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys


ENTRY = """extern "startProbe" @no_raise func startProbe() as c_int

export "exercise_xrt" func exercise() as c_int
    return startProbe()
end
"""

# Run the delayed cleanup inside the test DLL. Use the host-side observation
# below to release it even when a regression incorrectly reports safe unload.
PROBE = r"""
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xrt_decl.h>

#ifndef FLS_OUT_OF_INDEXES
#define FLS_OUT_OF_INDEXES ((DWORD)0xffffffffu)
DWORD WINAPI FlsAlloc(VOID (WINAPI *)(PVOID));
BOOL WINAPI FlsFree(DWORD);
BOOL WINAPI FlsSetValue(DWORD, PVOID);
#endif

static DWORD key;
static HANDLE entering, leaving, signal;

static VOID WINAPI atExit(PVOID data)
{
    if (data) {
        SetEvent(entering);
        WaitForSingleObject(leaving, 15000);
    }
}

static int32 worker(ptr data)
{
    HANDLE process = GetCurrentProcess();
    if (!DuplicateHandle(process, GetCurrentThread(), process, &signal, SYNCHRONIZE, FALSE, 0)) return 1;
    return FlsSetValue(key, data) ? 17 : 2;
}

int startProbe(void)
{
    key = FlsAlloc(atExit);
    entering = CreateEventA(NULL, TRUE, FALSE, NULL);
    leaving = CreateEventA(NULL, TRUE, FALSE, NULL);
    if (key == FLS_OUT_OF_INDEXES || !entering || !leaving) return 1;
    xthread* thread = xrtThreadCreate(worker, entering, 0);
    if (!thread || xrtThreadWait(thread) != XWAIT_OK || xrtThreadExitCode(thread) != 17) return 2;
    xrtThreadDestroy(thread);
    if (WaitForSingleObject(entering, 5000) != WAIT_OBJECT_0) return 3;
    return WaitForSingleObject(signal, 0) == WAIT_TIMEOUT ? 0 : 4;
}

__declspec(dllexport) int release_worker(void)
{
    BOOL waiting = WaitForSingleObject(signal, 0) == WAIT_TIMEOUT;
    SetEvent(leaving);
    if (WaitForSingleObject(signal, 5000) != WAIT_OBJECT_0) return 5;
    if (!FlsFree(key)) return 6;
    CloseHandle(entering);
    CloseHandle(leaving);
    CloseHandle(signal);
    return waiting ? 0 : 7;
}
"""

OBSERVER = r"""
import _ctypes
import ctypes
from pathlib import Path

path = Path.cwd() / "consumer.dll"
dll = ctypes.CDLL(str(path))
loaded = ctypes.WinDLL("kernel32").GetModuleHandleW
loaded.argtypes = [ctypes.c_wchar_p]
loaded.restype = ctypes.c_void_p
assert dll.exercise_xrt() == 0
assert dll.xl_script_module_unit_checked() == 1
busy = dll.xl_script_runtime_retire_checked()
assert dll.release_worker() == 0
assert busy == 0, "unload approved while a worker was executing DLL code"
assert dll.xl_script_runtime_retire_checked() == 1
assert dll.xl_script_runtime_retire_checked() == 1
_ctypes.FreeLibrary(dll._handle)
assert not loaded(str(path))
print("retirement blocked until worker exit, retry and unload passed")
"""


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check(xl, out):
    if os.name != "nt":
        raise ValueError("Windows only")
    out.mkdir(parents=True, exist_ok=False)
    entry, probe = out / "test.xl", out / "probe.c"
    entry.write_text(ENTRY, encoding="utf8", newline="\n")
    probe.write_text(PROBE, encoding="utf8", newline="\n")
    image, inputs = out / "consumer.dll", out / "inputs.json"
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    subprocess.run([xl, "build", entry, probe, "--shared", "--input-report", inputs, "-o", image],
                   check=True, env=env, cwd=out, timeout=360)
    record = json.loads(inputs.read_bytes())
    paths = {Path(row["path"]).resolve(): row["sha256"] for row in record["files"]}
    if not record["complete"] or record["artifact"]["sha256"] != digest(image) or any(
            paths.get(source) != digest(source) for source in (entry, probe)):
        raise ValueError("unverified thread exit test inputs")
    run = subprocess.run([sys.executable, "-X", "faulthandler", "-c", OBSERVER], check=True,
                         env=env, cwd=out, timeout=35, stdout=subprocess.PIPE, text=True)
    report = dict(result=run.stdout.strip(), compiler=digest(xl), library=digest(xl.with_name("xlc.dll")),
                  probe=digest(probe), script=digest(entry), harness=digest(Path(__file__)),
                  image=digest(image), inputs=digest(inputs))
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")
    print(report["result"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve())
