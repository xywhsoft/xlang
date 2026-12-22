"""Verify the xws-client stack with the real xlang toolchain."""

import argparse
from pathlib import Path
import subprocess

from check_xhttp_client import BINDINGS, verify


PEERS = ("xhttp", "xhttp-policy", "xhttp-client", "xws", "xws-client")
CONTRACTS = {
    "attach_contract": "xws-client TCP and TLS upgrade, retained early bytes and transfer rollback passed",
    "future_contract": "xws-client sync, Future, shared result, cancellation and failure passed",
    "handshake_contract": "xws-client request cloning, handshake selection and rollback passed",
    "connection_contract": "xws-client WSS handoff, callback scope and clean close passed",
    "connect_failures": "xws-client invalid Upgrade, callback errors, cancellation and allocation rollback passed",
    "writer_contract": "xws Writer framing, UTF-8, compression, rollback and callback lifetime passed",
    "take_contract": "xws Buffer transfer, rollback and alias reuse passed",
}
EXAMPLES = {
    "attach_upgraded_stream": "chat.v1 ready",
    "verify_upgrade": "tea.v1",
    "connect_with_future": "101 ready",
    "inspect_result": "101 events.v1",
    "connect_synchronously": "online",
    "connect_over_loopback": "101 tea",
    "send_fragments": "hello, WebSocket",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    try:
        verify(args.xl.resolve(), args.out.resolve(), args.source, args.timeout,
               source_root=BINDINGS / "xws-client", peers=PEERS,
               contracts=CONTRACTS, examples=EXAMPLES)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xws-client verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
