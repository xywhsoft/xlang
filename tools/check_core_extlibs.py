"""Exercise the source candidates listed in docs/extlib-core-progress.md."""
import argparse
import json
import math
import os
import random
import re
import shutil
import subprocess
import tempfile
from itertools import zip_longest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACKAGES = ROOT / "lib" / "bindings"
WINDOWS = os.name == "nt"
RUNTIME = ROOT / "release" / ("win_x64" if WINDOWS else "linux_x64")
XL = RUNTIME / ("xl.exe" if WINDOWS else "xl")


def reference_case(work):
    """Include duplicates and nontrivial top-k boundaries in a deterministic order."""
    rng = random.Random(3287)
    rows = {f"item-{i:02d}": [rng.randint(-5, 5) for _ in range(7)] for i in range(32)}
    rows["item-32"] = rows["item-00"]
    query = [1, -2, 3, 2, -1, 4, 5]

    def vector(values):
        return json.dumps(list(map(float, values)))

    def dot(row):
        return sum(a * b for a, b in zip(row, query))

    def cosine(row):
        return dot(row) / (math.hypot(*query) * math.hypot(*row))

    lines = ["import vectordb"]
    expected = []
    for name, score in [("dot", dot), ("euclidean", lambda r: math.dist(r, query)), ("cosine", cosine),
                        ("manhattan", lambda r: sum(abs(a - b) for a, b in zip(r, query)))]:
        lines.append(f'auto {name} = vectordb.Index(7, "{name}")')
        for key, row in rows.items():
            lines.append(f'{name}.upsert("{key}", {vector(row)})')
        sign = 1 if name in ("euclidean", "manhattan") else -1
        order = sorted(rows, key=lambda key: (score(rows[key]) * sign, key))
        for k in [1, 7, 32, 50]:
            lines.extend([f"for hit in {name}.search({vector(query)}, {k})", "    println(hit.id)", "end"])
            expected.extend(order[:k])
    source = work / "reference.xl"
    source.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return source, "\n".join(expected) + "\n"


def vector_cases(work, bindings=PACKAGES):
    from check_ml_extlibs import EXPECTED

    db = bindings / "vectordb"
    embeddings = bindings / "embeddings"
    yield ROOT / "test/cases/extlib_embeddings.xl", ""
    for source in sorted((embeddings / "test").glob("*.xl")):
        yield source, ""
    for path, expected in EXPECTED["embeddings"].items():
        yield embeddings / path, expected, embeddings / "examples/drinks.vec"
    yield ROOT / "test/cases/extlib_vectordb.xl", ""
    for source in sorted((db / "test").glob("*.xl")):
        yield source, ""
    for path, expected in EXPECTED["vectordb"].items():
        yield db / path, expected
    yield reference_case(work)


def table_cases(work, bindings=PACKAGES):
    from check_dataframe_extlib import sql_reference
    from check_ml_extlibs import EXPECTED

    frame = bindings / "dataframe"
    yield ROOT / "test/cases/extlib_dataframe.xl", ""
    for part in ("test", "examples"):
        for source in sorted((frame / part).glob("*.xl")):
            yield source, EXPECTED["dataframe"].get(source.relative_to(frame).as_posix(), "")
    source, expected, _ = sql_reference(work)
    yield source, expected


def cases(work, suite, bindings=PACKAGES):
    packages = []
    if suite in ("all", "dataframe"):
        packages.append("dataframe")
        yield from table_cases(work, bindings)
    if suite in ("all", "vectors"):
        packages.extend(["embeddings", "vectordb"])
        yield from vector_cases(work, bindings)
    lessons = ROOT / "examples/learn"
    prefixes = tuple(f"extlibs/{name}/" for name in packages)
    for lesson in json.loads((lessons / "catalog.json").read_text(encoding="utf-8"))["lessons"]:
        if lesson["path"].startswith(prefixes):
            yield lessons / lesson["path"], lesson["stdout"]


def require_typed_catches(source):
    # In xlang, a single name after catch binds *any* exception, even a failing assertion.
    for line, text in enumerate(source.read_text(encoding="utf-8").splitlines(), 1):
        if re.fullmatch(r"\s*catch\s+[A-Z]\w*Error\s*(?://.*)?", text):
            raise ValueError(f"{source}:{line}: bind a variable after the exception type")


def stage_packages(base, suite):
    from check_ml_extlibs import PLATFORM, archive_package, compiler_identity, sha, tree

    names = []
    if suite in ("all", "dataframe"):
        names.append("dataframe")
    if suite in ("all", "vectors"):
        names.extend(["embeddings", "vectordb"])
    base.mkdir(parents=True, exist_ok=True)
    folder = Path(tempfile.mkdtemp(prefix=f"core-{PLATFORM}-", dir=base))
    print(folder, flush=True)
    report = {"platform": PLATFORM, "compiler": compiler_identity(), "suite": suite, "installed": False,
              "builders": {p: sha(ROOT / "tools" / p) for p in
                           ("check_core_extlibs.py", "check_ml_extlibs.py", "check_dataframe_extlib.py")},
              "packages": {}, "checks": ["typed catch scan", "check", "JIT", "AOT", "byte-identical rebuild"],
              "tests": []}
    for name in names:
        sources = tree(PACKAGES / name)
        paths = []
        for root in (folder, folder / "repeat"):
            package = root / "extlibs" / name
            shutil.copytree(PACKAGES / name, package)
            archive, unpacked = archive_package(package, root)
            if tree(unpacked) != sources:
                raise ValueError(f"Source changed during build: {name}")
            paths.append(archive)
        digest = sha(paths[0])
        if digest != sha(paths[1]):
            raise ValueError(f"Rebuild mismatch: {name}")
        report["packages"][name] = {"sources": sources, "archive": paths[0].as_posix(),
                                    "archiveSha256": digest, "rebuild": paths[1].as_posix()}
    return folder, report


def main():
    from check_ml_extlibs import compiler_identity, sha, tree

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--suite", choices=("all", "vectors", "dataframe"), default="all")
    parser.add_argument("--work", type=Path, help="Build twice and verify unpacked packages outside the repository")
    options = parser.parse_args()
    bindings = PACKAGES
    output = None
    if options.work:
        base = options.work.resolve()
        if base.is_relative_to(ROOT):
            parser.error("Use an external work directory")
        output, report = stage_packages(base, options.suite)
        bindings = output / "unpacked/extlibs"
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(bindings))
    with tempfile.TemporaryDirectory(prefix="xlang-core-extlibs-", dir=output) as folder:
        work = Path(folder)

        def run(*args):
            result = subprocess.run(args, cwd=work, env=env, timeout=180, capture_output=True,
                                    encoding="utf-8", errors="replace")
            if result.returncode:
                raise RuntimeError(f"{args} exited {result.returncode}\n{result.stdout}{result.stderr}")
            return result.stdout

        print(run(XL, "--version").strip(), flush=True)
        for number, (source, expected, *args) in enumerate(cases(work, options.suite, bindings), 1):
            if source.parent.name == "test" and source.is_relative_to(bindings):
                require_typed_catches(source)
            run(XL, "check", source)
            binary = work / (f"test{number}.exe" if WINDOWS else f"test{number}")
            jit = run(XL, "run", source, *(["--", *args] if args else []))
            run(XL, "build", source, "-o", binary)
            aot = run(binary, *args)
            for mode, actual in (("JIT", jit), ("AOT", aot)):
                if actual != expected:
                    pairs = zip_longest(expected.splitlines(True), actual.splitlines(True))
                    for line, (wanted, got) in enumerate(pairs, 1):
                        if wanted != got:
                            raise RuntimeError(f"{source} {mode} line {line} expected {wanted!r}, got {got!r}")
            print(f"PASS check, JIT, AOT {source.name}", flush=True)
            if output:
                base = next(root for root in (bindings, work, ROOT) if source.is_relative_to(root))
                report["tests"].append({"source": source.relative_to(base).as_posix(), "sha256": sha(source)})
    if output:
        if compiler_identity() != report["compiler"] or any(
                tree(PACKAGES / name) != package["sources"] for name, package in report["packages"].items()):
            raise RuntimeError("Compiler or bindings changed during verification")
        if any(sha(ROOT / "tools" / name) != digest for name, digest in report["builders"].items()):
            raise RuntimeError("Verification tools changed during verification")
        (output / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
