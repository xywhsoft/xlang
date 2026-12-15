"""Measure xtp against the same restored providers in handwritten C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xtp import PACKAGE, PEERS, check_installed


WORKLOADS = {"xtp": ("table", "decode", "find", "size", "visit", "iterate", "buffer", "twice",
                     "reader", "frame", "split", "idle", "cached", "cachedSplit", "prepare",
                     "session", "lanes", "sessionInfo", "inbound", "offer", "drain", "batch",
                     "wsInput", "preferences", "policy", "rudp", "rudpCallback")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs")
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "workload.xl",
                      reference=bench / "reference.c", peers=PEERS, scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "xtp", measure)
