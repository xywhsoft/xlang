"""Verify the pkg.math extension with independent floating-point and statistical references."""
import argparse
import json
import math
from fractions import Fraction
from pathlib import Path
import platform
import random
import shutil
import statistics as stats
import sys
import tempfile

from check_ml_extlibs import PLATFORM, ROOT, archive_package, compiler_identity, sha, tree, verify


BINDING = ROOT / "lib/bindings/pkg.math"


def samples():
    rng = random.Random(4291)
    cases = [
        [1e16, 1.0, -1e16], [1e16, 1e16 + 2], [0.0, 0.0], [42.0] * 11,
        [-1e130, 1e130, -1.0, 1.0], [1e-120, -2e-120, 4e-120],
    ]
    for n in (2, 3, 4, 5, 6, 7, 8, 9, 15, 16, 17, 31, 32, 33, 100, 257):
        cases.append([rng.randint(-15, 15) for _ in range(n)])
        cases.append([1e12 + rng.randint(-300, 300) / 32 for _ in range(n)])
        cases.append([rng.uniform(-1, 1) for _ in range(n)])
        cases.append([rng.uniform(-1e100, 1e100) for _ in range(n)])
    return [(x, [rng.randint(-10, 10) for _ in x]) for x in cases]


def expected(x, y):
    q = stats.quantiles(x, n=4, method="inclusive")
    metrics = [math.fsum(x), stats.mean(x), stats.pvariance(x), stats.variance(x),
            stats.pstdev(x), stats.stdev(x), stats.median(x), q[0], q[2],
            math.fsum(a * b for a, b in zip(x, y)), math.hypot(*x), math.dist(x, y)]
    # Exact rational centering also covers means between adjacent representable floats.
    n = len(x)
    a, b = list(map(Fraction, x)), list(map(Fraction, y))
    mx, my = sum(a) / n, sum(b) / n
    xx, yy = sum((t-mx)**2 for t in a), sum((t-my)**2 for t in b)
    xy = sum((u-mx)*(v-my) for u, v in zip(a, b))
    metrics.extend([float(xy / n), float(xy / (n-1))])
    if xx:
        slope = xy / xx
        metrics.extend([float(slope), float(my - mx*slope), float(my + (a[0]-mx)*slope)])
        if yy:
            metrics.append(math.copysign(math.sqrt(float(xy**2 / (xx*yy))), xy))
    return metrics


def prepare_inputs(folder, inputs):
    data = [[[format(n, ".17g") for n in column] for column in case] for case in inputs]
    (folder / "inputs.json").write_text(json.dumps(data), encoding="ascii")


def compare(folder, inputs, mode):
    path = folder / f"{mode}.csv"
    rows = path.read_text(encoding="ascii").splitlines()
    maximum = 0.0
    comparisons = 0
    for i, ((x, y), line) in enumerate(zip(inputs, rows, strict=True)):
        for j, (ref, got) in enumerate(zip(expected(x, y), map(float, line.split(",")), strict=True)):
            if not math.isclose(ref, got, rel_tol=3e-13, abs_tol=0):
                raise ValueError(f"{mode}, row {i}, metric {j}: {ref} != {got}")
            if ref:
                maximum = max(maximum, abs(got - ref) / abs(ref))
            comparisons += 1
    return {"comparisons": comparisons, "maxRelativeError": maximum, "sha256": sha(path)}


def build(work):
    package = work / "extlibs/pkg.math"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def exercise(work, package):
    inputs = samples()
    comparisons = []

    def prepare(case, source):
        if source.name == "comparison.xl":
            prepare_inputs(case, inputs)
            comparisons.append(case)
            return lambda mode: [f"{mode}.csv"]
        return []

    tests = verify(package, None, work, prepare=prepare)
    folder, = comparisons
    results = {mode: compare(folder, inputs, mode) for mode in ("jit", "aot")}
    return tests, {"python": platform.python_version(), "inputs": len(inputs),
                   "inputsSha256": sha(folder / "inputs.json"), "results": results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"pkg.math-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_pkg_math_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package)
    report = {
        "name": "pkg.math", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "statistics and vectors against Python statistics, math.fsum, hypot and dist",
                   "covariance, Pearson correlation, least-squares slope, intercept and prediction vs fractions.Fraction",
                   "cancellation, tiny data, high offsets and large finite magnitudes",
                   "Simpson integration and bisection, invalid callback results, convergence and domain errors",
                   "dotted import, legacy default arguments and exports"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"pkg.math-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or bindings changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
