"""Verify an unpacked vectordb package, snapshots and exact filtered nearest neighbors."""
import argparse
import json
import math
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import time

from check_core_extlibs import reference_case
from check_embeddings_extlib import peak_reader
from check_ml_extlibs import (PLATFORM, ROOT, WINDOWS, XL, archive_package, command, compiler_identity,
                              sha, tree, verify)


BINDING = ROOT / "lib/bindings/vectordb"
REFERENCE = ROOT / "tools/fixtures/vectordb_reference.xl"
TAG_QUERY = ROOT / "tools/fixtures/vectordb_tags.xl"
SNAPSHOT = ROOT / "tools/fixtures/vectordb_snapshot.xl"
ROWS = 4097
LARGE_ROWS = 25000


def build(work):
    package = work / "extlibs/vectordb"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def vector(i):
    return [((i * (i * (j + 1) + j + 13) + 29 * j**2) % (1009 + 2*j) - 500) / 8 for j in range(16)]


def score(metric, row, query):
    if metric == "euclidean":
        return math.dist(row, query)
    if metric == "manhattan":
        return math.fsum(abs(a - b) for a, b in zip(row, query))
    dot = math.fsum(a * b for a, b in zip(row, query))
    return dot if metric == "dot" else dot / (math.hypot(*row) * math.hypot(*query))


def check_snapshot(path, metric, rows):
    seen = set()
    with path.open(encoding="utf-8") as data:
        if next(data) != "XLVDB2\n" or json.loads(next(data)) != {
                "count": len(rows), "measure": metric, "dimensions": 16}:
            raise ValueError(f"Unexpected header in {path}")
        for line in data:
            record = json.loads(line)
            key = record["id"]
            i = int(key[1:])
            if key in seen or record["tags"] != {"group": str(i % 7), "area": str(i % 3)}:
                raise ValueError(f"Duplicate key or incorrect metadata: {key}")
            seen.add(key)
            expected = rows[key]
            divisor = math.hypot(*expected) if metric == "cosine" else 1
            if len(record["values"]) != 16 or not all(
                    math.isclose(a, b / divisor, rel_tol=1e-13, abs_tol=1e-15)
                    for a, b in zip(record["values"], expected)):
                raise ValueError(f"Vector mismatch in {path}: {key}")
        if len(seen) != len(rows):
            raise ValueError(f"Missing rows in {path}")


def check_output(output, count):
    rows = {f"r{i}": vector(i) for i in range(count)}
    filtered = sorted(key for key in rows if int(key[1:]) % 7 == 2 and int(key[1:]) % 3 == 1)
    lines = iter(output.read_text(encoding="utf-8").splitlines())
    snapshots = {}
    for metric in ("cosine", "dot", "euclidean", "manhattan"):
        path = output.with_name(output.name + f".{metric}.vdb")
        check_snapshot(path, metric, rows)
        snapshots[metric] = path.stat().st_size
        if next(lines) != f"{metric} {len(filtered)}":
            raise ValueError(f"{metric}: unexpected filtered count")
        for key in filtered[:46]:
            if next(lines) != f"{key} 2 1":
                raise ValueError(f"{metric}: wrong page at {key}")
        sign = 1 if metric in ("euclidean", "manhattan") else -1
        for keys in (rows, filtered):
            for delta in (17, 26, 41):
                query = vector(count + delta)
                hits = sorted((sign * score(metric, rows[key], query), key) for key in keys)
                for value, key in hits[:20]:
                    name, actual = next(lines).split()
                    if name != key or not math.isclose(float(actual), sign * value, rel_tol=1e-12, abs_tol=1e-14):
                        raise ValueError(f"{metric}: expected {key} {sign*value}, got {name} {actual}")
        # Rank all eligible rows, then gather by first occurrence of the group.
        area = [key for key in rows if int(key[1:]) % 3 == 1]
        for delta in (17, 26, 41):
            query = vector(count + delta)
            ordered = sorted((sign * score(metric, rows[key], query), key) for key in area)
            groups = {}
            for value, key in ordered:
                group = str(int(key[1:]) % 7)
                groups.setdefault(group, []).append((key, sign * value))
            for group in list(groups)[:5]:
                for key, expected in groups[group][:4]:
                    label, name, actual = next(lines).split()
                    if (label != group or name != key
                            or not math.isclose(float(actual), expected, rel_tol=1e-12, abs_tol=1e-14)):
                        raise ValueError(f"{metric}: wrong grouped result for {group}/{key} at offset {delta}")
        # Reconstruct examples from original input, independently of snapshot order and values.
        def center(ids):
            vectors = [rows[key] for key in ids]
            if metric == "cosine":
                vectors = [[x / math.hypot(*v) for x in v] for v in vectors]
            return [math.fsum(col) / len(ids) for col in zip(*vectors)]

        for keys, liked, avoided in ((rows, ["r16"], []), (filtered, ["r16", "r37"], []),
                                     (area, ["r16", "r37"], ["r58", "r79"])):
            query = center(liked)
            if avoided:
                query = [2 * x - y for x, y in zip(query, center(avoided))]
            excluded = set(liked + avoided)
            ordered = sorted((sign * score(metric, rows[key], query), key) for key in keys if key not in excluded)
            for value, key in ordered[:20]:
                name, actual = next(lines).split()
                if name != key or not math.isclose(float(actual), sign * value, rel_tol=1e-12, abs_tol=1e-14):
                    raise ValueError(f"{metric}: recommendation for {liked}/{avoided} expected {key}, got {name}")
    if next(lines, None) is not None:
        raise ValueError("Extra results")
    return {"rowsPerMetric": count, "dimensions": 16, "filteredRows": len(filtered),
            "queries": 24, "hitsChecked": 480, "streamedFilteredHitsChecked": 240, "pageIdsChecked": 184, "snapshotBytes": snapshots,
            "groupQueries": 12, "groupsChecked": 60, "groupHitsChecked": 240,
            "exampleQueries": 12, "exampleHitsChecked": 240}


def snapshot_performance(work, package, count=8193, width=256):
    """Compare separate-process peaks and verify all rows and rankings independently."""
    binary = work / ("snapshot.exe" if WINDOWS else "snapshot")
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent))
    command([XL, "check", SNAPSHOT], work, env)
    command([XL, "build", SNAPSHOT, "-o", binary], work, env)
    path = work / "matrix.vdb"
    timings = {}
    for mode in ("write", "scan", "load"):
        output = work / f"snapshot-{mode}.txt"
        start = time.monotonic()
        with output.open("wb") as log, subprocess.Popen(
                [binary, mode, path, str(count), str(width)], cwd=work, stdout=log,
                stderr=subprocess.STDOUT) as proc:
            try:
                sample = peak_reader(proc)
                peak = 0
                while proc.poll() is None:
                    peak = max(peak, sample())
                    if time.monotonic() - start > 1500:
                        raise TimeoutError(f"Snapshot {mode} timed out")
                    time.sleep(0.03)
                peak = max(peak, sample())
            finally:
                if proc.poll() is None:
                    proc.kill()
        if proc.returncode:
            raise RuntimeError(f"Snapshot {mode} failed: {output.read_bytes()[:400]!r}")
        timings[mode] = {"elapsedSeconds": round(time.monotonic() - start, 3), "peakResidentBytes": peak or None}

    def cells(i):
        return [(i * (i * (j + 1) + j + 13) + 29 * j**2) % (1009 + 2*j) - 500 for j in range(width)]

    queries = [cells(count + offset) for offset in (17, 26, 41)]
    rankings = [[] for _ in queries]
    with path.open(encoding="utf-8") as data:
        if next(data) != "XLVDB2\n" or json.loads(next(data)) != {
                "count": count, "measure": "dot", "dimensions": width}:
            raise ValueError("Invalid streamed snapshot header")
        for i in range(count):
            key = f"r{i}"
            row = cells(i)
            if json.loads(next(data)) != {"id": key, "values": row, "tags": {"group": str(i % 7)}}:
                raise ValueError(f"Streamed record mismatch at {key}")
            for query, scores in zip(queries, rankings):
                scores.append((-sum(a * b for a, b in zip(row, query)), key))
        if next(data, None) is not None:
            raise ValueError("Unexpected trailing record")

    expected = [(key, -score) for scores in rankings for score, key in sorted(scores)[:20]]
    for mode in ("scan", "load"):
        lines = (work / f"snapshot-{mode}.txt").read_text(encoding="utf-8").splitlines()
        actual = [(key, float(score)) for key, score in (line.split() for line in lines)]
        if actual != expected:
            raise ValueError(f"Snapshot {mode} and integer reference disagree")
    return {"rows": count, "dimensions": width, "queries": len(queries), "hitsPerMethod": len(expected),
            "snapshotBytes": path.stat().st_size, "snapshotSha256": sha(path), "modes": timings}


def tag_performance(work, package):
    binary = work / ("tag-query.exe" if WINDOWS else "tag-query")
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent))
    command([XL, "build", TAG_QUERY, "-o", binary], work, env)
    run = subprocess.run([binary, str(ROWS)], cwd=work, check=True, timeout=900,
                         capture_output=True, encoding="utf-8")
    times, hits = run.stdout.splitlines()
    scan_ms, build_ms, indexed_ms = map(int, times.split())
    wanted = []
    for n in range(96):
        shard = n * 13 % 101
        top = ROWS - 1 - (ROWS - 1 - shard) % 101
        wanted.extend(f"r{top - 101 * k}" for k in range(5))
    if hits.split(",") != wanted:
        raise ValueError("Indexed or exhaustive scan differed from expected IDs")
    return {"rows": ROWS, "tagValues": 101, "queries": 96, "hitsPerMethod": len(wanted),
            "scanMs": scan_ms, "buildMs": build_ms, "indexedMs": indexed_ms}


def precision_reference(work):
    """Use cancellation permutations and an independent high-precision cosine."""
    from decimal import Decimal, localcontext
    from itertools import permutations

    source = work / "precision_reference.xl"
    lines = ['import vectordb', '',
             'func checkDot(array<float> values, float target)',
             '    auto db = vectordb.Index(3,"dot")',
             '    db.upsert("a",values)',
             '    assert db.search([1.0,1.0,1.0],1)[0].score == target',
             'end', '',
             'func checkCosine(array<float> values, float target)',
             '    auto db = vectordb.Index(3)',
             '    db.upsert("a",values)',
             '    float result = db.search([1.0,1.0,1.0],1)[0].score',
             '    assert result >= -1.0 and result <= 1.0',
             '    assert math.abs(result-target) <= 1.1102230246251565e-16',
             'end', '']
    dots = cosines = 0
    for exponent in (55, 80, 150, 400, 800, 1000):
        large = 2.0 ** exponent
        for small in (0.25, -3.0):
            for row in permutations((large, small, -large)):
                lines.append(f"checkDot({json.dumps(row)}, {math.fsum(row)!r})")
                dots += 1
    with localcontext() as ctx:
        ctx.prec = 80
        for exponent in range(10, 34):
            for side in (1, -1):
                for sign in (1, -1):
                    row = [float(sign), float(sign), sign * (1.0 + side * 2.0 ** -exponent)]
                    values = [Decimal.from_float(x) for x in row]
                    target = sum(values) / (3 * sum(x*x for x in values)).sqrt()
                    lines.append(f"checkCosine({json.dumps(row)}, {float(target)!r})")
                    cosines += 1
    source.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    return source, {"dotProducts": dots, "cosines": cosines, "decimalDigits": 80, "cosineAbsTolerance": 2.0**-53}


def exercise(work, package):
    outputs = {}
    precision, precision_info = precision_reference(work)
    extra = [reference_case(work), (REFERENCE, ""), (precision, "")]
    samples = (package / "README.md").read_text(encoding="utf-8").split("```xlang\n")[1:]
    if not samples:
        raise ValueError("Missing vectordb README example")
    for index, sample in enumerate(samples):
        example = work / f"readme-{index}.xl"
        example.write_text(sample.split("```", 1)[0], encoding="utf-8")
        extra.append((example, ""))

    def prepare(case, source):
        if source == REFERENCE:
            def arguments(mode):
                outputs[mode] = case / (mode + ".txt")
                return [str(ROWS), outputs[mode]]
            return arguments
        return []

    tests = verify(package, None, work, prepare=prepare, extra=extra, run_timeout=1200)
    reference = {mode: check_output(output, ROWS) for mode, output in outputs.items()}
    if reference["jit"] != reference["aot"]:
        raise ValueError("JIT and AOT differ")
    binary = work / ("benchmark.exe" if WINDOWS else "benchmark")
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent))
    command([XL, "build", REFERENCE, "-o", binary], work, env)
    output = work / "large.txt"
    start = time.monotonic()
    with subprocess.Popen([binary, str(LARGE_ROWS), output], cwd=work) as proc:
        try:
            sample = peak_reader(proc)
            peak = 0
            while proc.poll() is None:
                peak = max(peak, sample())
                if time.monotonic() - start > 3000:
                    raise TimeoutError("Large vector index run timed out")
                time.sleep(0.02)
            peak = max(peak, sample())
            if proc.returncode:
                raise RuntimeError(f"AOT run failed with {proc.returncode}")
        finally:
            if proc.poll() is None:
                proc.kill()
    duration = time.monotonic() - start
    large = check_output(output, LARGE_ROWS)
    large.update(elapsedSeconds=round(duration, 3), peakResidentBytes=peak or None)
    print(large, flush=True)
    return tests, reference, large, precision_info


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Use an external work directory")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"vectordb-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_vectordb_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py",
                 "fixtures/vectordb_reference.xl", "fixtures/vectordb_tags.xl", "fixtures/vectordb_snapshot.xl",
                 "check_embeddings_extlib.py")}
    archive, package = build(work)
    tests, reports, measurements, precision_info = exercise(work, package)
    report = {
        "name": "vectordb", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "snapshotAot": snapshot_performance(work, package),
        "tagIndexAot": tag_performance(work, package),
        "precision": precision_info,
        "reference": reports, "largeIndexAot": measurements, "builders": builders,
        "checks": ["check", "JIT", "AOT", "legacy JSON and row-oriented snapshots with tags",
                   "invalid batches, filters, limits, interrupted snapshots and invalid field types",
                   "compensated dot sums vs math.fsum and endpoint cosines vs 80-digit Decimal",
                   "Python snapshot validation and independent top-k scoring with and without filters",
                   "equality indexes, tag changes, query parity and AOT timings for 96 filtered queries",
                   "grouped search vs complete sorted lists for four metrics with indexed area filtering",
                   "lookup by ID, positive means and negative examples vs Python ranking for all metrics",
                   "one-pass filtered scans against in-memory hits and full Python sorting for four metrics",
                   "streaming write and exact batch scan vs load, independent process peaks and integer rankings",
                   "ID pagination, deterministic ties and inclusive thresholds",
                   "25000 vectors per metric, four build/save/load/query cycles in a separate AOT process"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"vectordb-{PLATFORM}-repeat-", dir=base))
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
