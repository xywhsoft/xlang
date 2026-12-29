"""Verify the xws source and matched native package configuration contracts."""

import argparse
from pathlib import Path
import subprocess

from check_xhttp_client import BINDINGS, verify


PEERS = ("xhttp", "xhttp-policy", "xhttp-client", "xws", "xws-client")
FRAME_CONTRACTS = {
    "close_contract": "xws cancellation and peer disconnect without a close frame passed",
    "net_bytes_contract": "xws NetBytes slices, fragment retry, empty messages and async ownership passed",
    "ref_contract": "xws immutable bytes, caller replacement, fragment retry and early release passed",
    "frames_contract": "xws control frames, transport observations, flow control and close passed",
    "compress_contract": "xws compressed direct, async and writer messages passed",
}
FRAME_LESSONS = {
    "close_handshake": "bye\nremote 1000 local 1000",
    "send_net_bytes": "original 5 sent 3",
    "send_immutable": "original replaced",
    "send_ping": "ping received",
    "pause_and_resume": "two messages",
    "send_compressed": "compressed note",
    "reply_compressed": "sensor-7 42 C",
    "split_utf8": "你好",
    "move_buffers": "tag 4",
    "watch_transport": "tcp ready",
    "retry_buffer": "retained 2",
    "drain_queue": "queued 0 0",
    "compress_records": "block 3 saved",
}


CONFIG_EXAMPLES = {
    "configure_connection": "client 65536 16384 5000",
    "configure_compressed_connection": "deflate 12 65536",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--timeout", type=int, default=120)
    parser.add_argument("--frames", action="store_true",
                        help="also exercise loopback frames with xws-client and its HTTP dependencies")
    args = parser.parse_args()
    try:
        verify(args.xl.resolve(), args.out.resolve(), args.source, args.timeout,
               source_root=BINDINGS / "xws", peers=("xws",),
               contracts={"config_contract": "xws native defaults and negotiated deflate config passed",
                          "config_failures": "xws invalid budgets and allocation-free validation passed"},
               examples=CONFIG_EXAMPLES)
        if args.frames:
            verify(args.xl.resolve(), args.out.resolve() / "frames", args.source, args.timeout,
                   source_root=BINDINGS / "xws", peers=PEERS, contracts=FRAME_CONTRACTS,
                   examples=FRAME_LESSONS, check_binding=False)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xws verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
