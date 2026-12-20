"""Measure WebSocket future state, result access and client defaults against direct C calls."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import shutil
import subprocess

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xjwt import BASELINE, binary_imports, run, sha256
from check_xjwt_bench import MODES, summarize


WORKLOADS = ("state", "result", "info", "retain", "defaults", "future_info")


def bench(xl, out, timeout, linkage=None):
    baseline = json.loads(BASELINE.read_bytes())
    package = xl.parent / "extlibs/xws-client"
    ws = package.parent / "xws"
    http = package.parent / "xhttp-client"
    peer = package.parent / "xhttp"
    policy = package.parent / "xhttp-policy"
    header = package / "vendor/xws-client.h"
    if sha256(header) != baseline["products"]["xws-client"]["implementationHeader"]["sha256"]:
        raise ValueError("the installed xws-client implementation differs from the upstream baseline")
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    run_command = partial(run, timeout=timeout)
    source = Path(__file__).resolve().parents[1] / "lib/bindings/xws-client/bench"
    flags = [source / "future_workload.xl", source / "future_reference.c", "--inc-path", source,
             "--inc-path", package / "include", "--inc-path", peer / "include",
             "--inc-path", policy / "include", "--inc-path", ws / "include", "--inc-path", http / "include"]
    if linkage:
        flags += ["--native-linkage", linkage]
    out.mkdir(parents=True, exist_ok=False)
    aot = out / ("xws-client-future.exe" if os.name == "nt" else "xws-client-future")
    input_report = out / "aot-input.json"
    run_command([xl, "build", *flags, "--input-report", input_report, "-o", aot], out, env)
    inputs = json.loads(input_report.read_bytes())
    paths = {Path(item["path"]).resolve() for item in inputs["files"]}
    if not inputs["complete"] or inputs.get("XLANG_PACKAGE_PATH") or {header, package / "xlang.package.json"} - paths:
        raise ValueError("the benchmark did not use the pinned default xws-client package")
    for item in (source / "future_workload.xl", source / "future_reference.c",
                 source.parent / "examples/loopback_peer.xl"):
        if item.resolve() not in paths:
            raise ValueError(f"missing benchmark input {item}")
    evidence = {"upstreamRevision": baseline["revision"], "compilerSha256": sha256(xl),
                "nativeImplementationSha256": sha256(header), "aotSha256": sha256(aot),
                "aotInputReportSha256": sha256(input_report), "runs": {}}
    standalone = env
    if linkage:
        recorded = {Path(item["path"]).resolve(): item["sha256"].lower() for item in inputs["files"]}
        imports = binary_imports(aot, out, env, run_command)
        names = {name.lower() for name in imports}
        hashes = {}
        if ENGINE_NAMES.intersection(names):
            raise ValueError(f"unexpected compiler dependency {imports}")
        for owner in (package, peer, policy, ws, http):
            providers = artifacts(owner)
            selected = providers[linkage]
            if recorded.get(selected) != sha256(selected) or len(paths.intersection(providers.values())) != 1:
                raise ValueError(f"wrong provider for {owner.name}")
            hashes[owner.name] = sha256(selected)
            if (providers["dynamic"].name.lower() in names) != (linkage == "dynamic"):
                raise ValueError(f"unexpected provider imports {imports}")
            if linkage == "dynamic":
                shutil.copy2(selected, out / selected.name)
        if linkage == "dynamic" and os.name != "nt":
            standalone = dict(env, LD_LIBRARY_PATH=str(out))
        evidence.update(linkage=linkage, providers=hashes, imports=imports)
    for execution, command in (("aot", [aot]), ("jit", [xl, "run", *flags, "--"])):
        for first, label in enumerate(MODES):
            name = f"{execution}-{label}-first"
            output = run_command([*command, str(first)], out, standalone if execution == "aot" else env)
            evidence["runs"][name] = summarize(output, first, workloads=WORKLOADS,
                                               group_sizes=(1000,) * 4 + (5000, 1000),
                                               checksums=(1,) * len(WORKLOADS))
            (out / f"{name}.log").write_text(output + "\n", encoding="utf-8")
            print(f"{name}: 96 timing samples and 12 heap samples verified", flush=True)
    return evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="compiler next to staged xws-client and its four dependencies")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=120)
    parser.add_argument("--native-linkage", choices=("static", "dynamic"))
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    try:
        out = args.out.resolve()
        result = bench(args.xl.resolve(), out, args.timeout, args.native_linkage)
        report = out / "summary.json"
        report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(report)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xws-client benchmark failed: {error}\n")


if __name__ == "__main__":
    main()
