"""Compare settled file futures, metadata, static resources, offline matching, virtual hosts, compression, SSE, HTTP and HTTPS routers with C in the same standalone image."""

import argparse
import json
import math
import os
from pathlib import Path
import shutil
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
import time

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xhttp_server import BINDINGS, check_server_adapters
from check_xjwt import binary_imports, run, sha256


BENCH = BINDINGS / "xhttp-server" / "bench"
PEERS = ("xhttp", "xhttp-server")
WORKLOADS = {"request": ("direct", "slot"),
             "cause": ("healthy", "error"),
             "transport": ("worker", "worker-view", "tcp", "tcp-view"),
             "network": ("read", "retain", "borrow", "snapshot"),
             "relay": ("publish", "occupied", "local-publish", "local-occupied"),
             "retained": ("paused", "local", "value", "state", "retain", "status"), "tunnel": ("available", "empty"),
             "values": ("probe", "visit"),
             "wire": ("range", "parts"), "netcopy": ("direct", "convert"),
             "tunnel_send": ("buffer", "to_bytes"),
             "source": ("range", "parts", "transfer_range", "transfer_parts", "body_range", "body_parts"),
             "pooled": ("file", "reply", "size", "status", "read_size", "read_status", "site_size", "site_status"),
             "mount": ("state", "wait", "result", "defaults", "settings"),
             "future": ("state", "wait", "result"), "submit": ("handoff", "direct", "handoff_reuse", "direct_reuse"),
             "file": ("size", "info", "validators", "retain"),
             "compress": ("skip", "identity", "gzip", "gzip_pair"),
             "mux": ("stats", "lookup", "visit", "retain"),
             "listen": ("defaults", "pair", "five"),
             "sse": ("comment", "simple", "event", "open"),
             "static": ("write", "map", "plan", "response", "try_write", "try_response"),
             "route_bytes": ("probe-bytes", "visit-bytes"),
             "route_visit": ("dispatch", "named", "nested", "copied"),
             "route_copy": ("copied", "into"),
             "route_scoped": ("lifecycle", "scoped"),
             "route_input": ("template", "invalid", "methods", "compare-methods"),
             "index": ("lifecycle", "validate", "miss", "lookup", "probe", "capture", "matches", "visit", "dispatch", "methods"),
             "router": ("http",), "router_tls": ("fixed", "selector"), "stream": ("inspect", "copy", "pause")}


def order(pairs):
    for pair in range(1, pairs + 1):
        for kind in (("c", "xlang") if pair % 2 else ("xlang", "c")):
            yield pair, kind


def summarize(path, pairs, warm, *, scenario_args=None, counts=None):
    samples = [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines()]
    if [(sample["pair"], sample["kind"]) for sample in samples] != list(order(pairs)):
        raise ValueError(f"missing or out-of-order process pairs in {path}")
    data = {phase: {"c": [], "xlang": []} for phase in ("cold", "warm")}
    for sample in samples:
        if scenario_args is not None and sample.get("args") != [sample["kind"], str(warm), *scenario_args]:
            raise ValueError(f"unexpected benchmark arguments at pair {sample['pair']} in {path}")
        rows = sample["stdout"].splitlines()
        for phase, n, row in zip(data, (1, warm), rows, strict=True):
            count, elapsed, allocated, reallocated = row.split()
            micros = float(elapsed) * 1e6 / n
            if (int(count) != n or not math.isfinite(micros) or micros < 0
                    or int(allocated) < 0 or int(reallocated) < 0):
                raise ValueError(f"invalid measurement in {path}: {row}")
            if counts is not None:
                results = counts.setdefault(phase, {}).setdefault(sample["pair"], {})
                results[sample["kind"]] = int(allocated), int(reallocated)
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


def collect_samples(raw, image, env, pairs, warm, args, sample_delay_ms):
    """Space out short-lived connections outside the measured process."""
    with raw.open("x", encoding="utf-8") as stream:
        for pair, kind in order(pairs):
            command = [image, kind, str(warm), *args]
            if sample_delay_ms:
                time.sleep(sample_delay_ms / 1000)
            stdout = run(command, image.parent, env, timeout=90)
            print(json.dumps(dict(pair=pair, kind=kind, args=command[1:], stdout=stdout)), file=stream, flush=True)


def build_installed(xl, out, workload, mode, *, source, reference, peers, xhttp_build=None, temp=None):
    """Build and check one standalone benchmark image, including the selected providers."""
    packages = xl.parent / "extlibs"
    if "xhttp-server" in peers:
        check_server_adapters(packages, xhttp_build)
    if mode == "resident":
        if peers or workload != "xacme":
            raise ValueError("resident measurement requires XACME without external providers")
        linkage = ["--inc-path", packages / "xacme/upstream"]
    else:
        linkage = ["--native-linkage", mode]
    providers = {name: artifacts(packages / name) for name in peers}
    out.mkdir(parents=True)
    env = dict(os.environ)
    if temp is not None:
        env.update(TEMP=str(temp), TMP=str(temp), TMPDIR=str(temp))
    env.pop("XLANG_PACKAGE_PATH", None)
    env.pop("XLANG_SDK_ROOT", None)
    image = out / (workload + ("-bench.exe" if os.name == "nt" else "-bench"))
    inputs = out / "inputs.json"
    run([xl, "build", source, reference, "--inc-path", source.parent,
         *(arg for name in providers for arg in ("--inc-path", packages / name / "include")),
         *linkage, "--input-report", inputs, "-o", image], out, env, timeout=360)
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
    return image, env, {"imageSha256": sha256(image), "inputsSha256": sha256(inputs), "imports": imports,
                        "compilerSha256": sha256(xl), "linkage": mode}


def measure_installed(xl, out, workload, mode, pairs, warm, *, source, reference, peers, scenarios,
                      xhttp_build=None, sample_delay_ms=0):
    image, env, common = build_installed(xl, out, workload, mode, source=source, reference=reference,
                                         peers=peers, xhttp_build=xhttp_build, temp=out)
    common.update(pairs=pairs, warm=warm)
    if sample_delay_ms:
        common["sampleDelayMs"] = sample_delay_ms
    for scenario in scenarios:
        directory = out / scenario
        directory.mkdir()
        raw = directory / "samples.jsonl"
        args = [scenario] if len(scenarios) > 1 else []
        collect_samples(raw, image, env, pairs, warm, args, sample_delay_ms)
        report = dict(common, scenario=scenario, scenarioArgs=args, samplesSha256=sha256(raw),
                      measurements=summarize(raw, pairs, warm, scenario_args=args))
        target = directory / "report.json"
        target.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(f"Measured {workload} ({mode}) {scenario}", flush=True)


def measure(xl, out, workload, mode, pairs, warm, *, xhttp_build=None):
    reference = f"{workload}_reference.c" if workload in {"values", "wire", "index", "static", "sse", "mux", "compress", "file", "future", "mount", "pooled", "source", "tunnel", "retained", "relay"} else "server_reference.c"
    if workload in {"request", "cause", "network", "transport"}:
        reference = "retained_reference.c"
    if workload == "submit":
        reference = "future_reference.c"
    program = workload
    if workload == "netcopy":
        program = "wire"
        reference = "wire_reference.c"
    if workload == "tunnel_send":
        program = "tunnel"
        reference = "tunnel_reference.c"
    if workload in {"route_input", "route_visit", "route_bytes", "route_scoped", "route_copy"}:
        program = "index"
        reference = "index_reference.c"
    measure_installed(xl, out, workload, mode, pairs, warm, source=BENCH / f"{program}_workload.xl",
                      reference=BENCH / reference, peers=PEERS, scenarios=WORKLOADS[workload],
                      xhttp_build=xhttp_build)


def measure_records(runner, xl, out, workload, mode, pairs, warm, scenarios, **options):
    """Keep the input receipt and samples, including for runners that generate sibling sources."""
    if out.exists() or out.is_symlink():
        raise FileExistsError(f"benchmark output already exists: {out}")
    out.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix="bench-", dir=out.parent) as scratch:
        work = Path(scratch) / "program"
        runner(xl, work, workload, mode, pairs, warm, **options)
        inputs = work / "inputs.json"
        image = work / (workload + ("-bench.exe" if os.name == "nt" else "-bench"))
        receipt = json.loads(inputs.read_bytes())["artifact"]
        if Path(receipt["path"]).resolve() != image.resolve() or receipt["sha256"].lower() != sha256(image):
            raise ValueError("benchmark image does not match compiler inputs")
        inputs_hash = sha256(inputs)
        for scenario in scenarios:
            folder = work / scenario
            report = json.loads((folder / "report.json").read_bytes())
            if (report["scenario"] != scenario or report["imageSha256"] != receipt["sha256"].lower()
                    or report["inputsSha256"] != inputs_hash
                    or report["samplesSha256"] != sha256(folder / "samples.jsonl")):
                raise ValueError(f"benchmark records do not match: {scenario}")
        out.mkdir()
        inputs.rename(out / inputs.name)
        for scenario in scenarios:
            target = out / scenario
            target.mkdir()
            for name in ("samples.jsonl", "report.json"):
                (work / scenario / name).rename(target / name)
            print(target / "report.json", flush=True)


def run_cli(description, workloads, default, runner, *, http_server=False):
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True,
                        help="new directory for inputs, raw samples and reports only")
    parser.add_argument("--workload", choices=workloads, default=default)
    parser.add_argument("--linkage", choices=("static", "dynamic"), required=True)
    parser.add_argument("--pairs", type=int, default=9)
    parser.add_argument("--warm", type=int, default=48)
    if http_server:
        parser.add_argument("--xhttp-build", type=Path, help="stage_xhttp_native build.json for precompiled adapters")
    args = parser.parse_args()
    if args.pairs < 1 or not 1 <= args.warm <= 1000:
        parser.error("use positive --pairs and --warm between 1 and 1000")
    try:
        options = {"xhttp_build": args.xhttp_build} if http_server else {}
        measure_records(runner, args.xl.resolve(), args.out.absolute(), args.workload, args.linkage,
                        args.pairs, args.warm, workloads[args.workload], **options)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"{args.workload} benchmark failed: {error}\n")


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "router_tls", measure, http_server=True)
