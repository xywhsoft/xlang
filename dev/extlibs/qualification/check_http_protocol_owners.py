"""Check release of owned HTTP protocol objects using private copies of the C bridges."""

import argparse
from collections import Counter
import json
from pathlib import Path
import re
import shutil
import tempfile

import check_http_compat as suite


NAME = "xhttp.protocol"
BRIDGES = {"headers": ("headers",), "cookie": ("cookies", "set_cookie"), "mime": ("media",)}


def instrument(package):
    for unit, kinds in BRIDGES.items():
        source = package / "src/xlang" / f"xhttp_protocol_native_{unit}.c"
        text = "#include <stdio.h>\n" + source.read_text(encoding="utf-8-sig")
        for kind in kinds:
            symbol = "xhttp_protocol_" + kind + "_destroy_abi"
            pattern = r"(void " + symbol + r"\(\s*void\* (\w+)\s*\)\s*\{)"
            text, count = re.subn(pattern, rf'\1\n    puts(\2 ? "drop {kind}" : "null drop");', text)
            if count != 1:
                raise ValueError(f"Expected one definition of {symbol}, found {count}")
        source.write_text(text, encoding="utf-8")


def verify_trace(stdout, marker):
    # Both Headers and its iterator call the headers destructor. The iterator
    # must keep its own snapshot after the original and its replacement go away.
    lines = stdout.splitlines()
    if lines.count(marker) != 1:
        return False
    i = lines.index(marker)
    all_five = Counter({"drop headers": 2, "drop cookies": 1, "drop set_cookie": 1, "drop media": 1})
    if marker == suite.CASES[NAME]["owners"]:
        return Counter(lines[:i]) == all_five and Counter(lines[i + 1:]) == Counter({
            "drop headers": 1, "drop cookies": 1, "drop set_cookie": 1, "drop media": 1,
        })
    return i == 0 and Counter(lines[1:]) == all_five


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, default=suite.RUNTIME / "xl.exe")
    parser.add_argument("--packages", type=Path, default=suite.RUNTIME / "extlibs")
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    cli, packages = args.cli.resolve(), args.packages.resolve()
    inputs = suite.inputs(cli, packages, [NAME])
    work = suite.ROOT / "build/test"
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="protocol-owners-", dir=work) as temp:
        root = Path(temp)
        staged = root / "extlibs"
        for name in inputs["trees"]:
            shutil.copytree(packages / name, staged / name)
        instrument(staged / NAME)
        traced = suite.inputs(cli, staged, [NAME])
        cases = [item for item in suite.cases(staged, [NAME])
                 if item[1].stem in ("owners", suite.GLOBALS.stem)]
        if len(cases) != 2:
            raise ValueError("Expected the ownership and global lifetime cases")
        results = []
        for item in cases:
            result = suite.run_case(item, cli, staged, root, validate_output=verify_trace)
            results.append(result)
            print("PASS" if result["passed"] else "FAIL", result["case"], flush=True)
            if not result["passed"]:
                print(json.dumps(result["steps"], ensure_ascii=False))
        stable = traced == suite.inputs(cli, staged, [NAME]) and inputs == suite.inputs(cli, packages, [NAME])
    report = {"inputs": inputs, "traceInputs": traced, "inputsUnchanged": stable, "results": results}
    if args.report:
        args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return int(not stable or any(not r["passed"] for r in results))


if __name__ == "__main__":
    raise SystemExit(main())
