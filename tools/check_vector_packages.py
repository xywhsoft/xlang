"""Check the local vector packages against the installed compiler and an independent ranking."""
import json
from itertools import zip_longest
import math
import os
from pathlib import Path
import random
import subprocess
import tempfile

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
    for name, score in [("dot", dot), ("euclidean", lambda r: math.dist(r, query)), ("cosine", cosine)]:
        lines.append(f'auto {name} = vectordb.Index(7, "{name}")')
        for key, row in rows.items():
            lines.append(f'{name}.upsert("{key}", {vector(row)})')
        order = sorted(rows, key=lambda key: (score(rows[key]) * (1 if name == "euclidean" else -1), key))
        for k in [1, 7, 32, 50]:
            lines.extend([f"for hit in {name}.search({vector(query)}, {k})", "    println(hit.id)", "end"])
            expected.extend(order[:k])
    source = work / "reference.xl"
    source.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return source, "\n".join(expected) + "\n"


def cases(work):
    db = PACKAGES / "vectordb"
    embeddings = PACKAGES / "embeddings"
    yield ROOT / "test/cases/extlib_embeddings.xl", ""
    yield embeddings / "test/vectors.xl", ""
    yield embeddings / "test/errors.xl", ""
    yield (embeddings / "examples/drinks.xl", "茶 牛奶 -> 奶茶\n咖啡 牛奶 -> 拿铁\n茶 -> 绿茶\n",
           embeddings / "examples/drinks.vec")
    lessons = ROOT / "examples/learn"
    for lesson in json.loads((lessons / "catalog.json").read_text(encoding="utf-8"))["lessons"]:
        if lesson["path"].startswith(("extlibs/embeddings/", "extlibs/vectordb/")):
            yield lessons / lesson["path"], lesson["stdout"]
    yield ROOT / "test/cases/extlib_vectordb.xl", ""
    yield db / "test/index.xl", ""
    yield db / "test/persistence.xl", ""
    yield db / "examples/search.xl", "tea 0.949\nblend 0.894\n"
    yield reference_case(work)


def main():
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(PACKAGES))
    with tempfile.TemporaryDirectory(prefix="xlang-vectors-") as folder:
        work = Path(folder)

        def run(*args):
            result = subprocess.run(args, cwd=work, env=env, timeout=180, capture_output=True,
                                    encoding="utf-8", errors="replace")
            if result.returncode:
                raise RuntimeError(f"{args} exited {result.returncode}\n{result.stdout}{result.stderr}")
            return result.stdout

        print(run(XL, "--version").strip(), flush=True)
        for number, (source, expected, *args) in enumerate(cases(work), 1):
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
