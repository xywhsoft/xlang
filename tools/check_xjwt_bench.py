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
            if sample in samples or checksum != expected or ticks < 0 or frequency <= 0:
                raise ValueError(f"invalid timing sample: {line}")
            if n != (1 if round_id == -1 else group_sizes[workload]):
                raise ValueError(f"incorrect iteration count: {line}")
            samples[sample] = ticks * 1e9 / (frequency * n)
        elif kind == "counts":
            n, allocated, freed, reallocated, live_count, live_bytes = values
            sample = (workload, mode)
            if sample in counts or n != 128 or allocated != freed or live_count or live_bytes:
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


def bench(xl, out, dynamic=False, static=False, timeout=120):
    baseline = json.loads(BASELINE.read_text(encoding="utf-8"))
    package = xl.parent / "extlibs/xjwt" if dynamic or static else PACKAGE
    image = dynamic_image(package) if dynamic or static else None
    variant_manifest, archive = static_variant(package) if static else (None, None)
    if sha256(package / "vendor/xjwt.h") != baseline["products"]["xjwt"]["implementationHeader"]["sha256"]:
        raise ValueError("xjwt.h differs from the upstream baseline")
    out.mkdir(parents=True, exist_ok=False)
    source = PACKAGE / "bench"
    fixtures = PACKAGE / "test/fixtures"
    flags = [source / "workload.xl", source / "reference.c",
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
            output = run_command([*command, fixtures / "rsa-public-test.pem", str(first)], out, env)
            summary["runs"][name] = summarize(output, first)
            (out / f"{name}.log").write_text(output + "\n", encoding="utf-8")
            print(f"{name}: 64 timing samples and 8 heap samples verified")
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="new benchmark directory")
    linkage = parser.add_mutually_exclusive_group()
    linkage.add_argument("--dynamic-package", action="store_true", help="compare both modes against the staged hosted DLL/DSO")
    linkage.add_argument("--static-package", action="store_true", help="compare both modes against the staged static archive")
    parser.add_argument("--timeout", type=int, default=120, help="maximum seconds per compiler or test command")
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    try:
        out = args.out.resolve()
        summary = bench(args.xl.resolve(), out, args.dynamic_package, args.static_package, args.timeout)
        evidence = out / "summary.json"
        evidence.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(evidence)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xjwt benchmark failed: {error}\n")


if __name__ == "__main__":
    main()
