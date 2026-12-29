"""Limit each HTTP response read to one byte in fresh copies of the server examples."""

import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from check_xhttp_server import BINDINGS, EXAMPLES
from check_xrt_package_inputs import digest
from check_xrt_upgrade import check_program


# Match only the HTTP receive loop. A protocol upgrade can have a second
# loop for the echo payload, and observe_connection only checks for EOF.
READ = re.compile(
    rb"(?m)^[ \t]*auto part = \w+\.recv\((?P<size>[1-9][0-9]*), [0-9]+\)[ \t]*\r?$"
)


def fragment(source):
    matches = list(READ.finditer(source))
    if len(matches) != 1 or matches[0]["size"] == b"1":
        raise ValueError("expected one HTTP response read larger than one byte")
    start, end = matches[0].span("size")
    return source[:start] + b"1" + source[end:]


def prepare(examples, target, selected):
    programs = {p.stem: p for p in examples.glob("*.xl")}
    available = {name for name, path in programs.items()
                 if name in EXAMPLES and name != "observe_connection" and b".recv(" in path.read_bytes()}
    names = set(selected) if selected else available
    if not names or names - available:
        raise ValueError(f"expected HTTP receive examples, unknown or inapplicable: {sorted(names - available)}")
    copies = {name: fragment(programs[name].read_bytes()) for name in sorted(names)}
    # Keep sibling modules and ../examples imports in their original layout.
    target.mkdir(parents=True, exist_ok=False)
    for name, path in programs.items():
        dest = target / path.name
        if name in copies:
            dest.write_bytes(copies[name])
        else:
            shutil.copyfile(path, dest)
    return {name: digest(programs[name]) for name in copies}


def check(xl, examples, out, selected, timeout):
    out.mkdir(parents=True, exist_ok=False)
    results = {}
    with TemporaryDirectory(prefix="http-", dir=out) as scratch:
        target = Path(scratch) / "examples"
        sources = prepare(examples, target, selected)
        for name, original in sources.items():
            path = target / (name + ".xl")
            with TemporaryDirectory(prefix="case-", dir=scratch) as case:
                result = check_program(xl, path, xl.parent / "extlibs", Path(case) / name, timeout,
                                       stdout=EXAMPLES[name] + "\n", required_packages={"xhttp-server"})
                if result["sourceSha256"] != digest(path) or digest(examples / path.name) != original:
                    raise ValueError(f"source changed while testing {name}")
                results[name] = dict(result, originalSha256=original)
            print(f"{name} JIT + AOT passed", flush=True)
    report = dict(compilerSha256=digest(xl), maxReadBytes=1, passed=len(results), cases=results)
    with (out / "report.json").open("x", encoding="utf8", newline="\n") as stream:
        json.dump(report, stream, indent=2)
        stream.write("\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="compiler in a staged XRT SDK")
    parser.add_argument("--examples", type=Path, default=BINDINGS / "xhttp-server/examples")
    parser.add_argument("--out", type=Path, required=True, help="new directory for the verification report")
    parser.add_argument("--case", action="append", default=[], help="example stem, repeatable")
    parser.add_argument("--timeout", type=int, default=120, help="seconds per command")
    args = parser.parse_args()
    try:
        check(args.xl.resolve(), args.examples.resolve(), args.out.resolve(), args.case, args.timeout)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"fragmented HTTP verification failed: {error}\n")


if __name__ == "__main__":
    main()
