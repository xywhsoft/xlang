"""Check persisted CPU vector indexes against exhaustive integer L2 or word cosine results."""
import argparse
from collections import defaultdict
import heapq
import json
import math
import os
from pathlib import Path
import shutil
import statistics
import struct
import tempfile

from check_core_progress import check_contents, check_zip, current_report, reports, retained_zip
from check_ml_extlibs import ROOT, WINDOWS, XL, command, compiler_identity, sha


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


def stage(work, store=None, words=False):
    from stage_core_extlibs import unpack
    index = reports(ROOT, (ROOT / "docs/extlib-core-progress.md").read_text(encoding="utf-8"))
    inputs = {}
    for name in (("faiss", "hnswlib", "embeddings") if words else ("faiss", "hnswlib")):
        link, report, data = current_report(ROOT, name, index)
        if report["installed"] is not False:
            raise ValueError(f"Expected an uninstalled candidate for {name}")
        native = name != "embeddings"
        if store is None:
            check_zip(name, data, native)
            archive = Path(data["archive"])
        else:
            archive = retained_zip(store, data)
        package = unpack(archive, data["archiveSha256"], name, work)
        check_contents(name, data, native, archive)
        inputs[name] = {"provenance": link, "archiveSha256": data["archiveSha256"],
                        "version": json.loads((package / "xlang.package.json").read_text())["version"]}
        if native:
            dll = package / f"native/xlang_{name}.dll"
            if sha(dll) != data["nativeSha256"]:
                raise ValueError(f"Wrong DLL for {name}")
            inputs[name]["nativeSha256"] = data["nativeSha256"]
    return inputs


def word_reference(path):
    """Decode the pinned binary independently and rank the non-query vocabulary by cosine."""
    from check_embeddings_extlib import BINARY_SHA
    if sha(path) != BINARY_SHA:
        raise ValueError("Expected Gensim 4.3.3 euclidean_vectors.bin")
    payload = path.read_bytes()
    header, body = payload.split(b"\n", 1)
    count, width = map(int, header.split())
    decoder = struct.Struct(f"<{width}f")
    rows = []
    pos = 0
    for _ in range(count):
        start = body.index(b" ", pos) + 1
        vector = decoder.unpack_from(body, start)
        norm = math.hypot(*vector)
        rows.append([x / norm for x in vector])
        pos = start + decoder.size
    if pos != len(body) or (count, width) != (2747, 10):
        raise ValueError("Unexpected binary vector table")
    data = {i: row for i, row in enumerate(rows) if i % 43 and i != 799}
    references = []
    for query in rows[::43]:
        scores = {key: math.fsum(a*b for a, b in zip(query, row)) for key, row in data.items()}
        best = heapq.nlargest(11, scores, key=scores.get)
        if scores[best[9]] - scores[best[10]] <= 4e-6:
            raise ValueError("Ambiguous cosine cutoff")
        references.append((scores, set(best[:10])))
    return references


def compare_words(output, references):
    # Recompute the top ten using every eligible label, even when no
    # eligible result is among the ten best global matches.
    selected = []
    for scores, _ in references:
        subset = {i: v for i, v in scores.items() if i % 17 == 0 and i % 5 != 0}
        top = heapq.nlargest(11, subset, key=subset.get)
        if len(top) < 11 or subset[top[9]] - subset[top[10]] <= 4e-6:
            raise ValueError("Ambiguous or incomplete filtered reference")
        selected.append((subset, set(top[:10])))
    profiles = dict.fromkeys(("words", "ivf4", "ivf32", "ef10", "ef100"), references)
    profiles["filtered32"] = selected
    profiles["filtered100"] = selected
    hits = {name: [] for name in profiles}
    for line in output.splitlines():
        name, *parts = line.split()
        if name not in hits or len(parts) != 20 or len(hits[name]) >= len(references):
            raise ValueError(f"Invalid word recall output: {line}")
        expected, _ = profiles[name][len(hits[name])]
        ids = list(map(int, parts[::2]))
        scores = list(map(float, parts[1::2]))
        if len(set(ids)) != 10 or scores != sorted(scores, reverse=True):
            raise ValueError(f"Wrong order or duplicate labels: {line}")
        tolerance = 1e-12 if name == "words" else 2e-6
        if any(i not in expected or not math.isclose(score, expected[i], rel_tol=0, abs_tol=tolerance)
               for i, score in zip(ids, scores)):
            raise ValueError(f"Invalid label or cosine score: {line}")
        hits[name].append(ids)
    summary = {}
    total = len(references) * 10
    for name, rows in hits.items():
        if not total or len(rows) != len(references):
            raise ValueError(f"Incomplete results for {name}")
        matched = sum(len(truth.intersection(row)) for (_, truth), row in zip(profiles[name], rows))
        if name in ("words", "ivf32", "filtered32") and matched != total:
            raise ValueError(f"Exhaustive search changed for {name}")
        summary[name] = {"matched": matched, "total": total, "recallAt10": matched / total}
    outside = sum(set(scores).isdisjoint(truth) for (scores, _), (_, truth) in zip(selected, references))
    for name in ("filtered32", "filtered100"):
        summary[name]["eligible"] = len(selected[0][0])
        summary[name]["queriesWithNoEligibleGlobalTop10"] = outside
    return summary, hits


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True, help="External directory for receipts and scratch")
    parser.add_argument("--store", type=Path, help="Use verified retained candidate ZIPs")
    parser.add_argument("--words", type=Path, help="Evaluate cosine search on Gensim euclidean_vectors.bin")
    args = parser.parse_args()
    base = args.work.resolve()
    if not WINDOWS or base.is_relative_to(ROOT):
        parser.error("Run on Windows with a work directory outside the repository")
    base.mkdir(parents=True, exist_ok=True)
    print(verify_in_temp(base, args.store, args.words), flush=True)


def verify_in_temp(base, store, words):
    with tempfile.TemporaryDirectory(prefix=".vector-recall-", dir=base) as directory:
        work = Path(directory).resolve()
        if work.parent != base:
            raise ValueError("Unexpected vector recall directory")
        print(work, flush=True)
        report = exercise(work, store, words)
        receipt = base / (work.name[1:] + ".json")
    if work.exists():
        raise RuntimeError("Vector recall temporary directory remains")
    report["scratchRemoved"] = True
    with receipt.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(report, stream, indent=2)
        stream.write("\n")
    return receipt


def exercise(work, store, words):
    source = ROOT / ("tools/fixtures/vector_words.xl" if words else "tools/fixtures/vector_recall.xl")
    builders = [Path(__file__).resolve(), source, ROOT / "tools/check_core_progress.py",
                ROOT / "tools/check_ml_extlibs.py", ROOT / "tools/stage_core_extlibs.py"]
    arguments = []
    if words:
        builders.append(ROOT / "tools/check_embeddings_extlib.py")
        sample = work / "vectors.bin"
        shutil.copyfile(words, sample)
        arguments.append(sample)
    compiler = compiler_identity()
    tool_hashes = {p.relative_to(ROOT).as_posix(): sha(p) for p in builders}
    candidates = stage(work, store, words is not None)
    # Separate runtime processes, each with its own saved files and local thread settings.
    local = dict(os.environ, OMP_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1",
                 TMP=str(work), TEMP=str(work), TMPDIR=str(work))
    env = dict(local, XLANG_PACKAGE_PATH=str(work / "extlibs"))
    command([XL, "check", source], work, env)
    if words:
        expected = word_reference(sample)
    else:
        data, expected = exact()
    results = {}
    reference = None
    # The word fixture also scans the entire vocabulary in xlang for each query.
    run_timeout = 900 if words else 240
    for mode in ("AOT", "JIT"):
        case = work / mode
        case.mkdir()
        if mode == "AOT":
            binary = case / "recall.exe"
            command([XL, "build", source, "-o", binary], case, env)
            for name in ("faiss", "hnswlib"):
                shutil.copy2(work / f"extlibs/{name}/native/xlang_{name}.dll", case)
            output = command([binary, *arguments], case, local, timeout=run_timeout)
        else:
            output = command([XL, "run", source, *(["--", *arguments] if arguments else [])],
                             case, env, timeout=run_timeout)
        log = case / "output.txt"
        log.write_text(output, encoding="utf-8", newline="\n")
        summary, hits = compare_words(output, expected) if words else compare(output, data, expected)
        if reference is not None and hits != reference:
            raise ValueError("JIT and AOT returned different ordered IDs")
        reference = hits
        results[mode] = {"search": summary, "logSha256": sha(log),
                         "savedBytes": {path.name: path.stat().st_size for path in case.glob("vectors.*")}}
        if words:
            print(mode, summary, flush=True)
            continue
        for name, row in summary.items():
            print(mode, name, [(v["parameter"], v["matched"], v["medianMs"]) for v in row["curve"]], flush=True)
    if compiler != compiler_identity() or any(sha(ROOT / key) != digest for key, digest in tool_hashes.items()):
        raise ValueError("Tools changed during verification")
    if words:
        return {"platform": "win_x64", "installed": False, "packages": candidates, "compiler": compiler,
                "builders": tool_hashes, "results": results,
                "data": {"source": "Gensim 4.3.3 euclidean_vectors.bin", "sha256": sha(sample),
                         "rows": 2747, "dimensions": 10, "queries": 64, "queryStride": 43, "removed": 799,
                         "indexed": 2682, "k": 10, "metric": "cosine", "oracle": "Python exhaustive math.fsum"},
                "method": {"words": "exclude queries and deleted word", "faiss": "IP IVFFlat 32 lists, probes 4/32",
                           "hnswlib": "cosine M=12 efConstruction=100 efSearch=10/100, searchBatch",
                           "filtered32": "IVFFlat probes=32, allow IDs divisible by 17, exclude multiples of 5",
                           "filtered100": "efSearch=100, allow IDs divisible by 17, exclude multiples of 5"},
                "checks": ["check", "AOT", "JIT", "same ordered results in JIT and AOT",
                           "4480 labels and scores per mode, exhaustive global and filtered cosine references"]}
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
    return report


if __name__ == "__main__":
    main()
