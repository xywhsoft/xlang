"""Verify the xhttp-server source or matched native candidate."""

import argparse
from pathlib import Path
import subprocess

from check_xhttp_client import BINDINGS, verify


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    try:
        verify(args.xl.resolve(), args.out.resolve(), args.source, args.timeout,
               source_root=BINDINGS / "xhttp-server", peers=("xhttp", "xhttp-server"),
               contracts={
                   "service_contract": "xhttp-server keep-alive, request scope and shutdown passed",
                   "service_failures": "xhttp-server start rollback, callback failure and abort passed",
               }, examples={"serve_over_loopback": "200 hello"})
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xhttp-server verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
