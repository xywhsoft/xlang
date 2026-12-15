"""Compare installed XRUDP wire, datagram, recovery, stream, address, cipher, Noise, handshake, session and endpoint operations against handwritten C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xrudp import PACKAGE, check_installed


WORKLOADS = {"wire": ("decode", "encode", "frames", "accept", "window", "info", "payload", "send", "read",
                      "full", "invalid", "create"),
             "recovery": ("encode", "decode", "range", "sample", "pto", "admission", "preflight", "full",
                          "commit", "discard", "feedback", "create", "setup"),
             "stream": ("check", "receive", "batch", "batch64", "commit", "over", "write", "peek",
                        "feedback", "framing", "decode", "short", "malformed", "create"),
             "address": ("request", "indication", "response", "error", "decode", "bad", "offer", "wait",
                         "state", "turn", "candidates", "init", "open", "group"),
             "cipher": ("state", "seal", "inspect", "roundtrip", "inplace", "duplicate", "short", "issue",
                        "verify", "previous", "expired", "create", "update"),
             "noise": ("info", "short", "truncated", "parameters", "public", "create", "register", "reject",
                       "handshake", "transfer", "authorize", "shortLiteral"),
             "handshake": ("defaults", "encode", "decode", "info", "wait", "short", "retry", "refuse",
                           "start", "accept", "trust", "exchange", "transfer"),
             "session": ("defaults", "budget", "state", "stream", "event", "empty", "idle",
                         "write", "message", "channel", "blocked", "register", "open", "transfer"),
             "endpoint": ("defaults", "operation", "state", "info", "retain", "checks", "quota", "peer", "identity", "session", "peerRef", "empty", "write", "submit", "reject", "literal", "buffer")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs/xrudp")
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / f"{workload}.xl",
                      reference=bench / "reference.c", peers=("xrudp",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "wire", measure)
