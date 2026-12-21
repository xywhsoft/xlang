"""Compare XHTTP stream reservation, synchronous body filling and byte writes to hand-written C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xhttp_url import PACKAGE


WORKLOADS = {"body_fill": ("fill", "again", "copy", "fresh")}


def measure(xl, out, workload, mode, pairs, warm):
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "body_fill.xl",
                      reference=bench / "body_fill_reference.c", peers=("xhttp",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "body_fill", measure)
