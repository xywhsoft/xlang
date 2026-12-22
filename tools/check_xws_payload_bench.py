"""Compare sending a NetBytes range directly or via toBytes with a C view on the same worker."""

from pathlib import Path

from check_xhttp_server_bench import measure_installed, run_cli
from check_xws import PEERS


BENCH = Path(__file__).resolve().parents[1] / "lib/bindings/xws/bench"


def measure(xl, out, workload, mode, pairs, warm):
    measure_installed(xl, out, workload, mode, pairs, warm,
                      source=BENCH / "payload_workload.xl", reference=BENCH / "payload_reference.c",
                      peers=PEERS, scenarios=("direct", "convert"))


if __name__ == "__main__":
    run_cli(__doc__, ("payload",), "payload", measure)
