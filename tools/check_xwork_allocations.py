"""Inject allocator failures into isolated source builds of xwork."""

import argparse
import json
import os
from pathlib import Path
import shutil

from check_xjwt import run, sha256
from check_xwork import BINDINGS, DEPENDENCIES


def test_package(out, name):
    package = out / "packages" / name
    shutil.copytree(BINDINGS / name, package)
    path = package / "xlang.package.json"
    manifest = json.loads(path.read_bytes())
    entries = manifest["artifact"]["cSources"]
    implementation = f"native/{name.replace('-', '_')}.c"
    if entries.count(implementation) != 1:
        raise ValueError(f"expected exactly one {name} implementation")
    entries[entries.index(implementation)] = "test/allocator/instrumented.c"
    path.write_bytes((json.dumps(manifest, indent=2) + "\n").encode())
    return package


def repeated_catalog_counts(first, total, pair):
    """Separate the one agent created per run from the edits in its loop."""
    # Each process runs one warmup edit, then either two or 160 measured edits.
    # Counters are cumulative, with no live provider allocations at either boundary.
    for sample in (first, total, pair):
        if len(sample) != 3 or sample[2] or min(sample) < 0:
            raise ValueError("unbalanced provider costs in subagent catalog")
    step = [b - 2 * a for a, b in zip(first, pair)]
    setup = [a - b for a, b in zip(first, step)]
    if min(step + setup) < 0 or total != [2 * a + 161 * b for a, b in zip(setup, step)]:
        raise ValueError("variable provider costs in subagent catalog")
    return dict(requests=step[0], bytes=step[1], live=0, setupRequests=setup[0], setupBytes=setup[1])


def measure_requests(xl, out, package, env):
    """Compare the identical workload with counters confined to the provider under test."""
    from check_xwork_bench import WORKLOADS

    source = package / "bench/workload.xl"
    text = source.read_text(encoding="utf8")
    marker = "func main(...) as int"
    if text.count(marker) != 1 or text.count("    measure(args[1]") != 2:
        raise ValueError("review provider allocation measurement boundaries")
    unit = out / "counts.xl"
    text = text.replace(marker, '''extern "xl6WorkTestAllocations" @header("test_allocator.h") @no_raise func calls() as c_size
extern "xl6WorkTestRequested" @header("test_allocator.h") @no_raise func requested() as c_size
extern "xl6WorkTestLive" @header("test_allocator.h") @no_raise func live() as c_size

''' + marker)
    text = text.replace(", mode)\n", ", mode)\n    println(calls(), requested(), live())\n")
    unit.write_bytes(text.encode())
    image = out / ("counts.exe" if os.name == "nt" else "counts")
    inputs = out / "count-inputs.json"
    run([xl, "build", unit, source.parent / "reference.c", "--inc-path", source.parent,
         "--inc-path", package / "test/allocator", "--input-report", inputs, "-o", image], out, env, timeout=300)
    trace = json.loads(inputs.read_bytes())
    used = {Path(row["path"]).resolve(): row["sha256"].lower() for row in trace["files"]}
    if not trace["complete"] or any(sha256(p) != h for p, h in used.items()):
        raise ValueError("changed provider count inputs")
    for path in (unit, source.parent / "reference.c", package / "test/allocator/instrumented.c"):
        if path not in used:
            raise ValueError(f"missing provider count input {path}")
    clean = dict(env)
    clean.pop("XLANG_PACKAGE_PATH")
    samples = {}
    for scenario in dict.fromkeys((*WORKLOADS["xwork"], *WORKLOADS["subagent"])):
        results = {}
        for kind in ("c", "xlang"):
            # These full turns each construct and close an offline model client.
            # Keep the same 160 iterations even on heavily loaded test hosts.
            timeout = 1200 if scenario in ("run", "resume-turn", "notices") else 90
            rows = run([image, kind, "160", scenario], out, clean, timeout=timeout).strip().splitlines()
            if len(rows) != 4:
                raise ValueError(f"wrong counter output for {scenario}")
            first, total = [list(map(int, row.split())) for row in rows[1::2]]
            if scenario in WORKLOADS["subagent"]:
                pair = run([image, kind, "2", scenario], out, clean, timeout=90).strip().splitlines()
                if len(pair) != 4 or list(map(int, pair[1].split())) != first:
                    raise ValueError(f"unstable warmup for {scenario}: {pair}")
                results[kind] = repeated_catalog_counts(first, total, list(map(int, pair[3].split())))
                continue
            if len(first) != 3 or first[-1] or total != [161 * v for v in first]:
                raise ValueError(f"unbalanced or variable provider costs for {scenario}: {rows}")
            results[kind] = dict(requests=first[0], bytes=first[1], live=first[2])
        if results["c"] != results["xlang"]:
            raise ValueError(f"provider allocation difference for {scenario}: {results}")
        samples[scenario] = results
        print("verified provider allocations", scenario, flush=True)
    return dict(inputsSha256=sha256(inputs), imageSha256=sha256(image), samples=samples, iterations=161)


def verify(xl, out):
    out.mkdir(parents=True)
    package = test_package(out, "xwork")
    for name in DEPENDENCIES:
        shutil.copytree(BINDINGS / name, package.parent / name)
    path = package / "xlang.package.json"
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent))
    source = package / "test/allocator/failures.xl"
    args = [source, "--inc-path", source.parent]
    image = out / ("check.exe" if os.name == "nt" else "check")
    inputs = out / "inputs.json"
    expected = f"{package.name} provider allocation rollback and retry passed"
    if run([xl, "run", *args], out, env, timeout=240).strip() != expected:
        raise ValueError("unexpected xwork allocator JIT result")
    run([xl, "build", *args, "--input-report", inputs, "-o", image], out, env, timeout=300)
    trace = json.loads(inputs.read_bytes())
    used = {Path(row["path"]).resolve(): row["sha256"].lower() for row in trace["files"]}
    if not trace["complete"] or any(sha256(p) != h for p, h in used.items()):
        raise ValueError("incomplete or changed test inputs")
    for name in (*DEPENDENCIES, "xwork"):
        original = BINDINGS / name
        root = package.parent / name
        manifest = json.loads((root / "xlang.package.json").read_bytes())
        for key in [*manifest["artifact"]["cSources"], *manifest["artifact"]["xlSources"], f"vendor/{name}.h"]:
            if used.get(root / key) != sha256(original / key):
                raise ValueError(f"wrong {name} input {key}")
    for relative in ("native/xwork.c", "test/allocator/test_allocator.h", "test/allocator/failures.xl"):
        if sha256(BINDINGS / "xwork" / relative) != sha256(package / relative):
            raise ValueError(f"wrong test fixture {relative}")
    clean = dict(env)
    clean.pop("XLANG_PACKAGE_PATH")
    for _ in range(6):
        if run([image], out, clean, timeout=90).strip() != expected:
            raise ValueError("unexpected xwork allocator standalone result")
    report = dict(compilerSha256=sha256(xl), imageSha256=sha256(image), inputsSha256=sha256(inputs),
                  provider=measure_requests(xl, out, package, env), testManifestSha256=sha256(path),
                  jit=1, standalone=6, stdout=expected)
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")
    print(expected)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    verify(args.xl.resolve(), args.out.resolve())
