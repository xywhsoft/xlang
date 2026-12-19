"""Compare RPC duplex endpoints, calls, dispatch, coding, response and pending operations against handwritten C using the installed provider."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xrpc import PACKAGE, check_installed


WORKLOADS = {"pending": ("size", "write", "create", "match", "batch", "indexed"),
             "receive": ("decode", "read", "retain", "receive", "text", "invalid"),
             "encode": ("size", "write", "escape", "vector", "batch", "capacity"),
             "methods": ("open", "find", "miss", "retain", "dispatch", "info"),
             "dispatch": ("unknown", "notify", "reply", "write", "batch", "sink", "allocate"),
             "call": ("poll", "state", "result", "responses", "close", "notify", "batch", "cancel", "invalid"),
             "duplex": ("idle", "info", "wire", "retain", "notify", "sender", "batch", "incoming", "invalid", "create")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs/xrpc")
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / f"{workload}.xl",
                      reference=bench / "reference.c", peers=("xrpc",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "pending", measure)
