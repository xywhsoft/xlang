"""Compare NetBytes sends and close status reads to C calls on the same connection."""

from pathlib import Path

from check_xhttp_server_bench import measure_installed, run_cli
from check_xws import PEERS


BENCH = Path(__file__).resolve().parents[1] / "lib/bindings/xws/bench"


WORKLOADS = {"payload": ("direct", "convert"), "close": ("snapshot", "visit", "reuse")}


def measure(xl, out, workload, mode, pairs, warm):
    measure_installed(xl, out, workload, mode, pairs, warm,
                      source=BENCH / f"{workload}_workload.xl", reference=BENCH / "payload_reference.c",
                      peers=PEERS, scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "payload", measure)
