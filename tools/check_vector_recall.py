"""Check persisted CPU vector indexes against exact Python L2 results for a fixed corpus."""
import argparse
from collections import defaultdict
import heapq
import json
import os
from pathlib import Path
import shutil
import statistics
import tempfile
import zipfile

from check_core_progress import check_zip, reports
from check_ml_extlibs import ROOT, WINDOWS, XL, command, compiler_identity, sha, tree


def square_distance(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b))


def exact():
    # Match the xlang input generator. The largest squared distance is
    # 16,000,000, within the exactly representable integer range of float32.
    rows = []
    state = 20261228
    for _ in range(8192 + 128):
        row = []
        for _ in range(16):
            state = state * 48271 % 2147483647
            row.append(state % 1001 - 500)
        rows.append(row)
    data = {5000000000 + i: row for i, row in enumerate(rows[:8192]) if i != 799}
    expected = []
    for query in rows[8192:]:
        best = heapq.nsmallest(11, ((square_distance(query, row), key) for key, row in data.items()))
        if best[9][0] == best[10][0]:
            raise ValueError("Ambiguous top-10 cutoff in reference data")
        expected.append((query, {key for _, key in best[:10]}))
    return data, expected


def compare(output, data, expected):
    build = {}
    timings, hits = defaultdict(list), defaultdict(list)
    for line in output.splitlines():
        kind, *values = line.split()
        if kind == "build":
            name, duration = values
            if name in build or int(duration) < 0:
                raise ValueError(line)
            build[name] = int(duration)
        elif kind == "time":
            name, setting, duration = values
            if int(duration) < 0:
                raise ValueError(line)
            timings[name, int(setting)].append(int(duration))
        else:
            setting, *parts = map(int, values)
            key = kind, setting
            query, _ = expected[len(hits[key])]
            ids, scores = parts[::2], parts[1::2]
            if len(parts) != 20 or len(set(ids)) != 10 or scores != sorted(scores):
                raise ValueError(f"Expected ten unique hits in ascending distance order: {line}")
            if any(label not in data or square_distance(data[label], query) != score
                   for label, score in zip(ids, scores)):
                raise ValueError(f"Wrong label or squared L2 distance: {line}")
            hits[key].append(ids)
    settings = {"faiss": [1, 4, 16, 64], "hnswlib": [10, 32, 100, 256]}
    keys = {(name, parameter) for name, values in settings.items() for parameter in values}
    if set(build) != set(settings) or set(timings) != keys or set(hits) != keys:
        raise ValueError("Unexpected search configurations")
    summary = {}
    for name, values in settings.items():
        curve = []
        for setting in values:
            runs, found = timings[name, setting], hits[name, setting]
            if len(runs) != 5 or len(found) != len(expected):
                raise ValueError(f"Incomplete results for {name} at {setting}")
            matched = sum(len(truth.intersection(row)) for (_, truth), row in zip(expected, found))
            curve.append({"parameter": setting, "matched": matched, "recallAt10": matched / 1280,
                          "medianMs": statistics.median(runs), "runsMs": runs})
        if name == "faiss" and curve[-1]["matched"] != 1280:
            raise ValueError("IVFFlat must match exhaustive search when scanning every list")
        if name == "hnswlib" and curve[-1]["recallAt10"] < 0.98:
            raise ValueError("HNSW high-ef regression on this fixed corpus")
        summary[name] = {"buildMs": build[name], "curve": curve}
    return summary, hits


def stage(work):
    index = reports(ROOT, (ROOT / "docs/extlib-core-progress.md").read_text(encoding="utf-8"))
    inputs = {}
    for name in ("faiss", "hnswlib"):
        sources = tree(ROOT / "lib/bindings" / name)
        matches = [(link, data) for link, report, data in index[name]
                   if data["sources"] == sources and not report["installed"]]
        if len(matches) != 1:
            raise ValueError(f"Expected a single matching Windows candidate for {name}")
        link, data = matches[0]
        check_zip(name, data, True)
        with zipfile.ZipFile(data["archive"]) as archive:
            for member in archive.namelist():
                if not member.startswith(f"extlibs/{name}/") or ".." in Path(member).parts:
                    raise ValueError(member)
                archive.extract(member, work)
        dll = work / f"extlibs/{name}/native/xlang_{name}.dll"
        if sha(dll) != data["nativeSha256"]:
            raise ValueError(f"Wrong DLL for {name}")
        inputs[name] = {"provenance": link, "archiveSha256": data["archiveSha256"],
                        "nativeSha256": data["nativeSha256"],
                        "version": json.loads((dll.parents[1] / "xlang.package.json").read_text())["version"]}
    return inputs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True, help="External directory for runs and logs")
    args = parser.parse_args()
    base = args.work.resolve()
    if not WINDOWS or base.is_relative_to(ROOT):
        parser.error("Run on Windows with a work directory outside the repository")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="vector-recall-", dir=base))
    print(work, flush=True)
    source = ROOT / "tools/fixtures/vector_recall.xl"
    builders = [Path(__file__).resolve(), source, ROOT / "tools/check_core_progress.py",
                ROOT / "tools/check_ml_extlibs.py"]
    compiler = compiler_identity()
    tool_hashes = {p.relative_to(ROOT).as_posix(): sha(p) for p in builders}
    candidates = stage(work)
    # Separate runtime processes, each with its own saved files and local thread settings.
    local = dict(os.environ, OMP_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1")
    env = dict(local, XLANG_PACKAGE_PATH=str(work / "extlibs"))
    command([XL, "check", source], work, env)
    data, expected = exact()
    results = {}
    reference = None
    for mode in ("AOT", "JIT"):
        case = work / mode
        case.mkdir()
        if mode == "AOT":
            binary = case / "recall.exe"
            command([XL, "build", source, "-o", binary], case, env)
            for name in candidates:
                shutil.copy2(work / f"extlibs/{name}/native/xlang_{name}.dll", case)
            output = command([binary], case, local)
        else:
            output = command([XL, "run", source], case, env)
        log = case / "output.txt"
        log.write_text(output, encoding="utf-8", newline="\n")
        summary, hits = compare(output, data, expected)
        if reference is not None and hits != reference:
            raise ValueError("JIT and AOT returned different ordered IDs")
        reference = hits
        results[mode] = {"search": summary, "logSha256": sha(log),
                         "savedBytes": {path.name: path.stat().st_size for path in case.glob("vectors.*")}}
        for name, row in summary.items():
            print(mode, name, [(v["parameter"], v["matched"], v["medianMs"]) for v in row["curve"]], flush=True)
    if compiler != compiler_identity() or any(sha(ROOT / key) != digest for key, digest in tool_hashes.items()):
        raise ValueError("Tools changed during verification")
    report = {"platform": "win_x64", "installed": False, "packages": candidates, "compiler": compiler,
              "builders": tool_hashes, "work": work.as_posix(), "results": results,
              "data": {"seed": 20261228, "rows": 8192, "dimensions": 16, "removed": 5000000799,
                       "queries": 128, "k": 10, "metric": "squared L2", "oracle": "Python exhaustive integers"},
              "method": {"faiss": "IVFFlat 64 lists, probes, searchBatch",
                         "hnswlib": "M=12 efConstruction=100, efSearch, repeated search",
                         "timing": "ms per 128 queries after warmup, five runs, includes xlang result materialization",
                         "environment": {"OMP_NUM_THREADS": 1, "OPENBLAS_NUM_THREADS": 1}},
              "checks": ["check", "AOT", "JIT", "delete, save and reload", "unique labels and exact scores",
                         "same ordered results in JIT and AOT", "top-10 recall on a fixed corpus"]}
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("Verified 10240 returned hits per mode", flush=True)


if __name__ == "__main__":
    main()
