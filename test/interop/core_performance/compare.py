"""Pair Win64 CLI, JIT and exported DLL executions of the core C controls."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import shutil
import statistics
import subprocess
import sys

from report import CASES, summarize


ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / "workload.xl"


def in_dll(path):
    # Keep the library's allocator and execution-local state in a fresh child.
    dll = ctypes.CDLL(str(path))
    dll.core_benchmark.restype = ctypes.c_int64
    dll.core_benchmark.argtypes = []
    if dll.core_benchmark() != 0:
        raise RuntimeError("benchmark failed")
    if not dll.xl_script_runtime_retire_checked():
        raise RuntimeError("runtime retirement failed")
    if not ctypes.WinDLL("kernel32").FreeLibrary(ctypes.c_void_p(dll._handle)):
        raise RuntimeError("unloading benchmark failed")


def run(log, *cmd):
    with log.open("wb") as stream:
        subprocess.run(cmd, stdout=stream, stderr=subprocess.STDOUT, timeout=180, check=True)


def build(folder, tools, offset):
    # A shared artifact cannot have main. Replace only the driver signature.
    for name in ("api.xl", "reference.h", "reference.c", "xlang.package.json"):
        shutil.copyfile(ROOT / name, folder / name)
    if offset is not None:
        reference = folder / "reference.c"
        reference.write_text(f'#define CORE_DLL_OFFSET "{offset}"\n' + reference.read_text(encoding="utf8"),
                             encoding="utf8")
    driver = SOURCE.read_text(encoding="utf8")
    signature = "func main(...) as int"
    if driver.count(signature) != 1:
        raise ValueError("unexpected benchmark entry point")
    library = folder / "library.xl"
    library.write_text(driver.replace(signature, 'export "core_benchmark" func coreBenchmark() as int'),
                       encoding="utf8")
    commands = {}
    for label, home in tools.items():
        xl = home / "xl.exe"
        exe = folder / (label + ".exe")
        dll = folder / (label + ".dll")
        if offset is None:
            run(folder / (label + "-static.log"), xl, "build", SOURCE, "--native-linkage", "static", "-o", exe)
        run(folder / (label + "-shared.log"), xl, "build", library, "-shared", "-o", dll)
        commands[label] = {"aot": [exe], "jit": [xl, "run", SOURCE, "--native-linkage", "dynamic"],
                           "dll": [sys.executable, Path(__file__).resolve(), "--load", dll]}
    return commands


def sample(log, command):
    run(log, *command)
    data = summarize(log)
    for case, expected in (("short_var_text", 256), ("native_bytes_scan", 1)):
        for mode in ("c", "xlang"):
            counts = data[case]["memory"].get(mode)
            if not counts or counts["allocations"] != expected or counts["reallocations"]:
                raise ValueError(f"unexpected {case} {mode} ownership counts in {log}: {counts}")
    return {case: [row["medianNs"]["xlang"], row["medianNs"]["c"], row["xlangOverC"]]
            for case, row in data.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--cores", type=int, nargs="+", required=True)
    parser.add_argument("--pairs", type=int, default=8, help="even number of pairs per core")
    parser.add_argument("--dll-control-offset", type=int, metavar="N",
                        help="only run DLLs, matching text and C control addresses modulo 64")
    args = parser.parse_args()
    offset = args.dll_control_offset
    if offset is not None and not 0 <= offset < 64:
        parser.error("expected an offset from 0 through 63")
    if sys.platform != "win32" or ctypes.sizeof(ctypes.c_void_p) != 8:
        parser.error("requires 64-bit Windows")
    if args.pairs < 2 or args.pairs % 2 or len(set(args.cores)) != len(args.cores):
        parser.error("choose distinct cores and a positive even number of pairs")
    tools = {"before": args.before.resolve(), "after": args.after.resolve()}
    hashes = {k: {name: hashlib.sha256((d / name).read_bytes()).hexdigest()
                  for name in ("xl.exe", "xlc.dll", "xl.dll")} for k, d in tools.items()}
    for name in ("xl.exe", "xl.dll"):
        if hashes["before"][name] != hashes["after"][name]:
            parser.error(f"mismatched {name}")
    out = args.output.resolve()
    out.mkdir(parents=True)
    commands = build(out, tools, offset)
    modes = ("jit", "aot", "dll") if offset is None else ("dll",)
    addresses = None
    affinity = ctypes.WinDLL("kernel32").SetProcessAffinityMask
    affinity.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
    rows = []
    for core in args.cores:
        if not 0 <= core < 64 or not affinity(-1, 1 << core):
            parser.error(f"logical processor unavailable: {core}")
        for pair in range(args.pairs):
            for mode in modes:
                for label in (list(tools) if pair % 2 == 0 else list(reversed(tools))):
                    log = out / f"{label}-{core}-{mode}-{pair}.log"
                    rows.append(dict(core=core, pair=pair, mode=mode, label=label,
                                     samples=sample(log, commands[label][mode])))
                    if offset is not None:
                        positions = [line.split()[1:] for line in log.read_text().splitlines()
                                     if line.startswith("positions ")]
                        if len(positions) != 1 or len(positions[0]) != 4:
                            raise ValueError(f"missing DLL code offsets in {log}")
                        current = list(map(int, positions[0]))
                        if current[:2] != [offset, offset] or (addresses and current != addresses):
                            raise ValueError(f"unmatched DLL code offsets in {log}: {current}")
                        addresses = current
    medians = {}
    for mode in modes:
        medians[mode] = {}
        for case in CASES:
            result = {}
            for label in tools:
                values = [r["samples"][case] for r in rows if r["mode"] == mode and r["label"] == label]
                result[label] = [statistics.median(column) for column in zip(*values)]
            medians[mode][case] = result
        print(mode, "short_var_text", medians[mode]["short_var_text"])
    report = dict(sha256=hashes, offsets=addresses, columns=["xlangNs", "cNs", "xlangOverC"],
                  medians=medians, runs=rows)
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--load":
        in_dll(Path(sys.argv[2]))
    else:
        main()
