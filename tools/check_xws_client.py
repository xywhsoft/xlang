"""Verify the xws-client stack with the real xlang toolchain."""

import argparse
import os
import shutil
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
    "check_subprotocol": "demo.v1 false\ndemo.v2 true",
    "attach_upgraded_stream": "chat.v1 ready",
    "verify_upgrade": "tea.v1",
    "connect_with_future": "101 ready",
    "inspect_result": "101 events.v1",
    "connect_synchronously": "online",
    "connect_over_loopback": "101 tea",
    "send_fragments": "hello, WebSocket",
}


def check_peer_failure(xl, out, source, timeout):
    """A failed peer must surface its diagnostic before any success line."""
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    folder = BINDINGS if source else xl.parent / "extlibs"
    if source:
        env["XLANG_PACKAGE_PATH"] = str(folder)
    examples = folder / "xws-client" / "examples"
    for lesson, message in (("inspect_result", "joined"), ("connect_synchronously", "online")):
        case = out / "peer_failure" / lesson
        case.mkdir(parents=True)
        shutil.copyfile(examples / "loopback_peer.xl", case / "loopback_peer.xl")
        probe = case / f"{lesson}.xl"
        original = (examples / probe.name).read_text(encoding="utf-8")
        send = f'connection.textAsync("{message}")'
        if original.count(send) != 1:
            raise ValueError(f"{lesson} no longer has one expected send")
        probe.write_text(original.replace(send, 'connection.textAsync("wrong")'), encoding="utf-8")
        linkage = [] if source else ["--native-linkage", "dynamic"]
        result = subprocess.run([xl, "run", probe, *linkage], cwd=case, env=env,
                                capture_output=True, timeout=timeout)
        (case / "stderr.txt").write_bytes(result.stderr)
        expected = f"RuntimeError: loopback peer expected {message}".encode()
        if not result.returncode or result.stdout or expected not in result.stderr:
            raise ValueError(f"{lesson} lost peer failure: {result.stdout!r} {result.stderr!r}")
        print(f"{lesson} peer failure verified", flush=True)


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
        check_peer_failure(args.xl.resolve(), args.out.resolve(), args.source, args.timeout)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xws-client verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
