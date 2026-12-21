"""Compare XHTTP generated body creation, reader setup and repeated reads to hand-written C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xhttp_url import PACKAGE


WORKLOADS = {"body_source": ("next", "open", "create")}


def measure(xl, out, workload, mode, pairs, warm):
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "body_source.xl",
                      reference=bench / "body_source_reference.c", peers=("xhttp",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "body_source", measure)
