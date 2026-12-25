"""Compare two-member WebSocket broadcasts and result inspection against C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xhttp_client import BINDINGS
from check_xws_client import PEERS


WORKLOADS = {"broadcast": ("callback", "status"), "result": ("callback", "status", "reuse", "batch")}


def measure(xl, out, workload, mode, pairs, warm):
    bench = BINDINGS / "xws-group" / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / f"{workload}_workload.xl",
                      reference=bench / "reference.c", peers=(*PEERS, "xws-group"), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "broadcast", measure)
