"""Compare the native and typed xmqtt worker with one real file and pool per sample."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import statistics

from check_xjwt import run, sha256
from check_xmqtt_wire import BASELINE, PACKAGE
from xrt_bench_records import run_standalone


PHASES = ("setup", "append_wait_poll", "retirement")
MODES = ("handwrittenC", "xlang")
COUNTS = ("allocs", "frees", "reallocs", "liveBlocksDelta", "liveBytesDelta")


def samples(output):
    timed = {mode: [] for mode in MODES}
    heap = {mode: {phase: [] for phase in PHASES} for mode in MODES}
    for line in output.splitlines():
        if line.startswith("worker "):
            mode, count, setup, append, retirement, frequency = map(int, line.split()[1:])
            if count == 96:
                timed[MODES[mode]].append(dict(zip(PHASES, (setup * 1e9 / frequency,
                    append * 1e9 / (frequency * count), retirement * 1e9 / frequency))))
        elif line.startswith("counts "):
            phase, mode, count, *counts = map(int, line.split()[1:])
            if count == 96:
                heap[MODES[mode]][PHASES[phase]].append(dict(zip(COUNTS, counts, strict=True)))
    if any(len(values) != 8 for values in (*timed.values(), *(values for by_phase in heap.values() for values in by_phase.values()))):
        raise ValueError("benchmark did not complete eight pairs after warm-up")
    return {mode: {phase: {
        "medianNs": statistics.median(item[phase] for item in timed[mode]),
        "samplesNs": [item[phase] for item in timed[mode]],
        "heap": {field: [item[field] for item in heap[mode][phase]] for field in COUNTS},
    } for phase in PHASES} for mode in MODES}


def bench(xl, out, timeout):
    out.mkdir(parents=True, exist_ok=False)
    package = xl.parent / "extlibs/xmqtt"
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    baseline = json.loads(BASELINE.read_bytes())
    upstream_sha = sha256(package / "vendor/xmqtt.h")
    if upstream_sha != baseline["products"]["xmqtt"]["implementationHeader"]["sha256"]:
        raise ValueError("benchmark provider differs from the pinned MQTT implementation")
    variant = package / manifest["native"]["variants"]["static"]
    static = json.loads(variant.read_bytes())
    archive = (variant.parent / static["links"][0]).resolve()
    shared = (package / manifest["links"][0]).resolve()
    if sha256(archive) != static["native"]["sha256"] or sha256(shared) != manifest["native"]["sha256"]:
        raise ValueError("benchmark provider hashes do not match the manifests")
    native_run = partial(run, timeout=timeout)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    source = PACKAGE / "bench"
    args = [source / "worker_workload.xl", source / "worker_reference.c", source / "reference.c",
            "--inc-path", source, "--inc-path", package / "include"]
    artifact = out / ("worker-bench.exe" if os.name == "nt" else "worker-bench")
    inputs = out / "inputs.json"
    native_run([xl, "build", *args, "--native-linkage", "static", "--input-report", inputs, "-o", artifact], out, env)
    receipt = json.loads(inputs.read_bytes())
    paths = {Path(entry["path"]).resolve() for entry in receipt["files"]}
    if not receipt["complete"] or receipt.get("XLANG_PACKAGE_PATH") or archive not in paths:
        raise ValueError("standalone benchmark did not embed the matched native archive")
    result = {"compilerSha256": sha256(xl), "upstreamSha256": upstream_sha,
              "archiveSha256": sha256(archive), "sharedSha256": sha256(shared),
              "aotInputReportSha256": sha256(inputs), "aotBinarySha256": sha256(artifact)}
    for mode, command in (("aotStatic", [artifact]), ("jitDynamic", [xl, "run", *args, "--native-linkage", "dynamic"])):
        output = native_run(command, out, env)
        (out / f"{mode}.log").write_text(output + "\n", encoding="utf-8", newline="\n")
        result[mode] = samples(output)
        print(mode, {variant: {phase: round(row["medianNs"]) for phase, row in results.items()}
                     for variant, results in result[mode].items()}, flush=True)
    (out / "bench.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    run_standalone(bench, args.xl.resolve(), args.out, args.timeout)
