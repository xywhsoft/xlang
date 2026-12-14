"""Verify offline xmail using a real compiler and standalone images."""

import argparse
from pathlib import Path
import subprocess

from check_xhttp_client import BINDINGS, verify


CONTRACTS = {"content_contract": "xmail content passed",
             "content_failures": "xmail errors and allocation recovery passed"}
EXAMPLES = {"compose_header": "Weekly report",
            "encode_attachment": "attachment bytes 4 encoded bytes 10",
            "convert_body": "café"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--timeout", type=int, default=180)
    args = parser.parse_args()
    try:
        verify(args.xl.resolve(), args.out.resolve(), args.source, args.timeout, source_root=BINDINGS / "xmail",
               peers=("xmail",), contracts=CONTRACTS, examples=EXAMPLES)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xmail source verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
