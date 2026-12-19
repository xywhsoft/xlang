"""Relative instrumentation cost, measured inside fresh AOT targets, excluding compilation."""
import argparse
import ctypes as ct
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
WIN = os.name == "nt"
SDK = ROOT / ("release/win_x64" if WIN else "release/linux_x64")
PROGRAM = """func tiny(int n) as int
    return (n * 31 + 7) % 1000003
end
func test(int n) as int
    int i = 0
    int value = 5
    while i < n
        value = tiny(value)
        i += 1
    end
    return value
end
func compute(int n) as int
    int i = 0
    int value = 5
    while i < n
        value = (value * 31 + 7) % 1000003
        i += 1
    end
    return value
end
uint64 before = time.monotonic()
int first = test(1000000)
uint64 after = time.monotonic()
int second = compute(10000000)
uint64 done = time.monotonic()
println(after - before)
println(done - after)
println(first)
println(second)
"""


def compile_targets(folder):
    lib = ct.CDLL(str(SDK / ("xlc.dll" if WIN else "libxlc.so")))
    ptr, string, integer = ct.c_void_p, ct.c_char_p, ct.c_int

    def bind(name, result, *args):
        method = getattr(lib, name)
        method.argtypes, method.restype = args, result
        return method

    ctx = bind("xlcCreateContext", ptr, ptr)(None)
    assert ctx
    targets = {}
    try:
        assert bind("xlcAddSourceString", integer, ptr, string, string)(ctx, b"cost.xl", PROGRAM.encode())
        for name, opts in [
            ("off", None), ("group", {"include": ["test", "compute"]}),
            ("timing", {"method": "timing"}), ("sample", {"method": "sample"}),
            ("trace", {"method": "trace", "maxEvents": 50000}),
        ]:
            report = folder / (name + ".xlprof")
            exe = folder / (name + ".exe")
            cfg = json.dumps(dict(out=str(report), **opts)).encode() if opts is not None else None
            assert bind("xlcSetProfile", integer, ptr, string)(ctx, cfg)
            assert bind("xlcEmitExe", integer, ptr, string)(ctx, str(exe).encode()), bind("xlcGetLastError", string, ptr)(ctx)
            targets[name] = (exe, report)
    finally:
        bind("xlcDestroyContext", None, ptr)(ctx)
    return targets


def run(target):
    exe, report = target
    started = time.monotonic()
    peak = 0
    with subprocess.Popen([exe], stdout=subprocess.PIPE) as proc:
        if WIN:
            class Counters(ct.Structure):
                _fields_ = [("size", ct.c_ulong), ("faults", ct.c_ulong), ("peak", ct.c_size_t),
                            ("remaining", ct.c_size_t * 7)]
            info = Counters()
            info.size = ct.sizeof(info)
            while proc.poll() is None and time.monotonic() < started + 20:
                if ct.windll.psapi.GetProcessMemoryInfo(ct.c_void_p(int(proc._handle)), ct.byref(info), info.size):
                    peak = max(peak, info.peak)
                time.sleep(.005)
        else:
            stat = Path(f"/proc/{proc.pid}/status")
            while proc.poll() is None and time.monotonic() < started + 20:
                try:
                    for line in stat.read_text().splitlines():
                        if line.startswith("VmHWM:"):
                            peak = max(peak, int(line.split()[1])*1024)
                except OSError:
                    pass
                time.sleep(.005)
        out = proc.communicate(timeout=30)[0]
        assert not proc.returncode
    short, loop, a, b = map(int, out.split())
    size = report.stat().st_size if report.exists() else 0
    return (a, b), dict(shortMs=short, loopMs=loop, peakBytes=peak, fileBytes=size)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runs", type=int, default=5)
    args = parser.parse_args()
    if args.runs < 1:
        parser.error("positive --runs required")
    (ROOT/"build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT/"build") as tmp:
        targets = compile_targets(Path(tmp))
        data = {key: [] for key in targets}
        expected = None
        for i in range(args.runs + 1):
            names = list(targets)
            j = i % len(names)
            for key in names[j:] + names[:j]:
                result, values = run(targets[key])
                expected = expected or result
                assert result == expected
                if i:
                    data[key].append(values)
        print(json.dumps({"runs": args.runs, "median": {
            key: {k: median(v[k] for v in runs) for k in runs[0]}
            for key, runs in data.items()}}, indent=2))


if __name__ == "__main__":
    main()
