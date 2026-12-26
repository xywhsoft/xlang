"""Verify staged xws-group with the real xlang toolchain and loopback peers."""

import argparse
from pathlib import Path
import subprocess

from check_xhttp_client import BINDINGS, verify


GROUP_CONTRACTS = {
    "group_failures": "xws-group allocation rollback and index bounds passed",
}

BROADCAST_CONTRACTS = {
    "result_status": "xws-group result snapshots, rejection, cancellation and bounds passed",
    "shared_ref_contract": "xws-group immutable broadcast, empty and partial snapshots passed",
    "inspect_results_contract": "xws-group result order, interruption, reuse and expiry passed",
    "group_contract": "xws-group snapshots, partial broadcast, scoped results and cancellation passed",
}

GROUP_EXAMPLES = {
    "group_lifecycle": "0 0 true",
}

BROADCAST_EXAMPLES = {
    "member_snapshot": "0 1 first",
    "binary_partial": "1 1",
    "cancel_wait": "0 2",
    "inspect_results": "1 1\n2 0",
    "control_frames": "ping pong 1000",
    "broadcast_over_loopback": "2 ready", "broadcast_immutable": "2 shared",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    xl, out = args.xl.resolve(), args.out.resolve()
    try:
        out.mkdir(parents=True)
        package = BINDINGS / "xws-group"
        verify(xl, out / "group", args.source, args.timeout, source_root=package, peers=("xws", "xws-group"),
               contracts=GROUP_CONTRACTS,
               examples=GROUP_EXAMPLES)
        verify(xl, out / "loopback", args.source, args.timeout, source_root=package,
               peers=("xhttp", "xhttp-policy", "xhttp-client", "xws", "xws-client", "xws-group"),
               contracts=BROADCAST_CONTRACTS,
               examples=BROADCAST_EXAMPLES, check_binding=False)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xws-group verification failed: {error}\n")
    print(out)


if __name__ == "__main__":
    main()
