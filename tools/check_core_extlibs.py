"""Exercise the source candidates listed in docs/extlib-core-progress.md."""
import argparse
import json
import math
import os
import random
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


def vector_cases(work):
    from check_ml_extlibs import EXPECTED

    db = PACKAGES / "vectordb"
    embeddings = PACKAGES / "embeddings"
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


def table_cases(work):
    from check_dataframe_extlib import sql_reference
    from check_ml_extlibs import EXPECTED

    frame = PACKAGES / "dataframe"
    yield ROOT / "test/cases/extlib_dataframe.xl", ""
    for part in ("test", "examples"):
        for source in sorted((frame / part).glob("*.xl")):
            yield source, EXPECTED["dataframe"].get(source.relative_to(frame).as_posix(), "")
    source, expected, _ = sql_reference(work)
    yield source, expected


def cases(work, suite):
    packages = []
    if suite in ("all", "dataframe"):
        packages.append("dataframe")
        yield from table_cases(work)
    if suite in ("all", "vectors"):
        packages.extend(["embeddings", "vectordb"])
        yield from vector_cases(work)
    lessons = ROOT / "examples/learn"
    prefixes = tuple(f"extlibs/{name}/" for name in packages)
    for lesson in json.loads((lessons / "catalog.json").read_text(encoding="utf-8"))["lessons"]:
        if lesson["path"].startswith(prefixes):
            yield lessons / lesson["path"], lesson["stdout"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--suite", choices=("all", "vectors", "dataframe"), default="all")
    options = parser.parse_args()
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(PACKAGES))
    with tempfile.TemporaryDirectory(prefix="xlang-core-extlibs-") as folder:
        work = Path(folder)

        def run(*args):
            result = subprocess.run(args, cwd=work, env=env, timeout=180, capture_output=True,
                                    encoding="utf-8", errors="replace")
            if result.returncode:
                raise RuntimeError(f"{args} exited {result.returncode}\n{result.stdout}{result.stderr}")
            return result.stdout

        print(run(XL, "--version").strip(), flush=True)
        for number, (source, expected, *args) in enumerate(cases(work, options.suite), 1):
            run(XL, "check", source)
            binary = work / (f"test{number}.exe" if WINDOWS else f"test{number}")
            jit = run(XL, "run", source, *(["--", *args] if args else []))
            run(XL, "build", source, "-o", binary)
            aot = run(binary, *args)
            for mode, output in (("JIT", jit), ("AOT", aot)):
                if output != expected:
                    pairs = zip_longest(expected.splitlines(True), output.splitlines(True))
                    for line, (wanted, got) in enumerate(pairs, 1):
                        if wanted != got:
                            raise RuntimeError(f"{source} {mode} line {line} expected {wanted!r}, got {got!r}")
            print(f"PASS check, JIT, AOT {source.name}", flush=True)


if __name__ == "__main__":
    main()
