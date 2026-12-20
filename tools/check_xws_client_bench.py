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
OWNERSHIP = ("connection_state", "connection_retain", "compression", "group_count",
             "group_retain", "snapshot", "binary_ref", "binary_copy")


def bench(xl, out, timeout, linkage=None, *, ownership=False):
    baseline = json.loads(BASELINE.read_bytes())
    package = xl.parent / "extlibs/xws-client"
    ws = package.parent / "xws"
    http = package.parent / "xhttp-client"
    peer = package.parent / "xhttp"
    policy = package.parent / "xhttp-policy"
    header = package / "vendor/xws-client.h"
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    run_command = partial(run, timeout=timeout)
    bindings = Path(__file__).resolve().parents[1] / "lib/bindings"
    owners = [package, peer, policy, ws, http]
    if ownership:
        owners.append(package.parent / "xws-group")
        source = bindings / "xws-group/bench"
        prefix, workloads, sizes = "ownership", OWNERSHIP, (1000,) * 6 + (128, 128)
    else:
        source = bindings / "xws-client/bench"
        prefix, workloads, sizes = "future", WORKLOADS, (1000,) * 4 + (5000, 1000)
    for owner in owners:
        pinned = baseline["products"][owner.name]["implementationHeader"]["sha256"]
        if sha256(owner / f"vendor/{owner.name}.h") != pinned:
            raise ValueError(f"restage {owner.name} from the pinned upstream")
    workload, reference = source / f"{prefix}_workload.xl", source / f"{prefix}_reference.c"
    flags = [workload, reference, "--inc-path", source]
    for owner in owners:
        flags += ["--inc-path", owner / "include"]
    if linkage:
        flags += ["--native-linkage", linkage]
    out.mkdir(parents=True, exist_ok=False)
    executable = "xws-group-ownership" if ownership else "xws-client-future"
    aot = out / (executable + (".exe" if os.name == "nt" else ""))
    input_report = out / "aot-input.json"
    run_command([xl, "build", *flags, "--input-report", input_report, "-o", aot], out, env)
    inputs = json.loads(input_report.read_bytes())
    paths = {Path(item["path"]).resolve() for item in inputs["files"]}
    if not inputs["complete"] or inputs.get("XLANG_PACKAGE_PATH") or {header, package / "xlang.package.json"} - paths:
        raise ValueError("the benchmark did not use the pinned default xws-client package")
    for item in (workload, reference, bindings / "xws-client/examples/loopback_peer.xl"):
        if item.resolve() not in paths:
            raise ValueError(f"missing benchmark input {item}")
    evidence = {"upstreamRevision": baseline["revision"], "compilerSha256": sha256(xl),
                "nativeImplementationSha256": sha256(header), "aotSha256": sha256(aot),
                "aotInputReportSha256": sha256(input_report), "runs": {}}
    if ownership:
        evidence["groupImplementationSha256"] = sha256(owners[-1] / "vendor/xws-group.h")
        evidence["connectionImplementationSha256"] = sha256(ws / "vendor/xws.h")
    standalone = env
    if linkage:
        recorded = {Path(item["path"]).resolve(): item["sha256"].lower() for item in inputs["files"]}
        imports = binary_imports(aot, out, env, run_command)
        names = {name.lower() for name in imports}
        hashes = {}
        if ENGINE_NAMES.intersection(names):
            raise ValueError(f"unexpected compiler dependency {imports}")
        for owner in owners:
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
            evidence["runs"][name] = summarize(output, first, workloads=workloads,
                                               group_sizes=sizes, checksums=(1,) * len(workloads))
            (out / f"{name}.log").write_text(output + "\n", encoding="utf-8")
            print(f"{name}: {16 * len(workloads)} timing samples and {2 * len(workloads)} heap samples verified",
                  flush=True)
    return evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="compiler next to staged xws-client and its four dependencies")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=120)
    parser.add_argument("--native-linkage", choices=("static", "dynamic"))
    parser.add_argument("--ownership", action="store_true",
                        help="compare idle connections, group lifetime and immutable byte sends to an empty group")
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    try:
        out = args.out.resolve()
        result = bench(args.xl.resolve(), out, args.timeout, args.native_linkage, ownership=args.ownership)
        report = out / "summary.json"
        report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(report)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xws-client benchmark failed: {error}\n")


if __name__ == "__main__":
    main()
