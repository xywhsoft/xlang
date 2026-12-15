"""Exercise XTP TCP allocation failures with a fresh loopback engine per budget."""

import argparse
from pathlib import Path

from check_xhttp_client import verify
from check_xrt_shared_consumer import verify as verify_shared
from check_xtp import PACKAGE, PEERS, check_installed


def check(xl, out):
    check_installed(xl.parent / "extlibs")
    case = "tcp_allocations"
    expected = "xtp TCP send allocation recovery passed"
    for source in (True, False):
        verify(xl, out / ("src" if source else "installed"), source, 240, source_root=PACKAGE, peers=PEERS,
               contracts={case: expected}, examples={}, check_binding=False)
    verify_shared(xl, out / "shared", "xtp", case, expected)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve())
