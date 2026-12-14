"""Verify the xhttp-server source or matched native candidate."""

import argparse
from pathlib import Path
import subprocess

from check_xhttp_client import BINDINGS, verify


def check_server_adapters(root):
    # The XRT headers and provider exports did not change when retained
    # requests gained cross-thread retirement. A stale adapter can run the
    # entire test and then spin while the JIT drains the exited Worker.
    for relative in ("xhttp/native/server.c", "xhttp-server/native/server.c",
                     "xhttp-server/include/xlang_http_service.h", "xhttp-server/src/server.xl"):
        path = Path(relative)
        if (root / path).read_text(encoding="utf-8") != (BINDINGS / path).read_text(encoding="utf-8"):
            raise ValueError(f"stale {path.as_posix()} in the candidate, restage {path.parts[0]} from this checkout")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    try:
        if not args.source:
            check_server_adapters(args.xl.resolve().parent / "extlibs")
        verify(args.xl.resolve(), args.out.resolve(), args.source, args.timeout,
               source_root=BINDINGS / "xhttp-server", peers=("xhttp", "xhttp-server"),
               contracts={
                   "route_events_contract":
                   "xhttp-server route phases, body policies, pause, copied bytes and scoped views passed",
                   "route_events_failures":
                   "xhttp-server route callback failures, body limit, registration rollback and release passed",
                   "service_contract": "xhttp-server keep-alive, request scope and shutdown passed",
                   "service_failures": "xhttp-server start rollback, callback failure and abort passed",
                   "router_contract": "xhttp-server router ownership, dispatch, scoped params and rollback passed",
                   "service_tls_contract": "xhttp-server direct and routed HTTPS trust, selector lifetime and resumption passed",
                   "service_tls_failures":
                   "xhttp-server direct and routed HTTPS ALPN rejection, allocation rollback and handshake timeout passed",
               }, examples={"serve_over_loopback": "200 hello", "serve_https_over_loopback": "200 secure",
                            "route_over_loopback": "200 blue", "route_https_over_loopback": "200 blue",
                            "stream_upload_over_loopback": "200 streamed"})
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xhttp-server verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
