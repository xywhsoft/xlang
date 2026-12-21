"""Compare XHTTP text request updates with and without temporary bodies to hand-written C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xhttp_url import PACKAGE


WORKLOADS = {"request_text": ("direct", "typed", "handle", "reuse")}


def measure(xl, out, workload, mode, pairs, warm):
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "request_text.xl",
                      reference=bench / "request_text_reference.c", peers=("xhttp",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "request_text", measure)
