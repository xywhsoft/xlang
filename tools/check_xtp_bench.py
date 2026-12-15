"""Measure xtp against the same restored providers in handwritten C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xtp import PACKAGE, PEERS, WS_PEERS, check_installed


WORKLOADS = {"xtp": ("table", "decode", "find", "size", "visit", "iterate", "buffer", "twice",
                     "reader", "frame", "split", "idle", "cached", "cachedSplit", "prepare",
                     "session", "lanes", "sessionInfo", "inbound", "offer", "drain", "batch",
                     "wsInput", "preferences", "policy", "rudp", "rudpCallback",
                     "submitArray", "submitTable", "messageFind", "replyTable",
                     "batchSize", "batchEncode", "mixedSize", "mixedEncode", "mixedSubmit"),
             "ws_write": ("wsWrite",)}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs")
    bench = PACKAGE / "bench"
    source = "ws_workload.xl" if workload == "ws_write" else "workload.xl"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / source,
                      reference=bench / "reference.c", peers=WS_PEERS if workload == "ws_write" else PEERS,
                      scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "xtp", measure)
