"""Compare typed MQTT stored deltas and recovery with the same native provider in C."""

import argparse
import json
import os
from pathlib import Path
from statistics import median

from check_xjwt import run, sha256
from check_xmqtt_wire import PACKAGE


WORKLOADS = ("decode_reused", "encode_reused", "open_recover_snapshot_close", "decode_fresh_batch")
MODES = ("handwrittenC", "xlang")
HEAP = ("allocs", "frees", "reallocs", "liveBlocksDelta", "liveBytesDelta")


def samples(output):
    rows = {(workload, mode): {"ns": [], "heap": []} for workload in range(4) for mode in range(2)}
    for line in output.splitlines():
        kind, *values = line.split()
        workload, mode, count, *rest = map(int, values)
        if count == 4:
            continue
        row = rows[workload, mode]
        if kind == "sample":
            ticks, frequency = rest
            row["ns"].append(ticks * 1e9 / (frequency * count))
        elif kind == "counts":
            row["heap"].append(dict(zip(HEAP, rest, strict=True)))
        else:
            raise ValueError(f"unexpected benchmark line: {line}")
    result = {}
    for (workload, mode), row in rows.items():
        if len(row["ns"]) != 8 or len(row["heap"]) != 8:
            raise ValueError("measurement requires eight complete pairs after warmup")
        row["medianNs"] = median(row["ns"])
        result.setdefault(WORKLOADS[workload], {})[MODES[mode]] = row
    return result


def bench(xl, out):
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    package = xl.parent / "extlibs/xmqtt"
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    variant = package / manifest["native"]["variants"]["static"]
    static = json.loads(variant.read_bytes())
    shared = (package / manifest["links"][0]).resolve()
    archive = (variant.parent / static["links"][0]).resolve()
    if sha256(shared) != manifest["native"]["sha256"] or sha256(archive) != static["native"]["sha256"]:
        raise ValueError("paired benchmark provider differs from the staged manifests")
    work = PACKAGE / "bench"
    args = [work / "store_workload.xl", work / "store_reference.c", work / "reference.c",
            "--inc-path", work, "--inc-path", package / "include"]
    artifact = out / ("bench.exe" if os.name == "nt" else "bench")
    inputs = out / "inputs.json"
    run([xl, "build", *args, "--native-linkage", "static", "--input-report", inputs, "-o", artifact], out, env)
    linked = json.loads(inputs.read_bytes())
    paths = {Path(item["path"]).resolve() for item in linked["files"]}
    if not linked["complete"] or linked.get("XLANG_PACKAGE_PATH") or archive not in paths:
        raise ValueError("standalone benchmark missed the declared archive")
    result = {"compilerSha256": sha256(xl), "upstreamSha256": sha256(package / "vendor/xmqtt.h"),
              "providerHashes": {item.name: sha256(item) for item in (shared, archive)},
              "aotInputReportSha256": sha256(inputs), "aotBinarySha256": sha256(artifact)}
    for key, command in (("staticAot", [artifact]), ("dynamicJit", [xl, "run", *args, "--native-linkage", "dynamic"])):
        output = run(command, out, env)
        (out / f"{key}.log").write_text(output + "\n", encoding="utf-8", newline="\n")
        result[key] = samples(output)
        print(key, {workload: {mode: round(row["medianNs"]) for mode, row in pair.items()}
                    for workload, pair in result[key].items()}, flush=True)
    (out / "bench.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    bench(args.xl.resolve(), args.out.resolve())
