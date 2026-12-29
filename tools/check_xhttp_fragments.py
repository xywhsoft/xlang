"""Limit each HTTP read to one byte in fresh copies of client and server examples."""

import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from check_xhttp_client import BINDINGS, EXAMPLES as CLIENT
from check_xhttp_server import EXAMPLES as SERVER
from check_xrt_package_inputs import digest
from check_xrt_upgrade import check_program


OUTPUTS = {"xhttp-server": SERVER, "xhttp-client": CLIENT}
PEER = "fixtures/http_peer.xl"

# Match only the HTTP receive loop. A protocol upgrade can have a second
# loop for the echo payload, and observe_connection only checks for EOF.
READ = re.compile(
    rb"(?m)^[ \t]*(?:auto part|auto bytesIn|bytes \w+) = \w+\.recv\("
    rb"(?P<size>[1-9][0-9]*|maxRead), [0-9]+\)[ \t]*\r?$"
)


def fragment(source):
    matches = list(READ.finditer(source))
    if len(matches) != 1 or matches[0]["size"] == b"1":
        raise ValueError("expected one HTTP read larger than one byte")
    start, end = matches[0].span("size")
    return source[:start] + b"1" + source[end:]


def uses_peer(path):
    return b'from "fixtures/http_peer.xl" import answer' in path.read_bytes()


def prepare(examples, target, selected, package="xhttp-server"):
    programs = {p.stem: p for p in examples.glob("*.xl")}
    available = {name for name, path in programs.items()
                 if name in OUTPUTS[package] and name != "observe_connection"
                 and (b".recv(" in path.read_bytes() or uses_peer(path))}
    names = set(selected) if selected else available
    if not names or names - available:
        raise ValueError(f"expected HTTP receive examples, unknown or inapplicable: {sorted(names - available)}")
    delegated = {name for name in names if uses_peer(programs[name])}
    copies = {name: fragment(programs[name].read_bytes()) for name in names - delegated}
    # Keep sibling modules and ../examples imports in their original layout.
    target.mkdir(parents=True, exist_ok=False)
    if delegated:
        (target / PEER).parent.mkdir()
        (target / PEER).write_bytes(fragment((examples / PEER).read_bytes()))
    for name, path in programs.items():
        dest = target / path.name
        if name in copies:
            dest.write_bytes(copies[name])
        else:
            shutil.copyfile(path, dest)
    return {name: digest(programs[name]) for name in sorted(names)}


def check(xl, examples, out, selected, timeout, package="xhttp-server"):
    out.mkdir(parents=True, exist_ok=False)
    results = {}
    with TemporaryDirectory(prefix="http-", dir=out) as scratch:
        target = Path(scratch) / "examples"
        sources = prepare(examples, target, selected, package)
        for name, original in sources.items():
            path = target / (name + ".xl")
            helpers = [PEER] if uses_peer(path) else []
            with TemporaryDirectory(prefix="case-", dir=scratch) as case:
                result = check_program(xl, path, xl.parent / "extlibs", Path(case) / name, timeout,
                                       stdout=OUTPUTS[package][name] + "\n", required_packages={package},
                                       helpers=helpers)
                if helpers:
                    result["fragmentedPeerSha256"] = digest(target / PEER)
                if result["sourceSha256"] != digest(path) or digest(examples / path.name) != original:
                    raise ValueError(f"source changed while testing {name}")
                results[name] = dict(result, originalSha256=original)
            print(f"{name} JIT + AOT passed", flush=True)
    report = dict(package=package, compilerSha256=digest(xl), maxReadBytes=1, passed=len(results), cases=results)
    with (out / "report.json").open("x", encoding="utf8", newline="\n") as stream:
        json.dump(report, stream, indent=2)
        stream.write("\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="compiler in a staged XRT SDK")
    parser.add_argument("--package", choices=sorted(OUTPUTS), default="xhttp-server")
    parser.add_argument("--examples", type=Path, help="override the source examples directory")
    parser.add_argument("--out", type=Path, required=True, help="new directory for the verification report")
    parser.add_argument("--case", action="append", default=[], help="example stem, repeatable")
    parser.add_argument("--timeout", type=int, default=120, help="seconds per command")
    args = parser.parse_args()
    try:
        examples = args.examples or BINDINGS / args.package / "examples"
        check(args.xl.resolve(), examples.resolve(), args.out.resolve(), args.case, args.timeout, args.package)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"fragmented HTTP verification failed: {error}\n")


if __name__ == "__main__":
    main()
