"""Compare xcron calendar bindings and handwritten C in one real process."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import subprocess

from check_xcron import BASELINE, PACKAGE
from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xjwt import binary_imports, prepare_dynamic_deployment, run, sha256
from check_xjwt_bench import MODES, summarize


WORKLOADS = ("compile", "match_utc", "next_utc", "cursor_create_step_close", "scheduler_add_remove_close",
             "local_next", "local_describe", "cursor_reset_step")


def bench(xl, out, timeout, linkage=None):
    baseline = json.loads(BASELINE.read_bytes())
    package = xl.parent / "extlibs/xcron"
    header = package / "vendor/xcron.h"
    if sha256(header) != baseline["products"]["xcron"]["implementationHeader"]["sha256"]:
        raise ValueError("the installed xcron implementation differs from the upstream baseline")
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    run_command = partial(run, timeout=timeout)
    source = PACKAGE / "bench"
    flags = [source / "workload.xl", source / "reference.c", "--inc-path", source,
             "--inc-path", package / "include"]
    if linkage:
        flags += ["--native-linkage", linkage]
    out.mkdir(parents=True, exist_ok=False)
    aot = out / ("xcron-bench.exe" if os.name == "nt" else "xcron-bench")
    input_report = out / "aot-input.json"
    run_command([xl, "build", *flags, "--input-report", input_report, "-o", aot], out, env)
    inputs = json.loads(input_report.read_bytes())
    paths = {Path(item["path"]).resolve() for item in inputs["files"]}
    if not inputs["complete"] or inputs.get("XLANG_PACKAGE_PATH") or {header, package / "xlang.package.json"} - paths:
        raise ValueError("the benchmark did not use the pinned default xcron package")
    evidence = {"upstreamRevision": baseline["revision"], "compilerSha256": sha256(xl),
                "nativeImplementationSha256": sha256(header), "aotSha256": sha256(aot),
                "aotInputReportSha256": sha256(input_report), "runs": {}}
    standalone = env
    if linkage:
        providers = artifacts(package)
        selected = providers[linkage]
        recorded = {Path(item["path"]).resolve(): item["sha256"].lower() for item in inputs["files"]}
        if recorded.get(selected) != sha256(selected) or len(paths.intersection(providers.values())) != 1:
            raise ValueError("benchmark compiled with the wrong XCRON provider")
        if linkage == "dynamic":
            standalone, imports = prepare_dynamic_deployment(aot, selected, out, env, run_command)
        else:
            imports = binary_imports(aot, out, env, run_command)
        names = {name.lower() for name in imports}
        if ENGINE_NAMES.intersection(names) or (providers["dynamic"].name.lower() in names) != (linkage == "dynamic"):
            raise ValueError(f"unexpected XCRON benchmark imports {imports}")
        evidence.update(linkage=linkage, providerSha256=sha256(selected), imports=imports)
    for execution, command in (("aot", [aot]), ("jit", [xl, "run", *flags, "--"])):
        for first, label in enumerate(MODES):
            name = f"{execution}-{label}-first"
            output = run_command([*command, str(first)], out, standalone if execution == "aot" else env)
            evidence["runs"][name] = summarize(
                output, first, workloads=WORKLOADS,
                group_sizes=(20000, 20000, 20000, 5000, 500, 500, 500, 5000),
                checksums=(1,) * len(WORKLOADS))
            (out / f"{name}.log").write_text(output + "\n", encoding="utf-8")
            print(f"{name}: 128 timing samples and 16 heap samples verified", flush=True)
    return evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="compiler next to the staged xcron package")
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
        parser.exit(1, f"xcron benchmark failed: {error}\n")


if __name__ == "__main__":
    main()
