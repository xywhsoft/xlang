"""Verify streaming word vectors, exact nearest neighbors, and full versus subset loading."""
import argparse
import json
import math
import os
from pathlib import Path
import platform
import shutil
import struct
import subprocess
import sys
import tempfile
import time

from check_ml_extlibs import (PLATFORM, ROOT, WINDOWS, XL, archive_package, command, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/embeddings"
VDB = ROOT / "lib/bindings/vectordb"
FIXTURES = ROOT / "tools/fixtures"
URL = "https://raw.githubusercontent.com/piskvorky/gensim/4.3.3/gensim/test/test_data/"
INPUTS = {
    "lee_fasttext.vec": "da8b2a353154d19a4f7a6384c9d107be2e296e211aed2e9984874f2eaa3b6c77",
    "test_glove.txt": "642a1e03aae552ab19135a16cb9f713f48933860fd093cc555b6e87351512c62",
}
BINARY = "euclidean_vectors.bin"
BINARY_SHA = "28f58ce1d429dd3274f112d78ebc23375c6d65e4b8f1dc6a849ba2b42e79c8ea"
LARGE_ROWS = 100000


def build(work):
    package = work / "extlibs/embeddings"
    shutil.copytree(BINDING, package)
    version = json.loads((package / "xlang.package.json").read_text(encoding="utf-8"))["version"]
    title = (package / "README.md").read_text(encoding="utf-8").splitlines()[0]
    if title != f"# embeddings {version}":
        raise ValueError("embeddings README and manifest versions differ")
    return archive_package(package, work)


def synthetic(path, count):
    # Every component is an exactly representable multiple of 1/8.
    patterns = [" ".join(str(((i * 13 + j * 7) % 97 - 48) / 8) for j in range(16)) for i in range(97)]
    with path.open("w", encoding="utf-8", newline="\n") as output:
        output.write(f"{count} 16\n")
        for i in range(count):
            output.write(f"word-{i} {patterns[i % 97]}\n")


def peak_reader(process):
    if os.name == "nt":
        import ctypes
        from ctypes import wintypes

        class MemoryCounters(ctypes.Structure):
            _fields_ = [("size", wintypes.DWORD), ("faults", wintypes.DWORD),
                        ("peak", ctypes.c_size_t), ("other", ctypes.c_size_t * 7)]

        query = ctypes.WinDLL("psapi").GetProcessMemoryInfo
        query.argtypes = [wintypes.HANDLE, ctypes.POINTER(MemoryCounters), wintypes.DWORD]
        query.restype = wintypes.BOOL
        counters = MemoryCounters()
        counters.size = ctypes.sizeof(counters)

        def sample():
            if query(int(process._handle), ctypes.byref(counters), counters.size):
                return counters.peak
            return 0
    else:
        def sample():
            try:
                for line in Path(f"/proc/{process.pid}/status").read_text().splitlines():
                    if line.startswith("VmHWM:"):
                        return int(line.split()[1]) * 1024
            except (FileNotFoundError, ProcessLookupError):
                pass
            return 0
    return sample


def measure(binary, work, path, count, mode):
    start = time.monotonic()
    with (work / f"{mode}.log").open("wb") as log:
        with subprocess.Popen([binary, path, str(count), mode], cwd=work, stdout=log, stderr=log) as process:
            try:
                sample = peak_reader(process)
                peak = 0
                while process.poll() is None:
                    peak = max(peak, sample())
                    if time.monotonic() - start > 1500:
                        raise TimeoutError(f"Vocabulary load timed out: {mode}")
                    time.sleep(0.03)
                peak = max(peak, sample())
                if process.returncode:
                    raise RuntimeError(f"{mode} benchmark failed: see {log.name}")
            finally:
                if process.poll() is None:
                    process.kill()
    return {"mode": mode, "elapsedSeconds": round(time.monotonic() - start, 3),
            "peakResidentBytes": peak or None}


def unit(vector):
    norm = math.hypot(*vector)
    return [value / norm for value in vector]


def numbers(line, expected):
    values = list(map(float, line.split()))
    if len(values) != len(expected) or not all(math.isclose(x, y, rel_tol=1e-12, abs_tol=1e-14)
                                                for x, y in zip(values, expected)):
        raise ValueError(f"Unexpected vector or score: {line!r}, expected {expected}")


def check_neighbors(lines, normalized, direction, exclude=()):
    query = unit(direction)
    scores = {k: math.fsum(x * y for x, y in zip(query, row))
              for k, row in normalized.items() if k not in exclude}
    for key in sorted(scores, key=lambda k: (-scores[k], k))[:8]:
        actual, value = next(lines).split()
        if actual != key.encode("utf-8").hex():
            raise ValueError(f"Wrong neighbor: {actual} vs {key!r}")
        numbers(value, [scores[key]])


def check_words(lines, normalized, a, b, c):
    check_neighbors(lines, normalized, normalized[a], [a])
    target = [math.fsum([y, z, -x]) for x, y, z in zip(normalized[a], normalized[b], normalized[c])]
    check_neighbors(lines, normalized, target, [a, b, c])


def check_output(result, inputs):
    reports = []
    output = iter(result.read_text(encoding="utf-8").splitlines())
    for path in inputs:
        source = iter(path.read_text(encoding="utf-8").splitlines())
        if path.suffix == ".vec" and next(source).split() != ["1762", "10"]:
            raise ValueError("Unexpected fastText header")
        vectors = {}
        for line in source:
            token, *fields = line.split()
            vector = list(map(float, fields))
            actual, values = next(output).split(" ", 1)
            if actual != token.encode("utf-8").hex() or token in vectors:
                raise ValueError("Unexpected token or row order")
            numbers(values, vector)
            vectors[token] = vector
        normalized = {key: unit(row) for key, row in vectors.items()}
        for query, weights in [("the for", [1, 1]), ("he and his", [1, 1, 1]),
                               ("said the with said", [1, 1, 1, 1]), ("the for he", [1, 2, 4])]:
            rows = [vectors[token] for token in query.split()]
            pooled = unit([math.fsum(x * w for x, w in zip(column, weights)) / sum(weights)
                           for column in zip(*rows)])
            numbers(next(output), pooled)
            for _ in ("embeddings", "vectordb"):
                check_neighbors(output, normalized, pooled)
        check_words(output, normalized, "the", "he", "his")
        reports.append({"name": path.name, "tokens": len(vectors), "dimensions": len(vectors["the"]),
                        "queries": 4, "neighbors": 32, "directQueries": 6, "directNeighbors": 48})
    if next(output, None) is not None:
        raise ValueError("Extra output after final query")
    return reports


def check_binary(path, output):
    # Gensim writes adjacent token + space + little-endian float32 records.
    data = path.read_bytes()
    count, dimensions = map(int, data[:data.index(b"\n")].split())
    pos = data.index(b"\n") + 1
    rows = {}
    lines = iter(output.read_text(encoding="ascii").splitlines())
    decoder = struct.Struct(f"<{dimensions}f")
    for _ in range(count):
        stop = data.index(b" ", pos)
        key = data[pos:stop].decode("utf-8")
        row = decoder.unpack_from(data, stop + 1)
        pos = stop + 1 + decoder.size
        word, *values = next(lines).split()
        if key in rows or word != key.encode().hex() or tuple(map(float, values)) != row:
            raise ValueError(f"Different binary vector for {key}")
        rows[key] = row
    if pos != len(data):
        raise ValueError("Unexpected binary data after vectors")
    pooled = [math.fsum([0.2 * x, 0.5 * y, 0.3 * z])
              for x, y, z in zip(rows["the"], rows["to"], rows["of"], strict=True)]
    norm = math.hypot(*pooled)
    actual = list(map(float, next(lines).split()))
    if len(actual) != dimensions or not all(math.isclose(a, b / norm, abs_tol=1e-14, rel_tol=1e-13)
                                            for a, b in zip(actual, pooled)):
        raise ValueError("Binary weighted vector mismatch")
    normalized = {key: unit(row) for key, row in rows.items()}
    check_neighbors(lines, normalized, pooled, ["the", "to", "of"])
    check_words(lines, normalized, "the", "to", "of")
    if next(lines, None) is not None:
        raise ValueError("Unexpected result after binary vectors")
    return {"name": path.name, "tokens": count, "dimensions": dimensions,
            "float32Components": count * dimensions, "weightedTokens": 3, "directQueries": 3, "directNeighbors": 24}


def precision_reference(work):
    """Check cancellation and very small angles against exact binary inputs in Decimal."""
    from decimal import Decimal, localcontext

    # All queries are [1, 1, 1]. Put the small component in each possible position.
    rows = []
    for power in (16, 20, 40, 70, 100, 150):
        for component in (-1.0, 1.0):
            for position in range(3):
                row = [10.0 ** power, -(10.0 ** power)]
                row.insert(position, component)
                rows.append(row)
    for sign in (1, -1):
        for step in range(0, 48):
            rows.append([float(sign), float(sign), sign * (1.0 + step * 1e-8)])
    table = [f"{len(rows)} 3"]
    scores = []
    with localcontext() as context:
        context.prec = 200
        for i, row in enumerate(rows):
            table.append(f"{i} " + " ".join(map(repr, row)))
            values = list(map(Decimal.from_float, row))
            score = sum(values) / (3 * sum(x*x for x in values)).sqrt()
            scores.append(float(score))

    data = json.dumps("\n".join(table) + "\n")
    source = work / "word_precision.xl"
    source.write_text(f"""import embeddings
auto words = embeddings.WordVectors({data})
array<float> scores = {json.dumps(scores)}
auto hits = words.nearest([1.0,1.0,1.0],scores.length)
assert hits.length == scores.length
for hit in hits
    int index = int(hit.token)
    float expected = scores[index]
    if math.abs(expected) < 0.5
        assert math.abs(hit.score - expected) <= math.abs(expected) * 1e-15
    else
        assert math.abs(hit.score - expected) <= 1.1102230246251565e-16
    end
end
""", encoding="utf-8")
    return source


def exercise(work, package, fetch):
    inputs = []
    for name, expected in INPUTS.items():
        path = work.parent / "downloads/gensim-4.3.3" / name
        download(path, URL + name, expected, fetch)
        inputs.append(path)
    binary_input = work.parent / "downloads/gensim-4.3.3" / BINARY
    download(binary_input, URL + BINARY, BINARY_SHA, fetch)
    binary_test = FIXTURES / "embeddings_binary.xl"
    binary_results = {}
    data = work / "synthetic.vec"
    synthetic(data, LARGE_ROWS)
    # Only the examples and retrieval checks import the sibling index.
    shutil.copytree(VDB, package.parent / "vectordb")
    outputs = {}
    reference = FIXTURES / "embeddings_reference.xl"
    large = FIXTURES / "embeddings_large.xl"
    extra = [(reference, ""), (large, ""), (binary_test, ""), (precision_reference(work), "")]
    samples = (package / "README.md").read_text(encoding="utf-8").split("```xlang\n")[1:]
    if not samples:
        raise ValueError("Missing embeddings README samples")
    for index, sample in enumerate(samples):
        source = work / f"readme-{index}.xl"
        source.write_text(sample.split("```", 1)[0], encoding="utf-8")
        extra.append((source, ""))

    def prepare(case, source):
        if source == reference:
            def arguments(mode):
                outputs[mode] = case / (mode + ".txt")
                return [*inputs, outputs[mode]]
            return arguments
        if source == binary_test:
            def binary_arguments(mode):
                binary_results[mode] = case / f"{mode}-binary.txt"
                return [binary_input, binary_results[mode]]
            return binary_arguments
        if source == large:
            return [data, str(LARGE_ROWS), "subset"]
        if source.parent == package / "examples":
            return [package / "examples/drinks.vec"]
        return []

    tests = verify(package, None, work, prepare=prepare, extra=extra)
    reports = {mode: check_output(outputs[mode], inputs) for mode in ("jit", "aot")}
    for mode in ("jit", "aot"):
        reports[mode].append(check_binary(binary_input, binary_results[mode]))
    if reports["jit"] != reports["aot"]:
        raise ValueError("Different retrieval coverage")
    binary = work / ("benchmark.exe" if WINDOWS else "benchmark")
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent))
    command([XL, "build", large, "-o", binary], work, env)
    runs = []
    for mode in ("subset", "full"):
        measurement = measure(binary, work, data, LARGE_ROWS, mode)
        print(measurement, flush=True)
        runs.append(measurement)
    return tests, reports, {"rows": LARGE_ROWS, "dimensions": 16, "subsetRows": 3, "bytes": data.stat().st_size,
                            "fullMostSimilarHits": 8,
                            "sha256": sha(data), "aot": runs}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    parser.add_argument("--transformer", action="store_true", help="Include optional Windows MiniLM inference")
    parser.add_argument("--tokenizers", type=Path, help="Path to the pinned tokenizers 2.1.0 archive")
    args = parser.parse_args()
    if args.transformer and (not WINDOWS or sys.version_info[:2] != (3, 12)):
        parser.error("Use Windows x64 and CPython 3.12 for the optional transformer comparison")
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Use an external work directory")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"embeddings-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources, index = compiler_identity(), tree(BINDING), tree(VDB)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_embeddings_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py",
                 "fixtures/embeddings_binary.xl", "fixtures/embeddings_reference.xl", "fixtures/embeddings_large.xl")}
    if args.transformer:
        builders.update({f: sha(ROOT / "tools" / f) for f in
                         ("check_embeddings_onnx.py", "check_clip_extlib.py")})
    archive, package = build(work)
    tests, reports, measurements = exercise(work, package, args.fetch)
    report = {
        "name": "embeddings", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": {"baseUrl": URL, "sha256": {**INPUTS, BINARY: BINARY_SHA}, "modes": reports, "vectordbSources": index},
        "largeVocabulary": measurements, "builders": builders,
        "checks": ["check", "JIT", "AOT", "word2vec text, headerless text, UTF-8 BOM, CRLF and long rows",
                   "limits, early close, invalid encoding, duplicate, incomplete and corrupt rows",
                   "word2vec binary, little-endian float32, exact component and weighted subset comparison",
                   "full and subset loading, compensated weighted pooling and normalization",
                   "all real vectors and eight vectordb top-8 queries checked independently per mode",
                   "direct nearest, mostSimilar and analogy vs Python: 120 hits, including binary and exclusions",
                   "200-digit Decimal reference: 36 cancellation and 96 near-parallel or antiparallel word scores",
                   "100000-row exact top-8 search with duplicate directions and lexicographic ties",
                   "100000-row subset, separate full and subset AOT process measurements"],
    }
    if args.transformer:
        from check_embeddings_onnx import verify_transformer
        extra, proof = verify_transformer(work, package, args)
        tests.extend(extra)
        report["reference"]["transformer"] = proof
        report["checks"].extend(["MiniLM CPU vs Python: masked mean, CLS and maximum, normalized and raw",
                                 "graph pooling vs independent NumPy, 384- and 128-wide named outputs, pairs and windows",
                                 "batched and single encoding, padding, empty text, truncation and model errors",
                                 "paired inputs, matching counts, split batches and order preservation",
                                 "ordered overlapping windows vs Python, character spans converted to UTF-8 byte offsets",
                                 "retrieval of the final window in a short article and an overlapping local file",
                                 "semantic top-1 retrieval with vectordb"])
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"embeddings-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if compiler_identity() != compiler or tree(BINDING) != sources or tree(VDB) != index:
        raise RuntimeError("Compiler or bindings changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
