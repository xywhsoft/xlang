"""Check the expanded comparator budget independently of SemVer tokenization."""
from collections import Counter
from itertools import product
from pathlib import Path
import argparse
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]

# Input, comparisons charged to the branch, and accepted release majors.
TERMS = (
    ("*", 1, range(4)),
    ("* - *", 1, range(4)),
    ("1 - *", 1, range(1, 4)),
    ("* - 2", 1, range(3)),
    (">= 1", 1, range(1, 4)),
    ("<= 2", 1, range(3)),
    ("1 - 2", 2, range(1, 3)),
    ("1.x", 2, range(1, 2)),
)


def cases():
    for first, second in product(TERMS, repeat=2):
        for count in (1, 15, 16, 20, 21, 22, 30, 31, 32, 33):
            for split in sorted({0, 1, count // 2, count - 1, count}):
                terms = [first] * split + [second] * (count - split)
                branch = "\t".join(text for text, _, _ in terms)
                cost = sum(width for _, width, _ in terms)
                valid = cost <= 32
                for major in range(4):
                    version = f"{major}.2.3"
                    match = all(major in allowed for _, _, allowed in terms)
                    yield version, branch, valid and match
                # An invalid alternative rejects the whole range, even after a match.
                yield "4.2.3", "* || " + branch, valid
                yield "4.2.3", branch + " || *", valid
                yield "1.2.3-rc", branch, False
    for size in (510, 511, 512):
        yield "1.2.3", ("1 - * " * 32).ljust(size), size <= 511
    # Both branches may use the full budget independently.
    yield "4.2.3", "* - 1 " * 32 + "|| " + "4 - * " * 32, True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    platform = "win_x64" if os.name == "nt" else "linux_x64"
    parser.add_argument("--package", type=Path, default=ROOT / "release" / platform / "extlibs/semver")
    parser.add_argument("--include", type=Path, default=ROOT / "lib/xrt")
    args = parser.parse_args()
    package = args.package.resolve()
    tests = {}
    for version, expression, expected in cases():
        key = (version, expression)
        if tests.setdefault(key, expected) != expected:
            raise ValueError(f"conflicting expectations for {key!r}")
    data = "".join(f"S\t{v}\t{expr}\n" for v, expr in tests).encode("ascii")
    with tempfile.TemporaryDirectory(prefix="semver-limits-") as directory:
        exe = Path(directory) / "oracle.exe"
        libs = ["-lws2_32", "-ladvapi32", "-liphlpapi"] if os.name == "nt" else ["-ldl", "-pthread"]
        subprocess.run([os.getenv("CC", "gcc"), "-std=c11", "-D_GNU_SOURCE", "-O1",
                        "-Wall", "-Wextra", "-Werror", "-I", args.include, "-I", package,
                        package / "test/semver_oracle_cli.c", package / "semver_native.c",
                        package / "test/xrt_runtime.c", *libs, "-lm", "-o", exe], check=True)
        results = subprocess.check_output([exe], input=data, timeout=120).decode("ascii").splitlines()
    if len(results) != len(tests):
        raise SystemExit(f"expected {len(tests)} results, got {len(results)}")
    bad = [(v, expr, expected, got) for ((v, expr), expected), got in zip(tests.items(), results)
           if str(int(expected)) != got]
    print(f"semver ranges: {len(tests)} cases, {len(bad)} mismatches")
    if bad:
        print("incorrect by expected value:", dict(Counter(r[2] for r in bad)))
        for v, expr, expected, got in bad[:3]:
            print(f"{v} {expr!r} expected {int(expected)} got {got}")
    return int(bool(bad))


if __name__ == "__main__":
    raise SystemExit(main())
