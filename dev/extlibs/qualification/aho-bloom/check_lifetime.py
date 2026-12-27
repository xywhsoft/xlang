"""Check native top-level object teardown in isolated copies of both packages."""

import argparse
from collections import Counter
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
CASES = {
    "aho_corasick": ("aho_top_level.xl", {"xac_destroy": 3, "xac_stream_destroy": 1}),
    "bloom": ("bloom_top_level.xl", {"xbloom_destroy": 3, "xcounting_bloom_destroy": 3}),
}


def instrument(package, expected):
    native = package / (package.name + "_native.c")
    data = native.read_text(encoding="utf-8-sig")
    for symbol in expected:
        if package.name == "aho_corasick":
            start = f"XAHO_EXPORT void {symbol}(void* pHandle)\n{{"
            handle = "pHandle"
        else:
            start = f"void {symbol}(void *ptr) {{"
            handle = "ptr"
        if data.count(start) != 1:
            raise RuntimeError(f"Review the changed destructor {symbol} before tracing it")
        trace = f'\n    if ({handle}) fprintf(stderr, "release {symbol} %p\\n", {handle});'
        data = data.replace(start, start + trace)
    native.write_text('#include <stdio.h>\n' + data, encoding="utf-8")


def verify(name, cli, runtime, work):
    filename, expected = CASES[name]
    source = HERE / filename
    package = work / "extlibs" / name
    shutil.copytree(runtime / "extlibs" / name, package)
    instrument(package, expected)
    if name == "bloom":
        golden = "Bloom top-level ownership: PASS\n"
    else:
        example = runtime / "examples/extlibs/algo/aho_corasick_basic.expected.txt"
        golden = example.read_text(encoding="utf-8-sig")
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent),
               PATH=str(cli.parent) + os.pathsep + os.environ["PATH"])
    program = work / (name + (".exe" if os.name == "nt" else ""))
    for stage, cmd in [
        ("jit", [cli, "run", source]),
        ("build", [cli, "build", source, "-o", program]),
        ("standalone", [program]),
    ]:
        run = subprocess.run(cmd, cwd=work, env=env, capture_output=True,
                             encoding="utf-8", errors="replace", timeout=240)
        if run.returncode:
            raise RuntimeError(f"{name} {stage} exited {run.returncode}\n{run.stderr[-1200:]}")
        if stage == "build":
            continue
        if run.stdout != golden:
            raise RuntimeError(f"{name} {stage} output differs from the paired example")
        seen = set()
        totals = Counter()
        for line in run.stderr.splitlines():
            fields = line.split()
            if len(fields) != 3 or fields[0] != "release" or fields[1] not in expected:
                raise RuntimeError(f"Unexpected {stage} diagnostic: {line}")
            _, symbol, address = fields
            if address in seen:
                raise RuntimeError(f"Repeated native handle at {name} {stage} teardown")
            seen.add(address)
            totals[symbol] += 1
        if totals != expected:
            raise RuntimeError(f"{name} {stage} release counts {totals}, expected {expected}")
        print(name, stage, json.dumps(totals, sort_keys=True), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", required=True, type=Path)
    parser.add_argument("--runtime", type=Path, default=ROOT / "release/win_x64")
    args = parser.parse_args()
    temp = ROOT / "build/test"
    temp.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=temp, prefix="aho-bloom-") as work:
        for name in CASES:
            verify(name, args.cli.resolve(), args.runtime.resolve(), Path(work))


if __name__ == "__main__":
    main()
