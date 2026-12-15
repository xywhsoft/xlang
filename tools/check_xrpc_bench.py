"""Compare exact RPC ID and pending operations against handwritten C using the installed provider."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xrpc import PACKAGE, check_installed


WORKLOADS = {"pending": ("size", "write", "create", "match", "batch", "indexed")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs/xrpc")
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "pending.xl",
                      reference=bench / "reference.c", peers=("xrpc",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "pending", measure)
