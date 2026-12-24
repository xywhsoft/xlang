"""Compare xjwt bindings and handwritten C in one JIT or AOT process."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
from statistics import median
import subprocess

from check_xjwt import (BASELINE, BINDINGS, PACKAGE, binary_imports, dynamic_image,
                        prepare_dynamic_deployment, run, sha256, static_variant)


WORKLOADS = ("config_sign", "hmac_verify", "header_details", "key_parse_close")
MODES = ("c", "xlang")


def summarize(lines, first_mode, *, workloads=WORKLOADS, group_sizes=(5000, 5000, 5000, 1000),
              checksums=(1, 1, 3, 1)):
    if first_mode not in (0, 1):
        raise ValueError("invalid starting mode")
    samples = {}
    counts = {}
    for line in lines.splitlines():
        kind, *parts = line.split()
        workload, mode, *values = map(int, parts)
        if not 0 <= workload < len(workloads) or not 0 <= mode < len(MODES):
            raise ValueError(f"invalid benchmark workload or mode: {line}")
        if kind == "sample":
            round_id, n, ticks, frequency, checksum = values
            sample = (workload, mode, round_id)
            expected = checksums[workload] * n
            if (round_id not in range(-1, 7) or sample in samples or checksum != expected
                    or ticks < 0 or frequency <= 0):
                raise ValueError(f"invalid timing sample: {line}")
            if n != (1 if round_id == -1 else group_sizes[workload]):
                raise ValueError(f"incorrect iteration count: {line}")
            # The first warm pair uses the initial order. Later pairs alternate.
            first = (first_mode + max(0, round_id)) % 2
            paired = (workload, 1 - mode, round_id) in samples
            if not paired and mode != first:
                raise ValueError(f"wrong timing pair order: {line}")
            samples[sample] = ticks * 1e9 / (frequency * n)
        elif kind == "counts":
            n, allocated, freed, reallocated, live_count, live_bytes = values
            sample = (workload, mode)
            if (sample in counts or n != 128 or min(allocated, freed, reallocated) < 0
                    or allocated != freed or live_count or live_bytes):
                raise ValueError(f"invalid heap sample: {line}")
            counts[sample] = {
                "allocations": allocated,
                "frees": freed,
                "reallocations": reallocated,
            }
        else:
            raise ValueError(f"unrecognized benchmark output: {line}")
    if len(samples) != len(workloads) * len(MODES) * 8 or len(counts) != len(workloads) * len(MODES):
        raise ValueError("incomplete benchmark samples")
    return {
        name: {
            label: {
                "initialNs": samples[case, mode, -1],
                "measuredFirst": mode == first_mode,
                "medianWarmNs": median(samples[case, mode, round_id] for round_id in range(7)),
                "heapFor128WarmCalls": counts[case, mode],
            }
            for mode, label in enumerate(MODES)
        }
        for case, name in enumerate(workloads)
    }


REUSE_WORKLOADS = ("prepared_config_sign", "reuse_key", "reuse_jwks")


def summarize_reuse(output, first):
    """Separate the hot loop from creating, closing and releasing each handle."""
    phases = {}
    samples = []
    for line in output.splitlines():
        if not line.startswith("phase "):
            samples.append(line)
            continue
        kind, mode, stage, alloc, free, realloc, live, size = map(int, line.split()[1:])
        key = (kind, mode, stage)
        if (kind not in (1, 2) or mode not in (0, 1) or stage not in (1, 2, 3)
                or key in phases or min(alloc, free, realloc) < 0 or alloc - free != live):
            raise ValueError(f"invalid lifetime sample: {line}")
        phases[key] = dict(allocations=alloc, frees=free, reallocations=realloc,
                           liveCountDelta=live, liveBytesDelta=size)
    if len(phases) != 12:
        raise ValueError("incomplete lifetime samples")
    costs = summarize("\n".join(samples), first, workloads=REUSE_WORKLOADS,
                      group_sizes=(500, 32, 32), checksums=(1, 1, 1))
    for kind, name in enumerate(REUSE_WORKLOADS):
        pair = costs[name]
        if pair["c"]["heapFor128WarmCalls"] != pair["xlang"]["heapFor128WarmCalls"]:
            raise ValueError(f"additional heap activity in {name}")
        if kind == 0:
            continue
        for mode, label in enumerate(MODES):
            lifetime = {}
            count = size = 0
            for stage, step in enumerate(("parse", "close", "scopeExit"), start=1):
                values = phases[kind, mode, stage]
                lifetime[step] = values
                count += values["liveCountDelta"]
                size += values["liveBytesDelta"]
                if count < 0 or size < 0 or (stage == 1 and not count):
                    raise ValueError(f"invalid {name} {label} balance at {step}")
            if count or size:
                raise ValueError(f"outstanding {name} {label} allocations")
            pair[label]["lifetime"] = lifetime
    return costs


def bench(xl, out, dynamic=False, static=False, timeout=120, *, reuse=False):
    baseline = json.loads(BASELINE.read_text(encoding="utf-8"))
    package = xl.parent / "extlibs/xjwt" if dynamic or static else PACKAGE
    image = dynamic_image(package) if dynamic or static else None
    variant_manifest, archive = static_variant(package) if static else (None, None)
    if sha256(package / "vendor/xjwt.h") != baseline["products"]["xjwt"]["implementationHeader"]["sha256"]:
        raise ValueError("xjwt.h differs from the upstream baseline")
    out.mkdir(parents=True, exist_ok=False)
    source = PACKAGE / "bench"
    fixtures = PACKAGE / "test/fixtures"
    inputs_to_run = [fixtures / "rsa-public-test.pem"]
    if reuse:
        inputs_to_run.extend([fixtures / "jwks-test.json", fixtures / "rsa-private-test.pem"])
    flags = [source / ("reuse.xl" if reuse else "workload.xl"), source / "reference.c",
             "--inc-path", source, "--inc-path", package / "include"]
    if dynamic:
        flags.extend(["--native-linkage", "dynamic"])
    elif static:
        flags.extend(["--native-linkage", "static"])
    aot = out / ("xjwt-bench.exe" if os.name == "nt" else "xjwt-bench")
    report = out / "aot-input.json"
    standalone_env = dict(os.environ)
    standalone_env.pop("XLANG_PACKAGE_PATH", None)
    package_env = standalone_env if dynamic or static else dict(standalone_env, XLANG_PACKAGE_PATH=str(BINDINGS))
    run_command = partial(run, timeout=timeout)
    run_command([xl, "build", *flags, "--input-report", report, "-o", aot], out, package_env)
    summary = {
        "upstreamRevision": baseline["revision"],
        "compilerSha256": sha256(xl),
        "aotSha256": sha256(aot),
        "aotBuildReportSha256": sha256(report),
        "runs": {},
    }
    if reuse:
        summary["fixtures"] = {p.name: sha256(p) for p in inputs_to_run}
        summary["sources"] = {p.name: sha256(p) for p in [*flags[:2], source / "reference.h"]}
    if dynamic or static:
        inputs = json.loads(report.read_bytes())
        files = {Path(item["path"]).resolve() for item in inputs["files"]}
        if not inputs["complete"] or (package / "native/xjwt.c").resolve() in files:
            raise ValueError("the artifact benchmark did not use its prebuilt native provider")
    if dynamic:
        if image not in files:
            raise ValueError("the benchmark did not link the dynamic xjwt provider")
        standalone_env, imports = prepare_dynamic_deployment(aot, image, out, standalone_env, run_command)
        summary["nativeImageSha256"] = sha256(image)
        summary["nativeImports"] = imports
    elif static:
        imports = binary_imports(aot, out, standalone_env, run_command)
        if {archive, variant_manifest} - files or image in files or image.name in imports:
            raise ValueError("the benchmark did not link the static xjwt provider exclusively")
        summary["nativeArchiveSha256"] = sha256(archive)
        summary["nativeImports"] = imports
    for execution, command, env in (("aot", [aot], standalone_env),
                                    ("jit", [xl, "run", *flags, "--"], package_env)):
        for first, label in enumerate(MODES):
            name = f"{execution}-{label}-first"
            output = run_command([*command, *inputs_to_run, str(first)], out, env)
            (out / f"{name}.log").write_text(output + "\n", encoding="utf-8")
            summary["runs"][name] = summarize_reuse(output, first) if reuse else summarize(output, first)
            if reuse:
                print(f"{name}: 48 timing, 6 heap and 12 lifetime samples verified")
            else:
                print(f"{name}: 64 timing samples and 8 heap samples verified")
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="new benchmark directory")
    linkage = parser.add_mutually_exclusive_group()
    linkage.add_argument("--dynamic-package", action="store_true", help="compare both modes against the staged hosted DLL/DSO")
    linkage.add_argument("--static-package", action="store_true", help="compare both modes against the staged static archive")
    parser.add_argument("--reuse", action="store_true",
                        help="measure prepared sign inputs and reused Key/Jwks, with separate lifetime counters")
    parser.add_argument("--timeout", type=int, default=120, help="maximum seconds per compiler or test command")
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    try:
        out = args.out.resolve()
        summary = bench(args.xl.resolve(), out, args.dynamic_package, args.static_package, args.timeout, reuse=args.reuse)
        evidence = out / "summary.json"
        evidence.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(evidence)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xjwt benchmark failed: {error}\n")


if __name__ == "__main__":
    main()
