"""Measure the difference between xlang thread completion and Windows thread exit.

Only the diagnostic copy of cipher_owner duplicates a thread handle. By default
it joins each worker before teardown. With --retirement the host keeps those
handles without joining, then checks the Windows exit signals immediately
after terminal retirement. The normal shared-module tests remain independent,
use the unmodified contract and never retry a failure.
"""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from check_xjwt import sha256
from check_xrudp import CONTRACTS, PACKAGE, check_installed
from check_xrt_shared_consumer import EXERCISE_OK, shared_entry
from check_xhttp_policy import artifacts


# Each call runs a single worker. A duplicate with SYNCHRONIZE access stays
# valid even if the language drops its final reference to the thread object.
PROBE = """#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static HANDLE observed;
static int mask;

int probeCapture(void) {
    HANDLE process = GetCurrentProcess();
    if (observed) return 0;
    mask = 0;
    return DuplicateHandle(process, GetCurrentThread(), process, &observed,
                           SYNCHRONIZE, FALSE, 0) != 0;
}
int probeObserve(int stage) {
    DWORD result = WaitForSingleObject(observed, 0);
    if (result == WAIT_TIMEOUT) mask |= stage;
    return result == WAIT_OBJECT_0 || result == WAIT_TIMEOUT;
}
int probeJoin(void) {
    if (!observed || !probeObserve(4)) return -1;
    if (WaitForSingleObject(observed, 5000) != WAIT_OBJECT_0 || !CloseHandle(observed)) return -1;
    observed = NULL;
    return mask;
}
"""

# Use a plain host export so no language entry is needed after retirement.
TRANSFER = """
__declspec(dllexport) int take_observation(HANDLE* signal) {
    if (!signal || !observed || !probeObserve(4)) return -1;
    *signal = observed;
    observed = NULL;
    return mask;
}
"""


HOOKS = """extern "probeCapture" @no_raise func captureWorker() as c_int
extern "probeObserve" @no_raise func observeWorker(c_int stage) as c_int
extern "probeJoin" @no_raise func finishWorker() as c_int

export "join_observed_worker" func finishObservation() as c_int
    return finishWorker()
end

"""

OBSERVER = f"EXERCISE_OK = {EXERCISE_OK}\n" + r"""
import _ctypes
import ctypes
import json
from pathlib import Path
import sys

batches, repeats, retirement = map(int, sys.argv[1:4])
work = Path.cwd()
image = work / "consumer.dll"
provider = work / "xrudp_native.dll"
kernel = ctypes.WinDLL("kernel32")
wait = kernel.WaitForSingleObject
wait.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
wait.restype = ctypes.c_uint32
close = kernel.CloseHandle
close.argtypes = [ctypes.c_void_p]
close.restype = ctypes.c_int
loaded = kernel.GetModuleHandleW
loaded.argtypes = [ctypes.c_wchar_p]
loaded.restype = ctypes.c_void_p
runs = []
for batch in range(batches):
    assert not loaded(str(image)) and not loaded(str(provider))
    module = ctypes.CDLL(str(image))
    assert loaded(str(image)) and bool(loaded(str(provider))) == provider.is_file()
    handles = []
    if retirement:
        take = module.take_observation
        take.argtypes = [ctypes.POINTER(ctypes.c_void_p)]
        take.restype = ctypes.c_int
    for i in range(repeats):
        assert module.exercise_xrt() == EXERCISE_OK
        if retirement:
            signal = ctypes.c_void_p()
            mask = take(ctypes.byref(signal))
            assert signal.value
            handles.append(signal)
        else:
            mask = module.join_observed_worker()
        assert mask in (0, 1, 3, 7)
        runs.append(mask)
    assert module.xl_script_module_unit_checked() == 1
    assert module.xl_script_runtime_retire_checked() == 1
    # Read every signal at zero timeout before closing any handle or
    # invoking the idempotence check. Never unload on a partial pass.
    signals = [wait(handle, 0) for handle in handles]
    for handle in handles:
        assert close(handle)
    assert all(code == 0 for code in signals), (batch, signals)
    assert module.xl_script_runtime_retire_checked() == 1
    _ctypes.FreeLibrary(module._handle)
    assert not loaded(str(image)) and not loaded(str(provider))
    (work / "observations.json").write_text(json.dumps(runs) + "\n")
"""


def instrument(program):
    source = shared_entry(program)
    success = f"    return c_int({EXERCISE_OK})"
    for key, extra in [
        ('export "exercise_xrt"', HOOKS + 'export "exercise_xrt"'),
        ('        int denied = 0', '        assert captureWorker() == 1\n        int denied = 0'),
        ('    auto alias = sender', '    assert observeWorker(1) == 1\n    auto alias = sender'),
        (success, '    assert observeWorker(2) == 1\n' + success),
    ]:
        if source.count(key) != 1:
            raise ValueError(f"review the cipher_owner observation point: {key}")
        source = source.replace(key, extra)
    if not (source.index("assert captureWorker()") < source.index("worker.wait()")
            < source.index("assert observeWorker(1)") < source.index("assert observeWorker(2)")):
        raise ValueError("the worker completion checks moved")
    return source


def observe(xl, out, batches, repeats, *, retirement=False):
    if os.name != "nt":
        raise ValueError("this diagnostic uses Windows thread handles")
    if not 1 <= batches <= 1000 or not 1 <= repeats <= 1000:
        raise ValueError("use 1 to 1000 batches and 1 to 1000 calls per batch")
    installed = xl.parent / "extlibs/xrudp"
    check_installed(installed)
    providers = artifacts(installed)
    source = PACKAGE / "test/cipher_owner.xl"
    out.mkdir(parents=True)
    entry, probe = out / "observed.xl", out / "observe.c"
    entry.write_text(instrument(source.read_text(encoding="utf8")), encoding="utf8", newline="\n")
    probe.write_text(PROBE + (TRANSFER if retirement else ""), encoding="utf8", newline="\n")
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    results = {}
    for mode in ("static", "dynamic"):
        folder = out / mode
        folder.mkdir()
        image, report = folder / "consumer.dll", folder / "inputs.json"
        command = [xl, "build", entry, probe, "--shared", "--native-linkage", mode,
                   "--input-report", report, "-o", image]
        subprocess.run(command, cwd=folder, env=env, timeout=360, check=True)
        record = json.loads(report.read_bytes())
        paths = {Path(row["path"]).resolve(): row["sha256"] for row in record["files"]}
        if (not record["complete"] or record.get("XLANG_PACKAGE_PATH")
                or record["artifact"]["sha256"] != sha256(image)
                or any(paths.get(path) != sha256(path) for path in (probe, entry, providers[mode]))):
            raise ValueError(f"unverified {mode} inputs")
        if mode == "dynamic":
            shutil.copy2(providers[mode], folder)
        args = [sys.executable, "-I", "-X", "faulthandler", "-c", OBSERVER, str(batches), str(repeats),
                str(int(retirement))]
        stdout, stderr = folder / "stdout.log", folder / "stderr.log"
        with stdout.open("wb") as output, stderr.open("wb") as error:
            result = subprocess.run(args, env=env, cwd=folder, timeout=600, stdout=output, stderr=error)
        if result.returncode:
            raise RuntimeError(f"{mode} observer exited with {result.returncode}, see {stderr}")
        observations = folder / "observations.json"
        runs = json.loads(observations.read_bytes())
        count = batches * repeats
        if len(runs) != count or stdout.read_text(encoding="utf8").splitlines() != [CONTRACTS["cipher_owner"]] * count:
            raise ValueError("incomplete thread observations")
        # The sample on re-entry includes another foreign call and is a
        # lower bound for the number of workers still alive at first return.
        counts = dict(calls=count, afterWait=sum(bool(x & 1) for x in runs),
                      beforeReturn=sum(bool(x & 2) for x in runs), onReentry=sum(bool(x & 4) for x in runs))
        if retirement:
            counts.update(exitSignalsChecked=count, unloads=batches)
        results[mode] = dict(**counts, imageSha256=sha256(image), providerSha256=sha256(providers[mode]),
                             inputsSha256=sha256(report), observationsSha256=sha256(observations),
                             stdoutSha256=sha256(stdout), stderrSha256=sha256(stderr))
        print(mode, counts, flush=True)
    summary = dict(compilerSha256=sha256(xl), sourceSha256=sha256(source), entrySha256=sha256(entry),
                   helperSha256=sha256(probe), harnessSha256=sha256(Path(__file__)), batches=batches,
                   callsPerBatch=repeats, variants=results)
    if retirement:
        summary["joinedBeforeRetirement"] = False
    (out / "report.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--batches", type=int, default=100)
    parser.add_argument("--repeats", type=int, default=100)
    parser.add_argument("--retirement", action="store_true",
                        help="leave workers unjoined and verify OS exit at checked runtime retirement")
    args = parser.parse_args()
    observe(args.xl.resolve(strict=True), args.out.resolve(), args.batches, args.repeats, retirement=args.retirement)
