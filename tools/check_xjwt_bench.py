"""Compare xjwt bindings and handwritten C in one JIT or AOT process."""

import argparse
import json
import os
from pathlib import Path
from statistics import median
import subprocess

from check_xjwt import BASELINE, BINDINGS, PACKAGE, run, sha256


WORKLOADS = ("config_sign", "hmac_verify", "header_details", "key_parse_close")
MODES = ("c", "xlang")


def summarize(lines, first_mode):
    samples = {}
    counts = {}
    for line in lines.splitlines():
        kind, *parts = line.split()
        workload, mode, *values = map(int, parts)
        if kind == "sample":
            round_id, n, ticks, frequency, checksum = values
            sample = (workload, mode, round_id)
            expected = (3 if workload == 2 else 1) * n
            if sample in samples or checksum != expected or ticks < 0 or frequency <= 0:
                raise ValueError(f"invalid timing sample: {line}")
            if n != (1 if round_id == -1 else (1000 if workload == 3 else 5000)):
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
    if len(samples) != len(WORKLOADS) * len(MODES) * 8 or len(counts) != len(WORKLOADS) * len(MODES):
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
        for case, name in enumerate(WORKLOADS)
    }


def bench(xl, out):
    baseline = json.loads(BASELINE.read_text(encoding="utf-8"))
    if sha256(PACKAGE / "vendor/xjwt.h") != baseline["products"]["xjwt"]["implementationHeader"]["sha256"]:
        raise ValueError("xjwt.h differs from the upstream baseline")
    out.mkdir(parents=True, exist_ok=False)
    source = PACKAGE / "bench"
    fixtures = PACKAGE / "test/fixtures"
    flags = [source / "workload.xl", source / "reference.c",
             "--inc-path", source, "--inc-path", PACKAGE / "include"]
    aot = out / ("xjwt-bench.exe" if os.name == "nt" else "xjwt-bench")
    report = out / "aot-input.json"
    standalone_env = dict(os.environ)
    standalone_env.pop("XLANG_PACKAGE_PATH", None)
    package_env = dict(standalone_env, XLANG_PACKAGE_PATH=str(BINDINGS))
    run([xl, "build", *flags, "--input-report", report, "-o", aot], out, package_env)
    summary = {
        "upstreamRevision": baseline["revision"],
        "compilerSha256": sha256(xl),
        "aotSha256": sha256(aot),
        "aotBuildReportSha256": sha256(report),
        "runs": {},
    }
    for execution, command, env in (("aot", [aot], standalone_env),
                                    ("jit", [xl, "run", *flags, "--"], package_env)):
        for first, label in enumerate(MODES):
            name = f"{execution}-{label}-first"
            output = run([*command, fixtures / "rsa-public-test.pem", str(first)], out, env)
            summary["runs"][name] = summarize(output, first)
            (out / f"{name}.log").write_text(output + "\n", encoding="utf-8")
            print(f"{name}: 64 timing samples and 8 heap samples verified")
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="new benchmark directory")
    args = parser.parse_args()
    try:
        out = args.out.resolve()
        summary = bench(args.xl.resolve(), out)
        evidence = out / "summary.json"
        evidence.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(evidence)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xjwt benchmark failed: {error}\n")


if __name__ == "__main__":
    main()
