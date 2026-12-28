"""Compare XWS-Client subprotocol selection with C using one in-memory response."""

from check_xhttp_client import BINDINGS
from check_xhttp_server_bench import measure_installed, run_cli
from check_xws_client import PEERS


WORKLOADS = {"handshake": ("protocol", "protocol_copy")}


def measure(xl, out, workload, mode, pairs, warm):
    bench = BINDINGS / "xws-client" / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "handshake_workload.xl",
                      reference=bench / "handshake_reference.c", peers=PEERS, scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "handshake", measure)
