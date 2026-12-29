"""Exercise TOML's optional syntax and value checker with a small local corpus."""

import argparse
import json
import math
import os
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import tomllib


ROOT = Path(__file__).resolve().parents[3]
RUNTIME = ROOT / "release" / ("win_x64" if os.name == "nt" else "linux_x64")


def write_corpus(parent):
    tests = parent / "tests"
    (tests / "valid").mkdir(parents=True)
    (tests / "invalid").mkdir()
    # The names of ordinary TOML keys can coincide with the JSON scalar schema.
    cases = {
        "names": ('type = "table"\nvalue = 13\n', {
            "type": {"type": "string", "value": "table"},
            "value": {"type": "integer", "value": "13"},
        }),
        "nested": ('[record]\ntype = [true, false]\nvalue = 2026-12-29\n', {
            "record": {
                "type": [{"type": "bool", "value": "true"}, {"type": "bool", "value": "false"}],
                "value": {"type": "date-local", "value": "2026-12-29"},
            },
        }),
    }
    entries = []
    for name, (source, expected) in cases.items():
        path = tests / "valid" / (name + ".toml")
        path.write_text(source, encoding="utf-8")
        path.with_suffix(".json").write_text(json.dumps(expected), encoding="utf-8")
        entries.append("valid/" + path.name)
    (tests / "invalid/duplicate.toml").write_text("key = 1\nkey = 2\n", encoding="utf-8")
    entries.append("invalid/duplicate.toml")
    listing = tests / "files-toml-1.0.0"
    listing.write_text("\n".join(entries) + "\n", encoding="utf-8")
    return listing


def check_round_trips(probe, root, package):
    # Match float bit patterns (including signed zero), datetime kinds and container types.
    from runpy import run_path

    canonical = run_path(str(package / "test/check_conformance.py"))["canonical"]
    rng = random.Random(283729)
    floats = [-0.0, 1.0, 0.0, 1e-307, 1e-308, 5e-324, 1.7976931348623157e308]
    floats.extend(math.ldexp(rng.uniform(-1.0, 1.0), rng.randint(-1073, 1023)) for _ in range(640))
    samples = {
        "floats": "k = [" + ", ".join(map(repr, floats)) + ", -inf, +inf, nan]\n",
        "nul": '"a\\u0000b" = "zero\\u0000inside"\n"a" = "plain"\n',
        "mixed": '"" = [["", true, 2], {a=1, b = [{k=2}, {k=3}]}]\n',
        "del": '"z\\u007fx" = "\\u007f"\n',
        "local-date": "a = [1, true, {k=1987-07-05}, [3,4]]\n",
        "offset": "k = [1979-05-27T07:32:00Z, 1979-05-27T07:32:00.1234567-05:00, 07:32:00.123]\n",
        "empty-keys": '[""]\n["".""]\n""="test"\n',
        "inline": 'a=[{x=1},{y={z=32}}]\nb=[{u=0},{v=[{data="ok"}]}]\n',
        "array": '[[array]]\n[array.part]\n[[array.part.data]]\na = "边界"\n[[array]]\npart=3\n',
        "integers": 'str="\\U0001F603\\u001F\\r\\n\\\\\\\""\ni=-9223372036854775808\nj=9223372036854775807\n',
        "fraction": "z=00:00:00.0000009\ny=23:59:59.999999999\n",
        "special": "z=-0.0\na=1e0\nb=+inf\nc=-inf\n",
        "subnormal": "n = [5e-324, 1e-308, 1e-320]\n",
    }
    for name, text in samples.items():
        source = root / ("case-" + name + ".toml")
        source.write_bytes(text.encode())
        result = subprocess.run([probe, "--roundtrip", source], cwd=root, capture_output=True, timeout=60)
        if result.returncode or result.stderr:
            raise RuntimeError(f"{name} exited {result.returncode} with {result.stderr[:300]!r}")
        if canonical(tomllib.loads(text)) != canonical(tomllib.loads(result.stdout.decode())):
            raise RuntimeError(f"{name} changed after writing and reloading")
    print(f"TOML independent round trips passed ({len(samples)})")


def verify(probe, package):
    with tempfile.TemporaryDirectory(prefix="toml-corpus-") as directory:
        root = Path(directory)
        check_round_trips(probe, root, package)
        listing = write_corpus(root)

        def run(code, expected):
            result = subprocess.run(
                [sys.executable, "-B", "-X", "utf8", package / "test/check_conformance.py", probe, root],
                cwd=root, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=90,
                env=dict(os.environ, TMP=directory, TEMP=directory, TMPDIR=directory),
            )
            output = result.stdout + result.stderr
            if result.returncode != code or expected not in output:
                raise RuntimeError(f"unexpected checker exit {result.returncode}\n{output[:800]}")

        run(0, "2 valid, 1 invalid, 0 mismatches")
        # An unknown scalar tag must still be rejected.
        (listing.parent / "valid/names.json").write_text(
            '{"type":"unknown","value":"x"}', encoding="utf-8")
        run(1, "unknown expected TOML value")
        for empty in ("", "valid/ignored.json\n"):
            listing.write_text(empty, encoding="utf-8")
            run(1, "no TOML test cases")
    print("TOML checker: named keys, nested values, invalid input, bad tag and empty lists passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path)
    parser.add_argument("--package", type=Path, default=RUNTIME / "extlibs/toml")
    args = parser.parse_args()
    verify(args.probe.resolve(), args.package.resolve())
