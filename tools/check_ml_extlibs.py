"""Build and verify pinned native ML packages outside the installed runtime."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import random
import shutil
import subprocess
import tarfile
import tempfile
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
WINDOWS = os.name == "nt"
PLATFORM = "win_x64" if WINDOWS else "linux_x64"
XL = ROOT / "release" / PLATFORM / ("xl.exe" if WINDOWS else "xl")
SOURCES = {
    "libsvm": ("cjlin1/libsvm", "v336", "3.36", "COPYRIGHT",
               "fb90fe1cfa257af59d24cb96c4c033e4541d384952227faa4fbe014eb7e0ac9f"),
    "hnswlib": ("nmslib/hnswlib", "v0.8.0", "0.8.0", "LICENSE",
                "cf61d7dd8dc9bfba7f4abe0ed26698e90ac9f49a0badb2e1b0f3ba89b72cf3bb"),
    "faiss": ("facebookresearch/faiss", "v1.10.0", "1.10.0", "LICENSE",
              "65b5493d6b8cb992f104677cab255a9b71ef1e1d2ea3b1500dc995c68b429949"),
}
OPENBLAS = "OpenBLAS-0.3.29_x64.zip"
BLAS_SHA = "b42a74d1c9c77bdab2cf2688031b9bc4a322ade71c549427f4950d85fd590fca"
BLAS_NOTICE_SHA = "190b5a9c8d9723fe958ad33916bd7346d96fab3c5ea90832bb02d854f620fcff"
EXPECTED = {
    "libsvm": {"examples/classify.xl": "-1\n1\n", "test/model_export.xl": "0\n1\n1\n0\n"},
    "hnswlib": {"examples/nearby.xl": "101 1.0\n103 4.0\n"},
    "faiss": {"examples/nearest.xl": "102 0.0\n103 1.0\n"},
}
EXPORTS = {
    "libsvm": ("xl_svm_", "create add close train predict support_count export"),
    "hnswlib": ("xl_hnsw_", "create close count contains put remove grow ef query size label distance free"),
    "faiss": ("xl_faiss_", "create close load save width lists inner trained probes count contains "
                           "remove train add search stride id score free"),
}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def tree(path):
    return {file.relative_to(path).as_posix(): sha(file)
            for file in sorted(path.rglob("*")) if file.is_file()}


def archive_package(package, work):
    archive = work / f"{package.name}-{PLATFORM}.zip"
    with zipfile.ZipFile(archive, "x", compression=zipfile.ZIP_DEFLATED) as writer:
        for file in sorted(package.rglob("*")):
            if file.is_file():
                writer.write(file, file.relative_to(work))
    extracted = work / "unpacked"
    with zipfile.ZipFile(archive) as reader:
        reader.extractall(extracted)
    copy = extracted / package.relative_to(work)
    if tree(copy) != tree(package):
        raise ValueError("Archive did not preserve the package")
    return archive, copy


def compiler_identity():
    libraries = ("xl.dll", "xlc.dll") if WINDOWS else ("libxl.so", "libxlc.so")
    return {f.name: sha(f) for f in [XL, *(XL.parent / name for name in libraries)]}


def command(args, cwd, env=None):
    p = subprocess.run(args, cwd=cwd, env=env, capture_output=True, encoding="utf-8",
                       errors="replace", timeout=240)
    if p.returncode:
        raise RuntimeError(f"{args} exited {p.returncode}\n{p.stdout}{p.stderr}")
    return p.stdout


def download(archive, url, expected, fetch):
    if not archive.exists() and fetch:
        archive.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=60) as response:
            data = response.read(64 * 1024 * 1024)
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError(f"Unexpected download from {url}")
        with archive.open("xb") as file:
            file.write(data)
    if not archive.is_file() or sha(archive) != expected:
        raise ValueError(f"Need {archive} with SHA-256 {expected} from {url}")


def upstream(name, cache, work, fetch):
    repo, tag, _, notice, expected = SOURCES[name]
    archive = cache / f"{name}-{tag}.tar.gz"
    url = f"https://codeload.github.com/{repo}/tar.gz/refs/tags/{tag}"
    download(archive, url, expected, fetch)
    source = work / "upstream"
    source.mkdir()
    with tarfile.open(archive) as package:
        for entry in package:
            relative = entry.name.partition("/")[2]
            is_header = (name == "hnswlib" and relative.startswith("hnswlib/") and
                         relative == "hnswlib/" + Path(relative).name and relative.endswith(".h"))
            is_faiss = (name == "faiss" and relative.startswith("faiss/") and entry.isfile() and
                        Path(relative).suffix in (".h", ".cpp", ".txt", ".inl", ".cuh"))
            if not is_header and not is_faiss and relative not in (notice, "svm.cpp", "svm.h", "svm-predict.c"):
                continue
            if not entry.isfile() or not (source / relative).resolve().is_relative_to(source):
                raise ValueError(entry.name)
            (source / relative).parent.mkdir(parents=True, exist_ok=True)
            (source / relative).write_bytes(package.extractfile(entry).read())
    return source


def faiss_inputs(source, package, cxx, fetch):
    from build_faiss_cpu import build_cpu
    base = source.parent.parent
    cache = base / "downloads"
    archive, flags = build_cpu(source, base / "faiss-cache", cxx)
    deps = [archive]
    if WINDOWS:
        url = "https://github.com/OpenMathLib/OpenBLAS/releases/download/v0.3.29/"
        download(cache / OPENBLAS, url + OPENBLAS, BLAS_SHA, fetch)
        notice = cache / "OpenBLAS-0.3.29-LICENSE"
        download(notice, "https://raw.githubusercontent.com/OpenMathLib/OpenBLAS/v0.3.29/LICENSE",
                 BLAS_NOTICE_SHA, fetch)
        shutil.copy2(notice, package)
        blas = source.parent / "libopenblas.a"
        with zipfile.ZipFile(cache / OPENBLAS) as inputs:
            blas.write_bytes(inputs.read("lib/libopenblas.a"))
        deps.extend([blas, "-lgfortran", "-lquadmath"])
    else:
        deps.append("-lopenblas")
    return flags, deps


def build(name, source, work, cxx, fetch):
    binding = ROOT / "lib/bindings" / name
    package = work / "extlibs" / name
    native = package / "native"
    native.mkdir(parents=True)
    for part in ("include", "src", "examples", "test"):
        if (binding / part).is_dir():
            shutil.copytree(binding / part, package / part)
    shutil.copy2(binding / "README.md", package)
    _, _, version, notice, _ = SOURCES[name]
    shutil.copy2(source / notice, package)
    library = native / (f"xlang_{name}.dll" if WINDOWS else f"libxlang_{name}.so")
    flags = ["-std=c++17", "-O2", "-I", source, "-I", package / "include"]
    link = ["-static", "-Wl,--no-insert-timestamp"] if WINDOWS else ["-fPIC", "-pthread"]
    prefix, functions = EXPORTS[name]
    if WINDOWS:
        exports = work / "bridge.def"
        exports.write_text("EXPORTS\n" + "".join(f"  {prefix}{key}\n" for key in functions.split()),
                           encoding="ascii")
        link.append(exports)
    else:
        exports = work / "bridge.map"
        exports.write_text("{ global: " + prefix + "*; local: *; };\n", encoding="ascii")
        link.append(f"-Wl,--version-script={exports}")
    units = [source / "svm.cpp"] if name == "libsvm" else []
    if name == "faiss":
        flags, units = faiss_inputs(source, package, cxx, fetch)
        flags.extend(["-I", package / "include"])
        command([cxx, *flags, "-s", binding / "native/interop.cc", *units,
                 *(["-static"] if WINDOWS else []),
                 "-o", work / ("interop.exe" if WINDOWS else "interop")], source)
    command([cxx, *flags, "-shared", "-s", binding / "native/binding.cc",
             *units, *link, "-o", library], source)
    if name == "libsvm":
        command([cxx, *flags, source / "svm.cpp", source / "svm-predict.c",
                 "-o", work / ("predict.exe" if WINDOWS else "predict")], work)
    spec = "native/" + library.name
    manifest = {
        "name": name, "version": "2.0.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": [f"src/{name}.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": library.name, "version": version,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(library)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return package, library


def reference_search(work):
    """Check a high-ef small graph against a separate exhaustive Python search."""
    rng = random.Random(618)
    rows = [[rng.randint(-100, 100) for _ in range(8)] for _ in range(96)]
    queries = [[rng.randint(-100, 100) for _ in range(8)] for _ in range(4)]

    def literal(row):
        return json.dumps(list(map(float, row)))

    def distance(metric, row, query):
        if metric == "l2":
            return sum((a - b) ** 2 for a, b in zip(row, query))
        product = sum(a * b for a, b in zip(row, query))
        if metric == "ip":
            return 1 - product
        return 1 - product / (math.hypot(*row) * math.hypot(*query))

    lines = ["import hnswlib", "func populate(hnswlib.Index index)"]
    lines.extend(f"    index.upsert({i}, {literal(row)})" for i, row in enumerate(rows))
    lines.append("end")
    expected = []
    for metric in ("l2", "ip", "cosine"):
        lines.extend([f'auto {metric} = hnswlib.Index(8, 96, "{metric}", ef = 96)',
                      f"populate({metric})", f"assert {metric}.remove(9)"])
        for query in queries:
            ranking = sorted((distance(metric, row, query), i)
                             for i, row in enumerate(rows) if i != 9)
            lines.extend([f"for hit in {metric}.search({literal(query)}, 5)",
                          "    println(hit.id)", "end"])
            expected.extend(str(i) for _, i in ranking[:5])
    source = work / "exhaustive.xl"
    source.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return source, "\n".join(expected) + "\n"


def reference_faiss(work):
    """Use exact integer scores, including a batch large enough for the BLAS path."""
    rng = random.Random(371)
    rows = [[rng.randint(-256, 256) for _ in range(8)] for _ in range(96)]
    queries = [[rng.randint(-256, 256) for _ in range(8)] for _ in range(24)]
    lines = ["import faiss", "array<array<float>> data = []", "array<array<float>> queries = []"]
    for variable, matrix in [("data", rows), ("queries", queries)]:
        lines.extend(f"{variable}.push({json.dumps(list(map(float, row)))})" for row in matrix)
    lines.append(f"array<int> ids = {json.dumps(list(range(len(rows))))}")
    expected = []
    for metric in ("l2", "ip"):
        for lists in (0, 2):
            index = f"index_{metric}_{lists}"
            lines.append(f'auto {index} = faiss.Index(8, "{metric}", {lists})')
            if lists:
                lines.extend([f"{index}.train(data)", f"{index}.setProbes({lists})"])
            lines.extend([f"{index}.addBatch(ids, data)", f"assert {index}.remove(9)",
                          f"for hits in {index}.searchBatch(queries, 5)", "    assert hits.length == 5",
                          "    for hit in hits", '        println(string(hit.id) + " " + string(int(hit.score)))',
                          "        assert float(int(hit.score)) == hit.score", "    end", "end",
                          f"{index}.close()"])
            for query in queries:
                scores = [(sum((x - y) ** 2 if metric == "l2" else x * y
                               for x, y in zip(row, query)), i) for i, row in enumerate(rows) if i != 9]
                scores.sort(reverse=metric == "ip")
                if len({score for score, _ in scores[:6]}) != 6:
                    raise ValueError("Ambiguous ranking in Faiss reference data")
                expected.extend(f"{i} {score}" for score, i in scores[:5])
    source = work / "exact_batch.xl"
    source.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return source, "\n".join(expected) + "\n"


def fixtures(package, work):
    yield ROOT / f"test/cases/extlib_{package.name}.xl", ""
    for part in ("examples", "test"):
        for source in sorted((package / part).glob("*.xl")):
            key = source.relative_to(package).as_posix()
            yield source, EXPECTED[package.name].get(key, "")
    catalog = ROOT / "examples/learn/catalog.json"
    for lesson in json.loads(catalog.read_text(encoding="utf-8"))["lessons"]:
        if lesson["path"].startswith(f"extlibs/{package.name}/"):
            yield catalog.parent / lesson["path"], lesson["stdout"]
    if package.name == "hnswlib":
        yield reference_search(work)
    if package.name == "faiss":
        yield reference_faiss(work)


def compare_export(work, case, mode, output):
    data = case / "queries.txt"
    data.write_text("0 1:0.1 2:0.1\n1 1:0.9 2:0.1\n1 1:0.1 2:0.9\n0 1:0.9 2:0.9\n", encoding="ascii")
    reference = case / f"{mode}.txt"
    command([work / ("predict.exe" if WINDOWS else "predict"), "-q", data.name,
             f"{mode}.model", reference.name], case)
    if reference.read_text(encoding="ascii") != output:
        raise RuntimeError(f"{mode} differs from upstream svm-predict")


def verify(package, library, work):
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent))
    results = []
    for i, (source, expected) in enumerate(fixtures(package, work)):
        case = work / f"case-{i}"
        case.mkdir()
        binary = case / ("test.exe" if WINDOWS else "test")
        command([XL, "check", source], case, env)
        export = source.name == "model_export.xl"
        exchange = source.name == "interop.xl"
        if exchange:
            probe = work / ("interop.exe" if WINDOWS else "interop")
            command([probe, "produce", "input.faiss"], case)
        jit_args = ["jit.model"] if export else ["input.faiss", "jit.faiss"] if exchange else []
        aot_args = ["aot.model"] if export else ["input.faiss", "aot.faiss"] if exchange else []
        jit = command([XL, "run", source, *(["--", *jit_args] if jit_args else [])], case, env)
        command([XL, "build", source, "-o", binary], case, env)
        shutil.copy2(library, case)
        deploy = dict(os.environ)
        if not WINDOWS:
            deploy["LD_LIBRARY_PATH"] = str(case)
        aot = command([binary, *aot_args], case, deploy)
        if exchange:
            for mode in ("jit", "aot"):
                command([probe, "inspect", f"{mode}.faiss"], case)
        if export:
            compare_export(work, case, "jit", jit)
            compare_export(work, case, "aot", aot)
        if jit != expected or aot != expected:
            raise RuntimeError(f"{source} expected {expected!r} JIT {jit!r} AOT {aot!r}")
        results.append({"source": source.name, "sha256": sha(source)})
        print("PASS check JIT AOT", source.name, flush=True)
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name", choices=SOURCES)
    parser.add_argument("--work", type=Path, required=True, help="External build and cache directory")
    parser.add_argument("--fetch", action="store_true", help="Download the pinned archive if missing")
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    base = args.work.resolve()
    if ROOT in base.parents or base == ROOT:
        parser.error("Select an external work directory")
    if platform.machine().lower() not in ("amd64", "x86_64") or platform.system() not in ("Linux", "Windows"):
        parser.error("Use a Windows or Linux x64 host")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"{args.name}-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler = compiler_identity()
    inputs = ROOT / "lib/bindings" / args.name
    binding = tree(inputs)
    source = upstream(args.name, base / "downloads", work, args.fetch)
    package, library = build(args.name, source, work, args.cxx, args.fetch)
    archive, package = archive_package(package, work)
    library = package / "native" / library.name
    tests = verify(package, library, work)
    if compiler_identity() != compiler or tree(inputs) != binding:
        raise RuntimeError("Compiler or binding changed during validation")
    report = {"name": args.name, "platform": PLATFORM, "upstreamSha256": SOURCES[args.name][-1],
              "upstreamVersion": SOURCES[args.name][2], "nativeSha256": sha(library),
              "archive": archive.as_posix(), "archiveSha256": sha(archive),
              "compiler": compiler, "sources": binding, "tests": tests,
              "checks": ["check", "JIT", "AOT"], "installed": False}
    if args.name == "libsvm":
        report["checks"].append("svm-predict")
    if args.name == "hnswlib":
        report["checks"].append("exhaustive top-5 comparison after deletion: 3 spaces, 4 queries")
    if args.name == "faiss":
        report["checks"].extend(["native Faiss index exchange in both directions",
                                 "Flat and full-probe IVFFlat top-5 IDs and scores after deletion: L2 and IP, 24 queries each"])
        report["blas"] = ({"archive": OPENBLAS, "sha256": BLAS_SHA, "licenseSha256": BLAS_NOTICE_SHA}
                          if WINDOWS else {"system": "openblas"})
        report["builderSha256"] = sha(ROOT / "tools/build_faiss_cpu.py")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
