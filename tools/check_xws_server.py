"""Verify staged xws-server with xlang and real loopback peers."""

import argparse
from pathlib import Path
import subprocess

from check_xhttp_client import BINDINGS, verify
from check_xhttp_server import check_server_adapters


CONTRACTS = {
    "route_tls_contract": "xws-server HTTPS and WSS routes, secure origin and shutdown handoff passed",
    "route_contract": "xws-server fixed routes, origin, authorization, release and rollback passed",
    "server_contract":
    "xws-server early frames, control frames, scoped completion, rollback and rejection passed",
    "accept_contract": "xws-server owned Reply, protected headers, snapshot and Upgrade rollback passed",
    "future_contract": "xws-server Upgrade Future transfer, cancellation, abandonment and rollback passed",
    "deflate_policy_contract":
    "xws-server deflate policy decline, required negotiation, scoped views and callback errors passed",
    "wss_contract": "xws-server verified TLS Upgrade and permessage-deflate passed",
}

EXAMPLES = {
    "check_subprotocol": "chat.v1 false\nchat.v2 true",
    "version_required": "426 websocket 13",
    "configure_server": "1 true", "upgrade_over_loopback": "101 ready",
    "upgrade_over_tls": "101 alerts.v1 online",
    "add_upgrade_headers": "101 demo-42", "select_deflate_window": "13 12",
    "await_upgrade": "101 ready", "route_by_room": "403 101 ready",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--xhttp-build", type=Path, help="stage_xhttp_native build.json for precompiled adapters")
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    try:
        if not args.source:
            check_server_adapters(args.xl.resolve().parent / "extlibs", args.xhttp_build)
        verify(
            args.xl.resolve(), args.out.resolve(), args.source, args.timeout,
            source_root=BINDINGS / "xws-server",
            peers=("xhttp", "xhttp-server", "xws", "xws-server"),
            contracts=CONTRACTS,
            examples=EXAMPLES,
        )
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xws-server verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
