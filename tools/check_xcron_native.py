"""Exercise calendar and scheduler sources or both installed native providers and their consumers."""

import argparse
from pathlib import Path

from check_xcron import EXAMPLES, PACKAGE
from check_xhttp_client import verify
from check_xhttp_policy import artifacts
from check_xjwt import sha256
from check_xrt_shared_consumer import verify as shared


CONTRACTS = {
    "local_contract": "xcron local expression, description and time bounds passed",
    "scheduler_contract": "xcron scheduler contract checks passed",
    "scheduler_prepared": "xcron prepared callbacks passed",
    "calendar_contract": "xcron calendar contract checks passed",
    "calendar_allocation_failures": "xcron calendar allocation checks passed",
}


def check(xl, out, source):
    if {p.stem for p in (PACKAGE / "examples").glob("*.xl")} != EXAMPLES.keys():
        raise ValueError("missing XCRON lesson or expectation")
    if not source:
        package = xl.parent / "extlibs/xcron"
        artifacts(package)
        for part in ("examples", "src", "include", "vendor"):
            for item in (PACKAGE / part).glob("*"):
                if item.is_file() and item.name != ".gitattributes" and sha256(item) != sha256(package / part / item.name):
                    raise ValueError(f"stale XCRON file {item}")
    verify(xl, out, source, 360, source_root=PACKAGE, peers=("xcron",), contracts=CONTRACTS, examples=EXAMPLES)
    if not source:
        for case, expected in CONTRACTS.items():
            shared(xl, out / ("shared-" + case), "xcron", case, expected)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.source)
