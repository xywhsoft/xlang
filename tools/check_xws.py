"""Verify the xws source and matched native package configuration contracts."""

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
               source_root=BINDINGS / "xws", peers=("xws",),
               contracts={"config_contract": "xws native defaults and negotiated deflate config passed",
                          "config_failures": "xws invalid budgets and allocation-free validation passed"},
               examples={"configure_connection": "client 65536 16384 5000",
                         "configure_compressed_connection": "deflate 12 65536"})
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xws verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
