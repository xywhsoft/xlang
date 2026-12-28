"""Measure XCRON's prepared callback at four different call boundaries."""

import argparse
from itertools import permutations
import json
import math
import os
from pathlib import Path
import shutil
from statistics import median
import subprocess

from check_xhttp_policy import artifacts
from check_xjwt import binary_imports, run, sha256


ROOT = Path(__file__).resolve().parents[1]
BENCH = ROOT / "lib/bindings/xcron/bench"
SOURCE = ROOT / "test/xrt/checked"
CLIENTS = ("raw", "batch", "checked", "xlang")
ORDERS = tuple(permutations(range(len(CLIENTS))))
WARMUP = 128


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def samples(text, order, count):
    lines = text.splitlines()
    require(len(lines) == 3 * len(CLIENTS), "expected two warmups and a measurement")
    values = {}
    for phase, size in enumerate((WARMUP, WARMUP, count)):
        for slot, client in enumerate(order):
            line = lines[phase * len(CLIENTS) + slot]
            index, checksum, seconds, alloc, realloc = line.split()
            require((int(index), int(checksum)) == (client, size), f"wrong client or checksum: {line}")
            require((int(alloc), int(realloc)) == (0, 0), f"unexpected XRT heap activity: {line}")
            elapsed = float(seconds)
            require(math.isfinite(elapsed) and elapsed > 0, f"invalid duration: {line}")
            if phase == 2:
                values[CLIENTS[client]] = elapsed * 1e9 / size
    return values


def summarize(records, count):
    require(len(records) == len(ORDERS), "expected all 24 client orders")
    timings = []
    for index, (record, order) in enumerate(zip(records, ORDERS)):
        require(record["args"] == [str(count), str(index)], "unexpected count or permutation")
        timings.append(samples(record["stdout"], order, count))
    times = {k: median(row[k] for row in timings) for k in CLIENTS}
    ratios = {}
    for k in CLIENTS[:-1]:
        ratios[k] = median(row["xlang"] / row[k] for row in timings)
    return dict(rounds=len(timings), warmupsPerRound=2, warmupIterations=WARMUP, iterations=count,
                medianNanoseconds=times, medianPairedXlangRatio=ratios,
                allocations=0, reallocations=0)


def verify_inputs(data, hashes, providers, mode, sources, plan=None):
    used = {Path(row["path"]).resolve(): row["sha256"].lower() for row in data["files"]}
    require(data["complete"] and not data.get("XLANG_PACKAGE_PATH"), "incomplete or overridden inputs")
    if plan is None:
        require(hashes.items() <= used.items(), "wrong benchmark source, header or provider")
        require(set(providers.values()).intersection(used) == {providers[mode]}, "mixed linkage")
        return
    # The Clang input report only lists language units and manifests. Its
    # plan records native sources and link inputs. Hash these files separately.
    selected = {p: h for p, h in hashes.items() if p.suffix in (".xl", ".json")}
    require(selected.items() <= used.items(), "wrong language sources or manifest")
    require(plan["backend"] == "clang" and plan["optimization"] in ("-O2", "O2"),
            "unexpected compiler backend or optimization")
    require({Path(k).resolve() for k in plan["links"]} == {providers[mode]} and
            {Path(k).resolve() for k in plan["loadlibs"]} <= {providers[mode]}, "unexpected Clang links")
    actual = {Path(k).resolve() for k in plan["projectSources"] + plan["cSources"]}
    require(set(sources[1:]) <= actual, "missing native benchmark sources")


def measure(xl, out, mode, count, clang=None, sysroot=None, *, replay=False):
    pkg = xl.parent / "extlibs/xcron"
    providers = artifacts(pkg)
    image = out / ("cost.exe" if os.name == "nt" else "cost")
    inputs = out / "inputs.json"
    log = out / "samples.jsonl"
    report = out / "report.json"
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    env.pop("XLANG_SDK_ROOT", None)
    options = ["--cc", "clang", "-O2", "--clang", clang] if clang else ["--cc", "tcc"]
    plan_file = out / "plan.json"
    if clang:
        options.extend(["--plan-json", plan_file])
    if sysroot:
        require(clang, "a sysroot requires --clang")
        options.extend(["--sysroot", sysroot])
    sources = [SOURCE / "cost.xl", SOURCE / "xcron_cost.c", BENCH / "schedule_reference.c"]
    required = [*sources, SOURCE / "xcron_cost.h", SOURCE.parent / "paired_sample.xl",
                BENCH / "schedule_reference.h", pkg / "xlang.package.json",
                pkg / "include/xlang_xcron_scheduler.h", providers[mode]]
    hashes = {p: sha256(p) for p in required}
    compiler = {p.name: sha256(p) for p in [xl, *([clang] if clang else [])]}
    args = [xl, "build", *sources, "--inc-path", SOURCE, "--inc-path", BENCH, "--inc-path",
            pkg / "include", "--native-linkage", mode, *options, "--input-report", inputs, "-o", image]
    if not replay:
        out.mkdir(parents=True)
        run(args, out, env, timeout=1800)
    data = json.loads(inputs.read_bytes())
    plan = json.loads(plan_file.read_bytes()) if clang else None
    verify_inputs(data, hashes, providers, mode, sources, plan)
    digest = sha256(image)
    require(digest == data["artifact"]["sha256"].lower()
            and Path(data["artifact"]["path"]).resolve() == image, "benchmark binary changed")
    imports = sorted(name.lower() for name in binary_imports(image, out, env, run))
    dynamic = providers["dynamic"]
    require(imports and not {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"}.intersection(imports),
            "expected standalone program")
    require((dynamic.name.lower() in imports) == (mode == "dynamic"), "unexpected provider import")
    if mode == "dynamic":
        copy = out / dynamic.name
        if not replay:
            shutil.copyfile(dynamic, copy)
        require(sha256(copy) == hashes[dynamic], "provider copy changed")
        if os.name != "nt":
            env["LD_LIBRARY_PATH"] = str(out)
    if not replay:
        with log.open("x", encoding="utf8", newline="\n") as sink:
            for index, order in enumerate(ORDERS):
                command = [str(count), str(index)]
                stdout = run([image, *command], out, env, timeout=300)
                sink.write(json.dumps(dict(args=command, stdout=stdout)) + "\n")
                samples(stdout, order, count)
    results = summarize([json.loads(row) for row in log.read_text("utf8").splitlines()], count)
    require(sha256(image) == digest and all(sha256(p) == h for p, h in hashes.items()), "inputs changed")
    if clang:
        results["planSha256"] = sha256(plan_file)
        require(Path(plan["compiler"]).resolve() == clang and Path(plan["output"]).resolve() == image,
                "unexpected compiler or output path")
    results.update(requiredSha256={str(p): h for p, h in hashes.items()}, command=list(map(str, args)), compiler=compiler, imports=imports,
                   inputsSha256=sha256(inputs), providerSha256=hashes[providers[mode]], imageSha256=digest,
                   samplesSha256=sha256(log), linkage=mode)
    if replay:
        require(results == json.loads(report.read_bytes()), "measurements differ from report")
    else:
        with report.open("x", encoding="utf8", newline="\n") as sink:
            json.dump(results, sink, indent=2)
            sink.write("\n")
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--linkage", choices=("static", "dynamic"), required=True)
    parser.add_argument("--count", type=int, default=8192)
    parser.add_argument("--clang", type=Path, help="use Clang -O2 instead of the built-in TCC")
    parser.add_argument("--sysroot", type=Path)
    parser.add_argument("--verify-only", action="store_true", help="replay saved samples without executing them")
    opts = parser.parse_args()
    if not 1 <= opts.count <= 1000000:
        parser.error("count must be between 1 and 1000000")
    try:
        result = measure(opts.xl.resolve(), opts.out.resolve(), opts.linkage, opts.count,
                         opts.clang.resolve() if opts.clang else None,
                         opts.sysroot.resolve() if opts.sysroot else None, replay=opts.verify_only)
    except (KeyError, ValueError, OSError, RuntimeError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"XCRON cost check failed: {exc}\n")
    print(json.dumps(result["medianNanoseconds"]))
