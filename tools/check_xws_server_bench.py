"""Compare installed xws-server bindings with C in the same standalone image."""

import argparse
import json
import math
import os
from pathlib import Path
import shutil
from statistics import median
import subprocess

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xhttp_server import BINDINGS, check_server_adapters
from check_xjwt import binary_imports, run, sha256


BENCH = BINDINGS / "xws-server" / "bench"
PEERS = ("xhttp", "xhttp-server", "xws", "xws-server")
WORKLOADS = {"route": ("empty", "register", "dispatch"), "future": ("upgrade",)}


def order(pairs):
    for pair in range(1, pairs + 1):
        for kind in (("c", "xlang") if pair % 2 else ("xlang", "c")):
            yield pair, kind


def summarize(path, pairs, warm):
    samples = [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines()]
    if [(sample["pair"], sample["kind"]) for sample in samples] != list(order(pairs)):
        raise ValueError(f"missing or out-of-order process pairs in {path}")
    data = {phase: {"c": [], "xlang": []} for phase in ("cold", "warm")}
    for sample in samples:
        rows = sample["stdout"].splitlines()
        for phase, n, row in zip(data, (1, warm), rows, strict=True):
            count, elapsed, allocated, reallocated = row.split()
            micros = float(elapsed) * 1e6 / n
            if (int(count) != n or not math.isfinite(micros) or micros < 0
                    or int(allocated) < 0 or int(reallocated) < 0):
                raise ValueError(f"invalid measurement in {path}: {row}")
            data[phase][sample["kind"]].append((micros, int(allocated) / n, int(reallocated) / n))
    result = {}
    for phase, kinds in data.items():
        result[phase] = {}
        for kind, rows in kinds.items():
            times, allocations, reallocations = zip(*rows)
            result[phase][kind] = {
                "samples": len(rows), "medianMicroseconds": median(times),
                "microsecondsRange": [min(times), max(times)],
                "medianAllocations": median(allocations), "allocationRange": [min(allocations), max(allocations)],
                "medianReallocations": median(reallocations),
            }
    return result


def measure(xl, out, workload, mode, pairs, warm):
    packages = xl.parent / "extlibs"
    check_server_adapters(packages)
    for path in ("native/upgrade_events.c", "include/xlang_xws_server.h", "src/server.xl"):
        installed = (packages / "xws-server" / path).read_text(encoding="utf-8")
        if installed != (BENCH.parent / path).read_text(encoding="utf-8"):
            raise ValueError(f"stale xws-server adapter {path}")
    providers = {name: artifacts(packages / name) for name in PEERS}
    out.mkdir(parents=True)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    image = out / (workload + ("-bench.exe" if os.name == "nt" else "-bench"))
    inputs = out / "inputs.json"
    run([xl, "build", BENCH / f"{workload}_workload.xl", BENCH / "reference.c", "--inc-path", BENCH,
         *(arg for name in providers for arg in ("--inc-path", packages / name / "include")),
         "--native-linkage", mode, "--input-report", inputs, "-o", image], out, env, timeout=360)
    proof = json.loads(inputs.read_bytes())
    paths = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in proof["files"]}
    if not proof["complete"] or proof.get("XLANG_PACKAGE_PATH"):
        raise ValueError("incomplete or overridden compiler inputs")
    for name, files in providers.items():
        if paths.get(files[mode]) != sha256(files[mode]):
            raise ValueError(f"unexpected {mode} provider for {name}")
    imports = binary_imports(image, out, env, run)
    names = {files["dynamic"].name.lower() for files in providers.values()}
    actual = {name.lower() for name in imports}
    if ENGINE_NAMES.intersection(actual) or actual.intersection(names) != (names if mode == "dynamic" else set()):
        raise ValueError(f"unexpected standalone imports: {imports}")
    if mode == "dynamic":
        for files in providers.values():
            shutil.copy2(files["dynamic"], out)
        if os.name != "nt":
            env["LD_LIBRARY_PATH"] = str(out)
    common = {"imageSha256": sha256(image), "inputsSha256": sha256(inputs), "imports": imports,
              "compilerSha256": sha256(xl), "linkage": mode, "pairs": pairs, "warm": warm}
    for scenario in WORKLOADS[workload]:
        directory = out / scenario
        directory.mkdir()
        raw = directory / "samples.jsonl"
        args = [scenario] if workload == "route" else []
        with raw.open("x", encoding="utf-8") as stream:
            for pair, kind in order(pairs):
                stdout = run([image, kind, str(warm), *args], out, env, timeout=90)
                print(json.dumps({"pair": pair, "kind": kind, "stdout": stdout}), file=stream, flush=True)
        report = dict(common, samplesSha256=sha256(raw), measurements=summarize(raw, pairs, warm))
        target = directory / "report.json"
        target.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(target, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--workload", choices=WORKLOADS, default="route")
    parser.add_argument("--linkage", choices=("static", "dynamic"), required=True)
    parser.add_argument("--pairs", type=int, default=9)
    parser.add_argument("--warm", type=int, default=48)
    args = parser.parse_args()
    if args.pairs < 1 or not 1 <= args.warm <= 1000:
        parser.error("use positive --pairs and --warm between 1 and 1000")
    try:
        measure(args.xl.resolve(), args.out.resolve(), args.workload, args.linkage, args.pairs, args.warm)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xws-server benchmark failed: {error}\n")


if __name__ == "__main__":
    main()
