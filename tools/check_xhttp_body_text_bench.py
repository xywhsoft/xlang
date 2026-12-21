"""Compare XHTTP text body creation and buffered text insertion to hand-written C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xhttp_url import PACKAGE


WORKLOADS = {"body_text": ("builder", "from_text")}


def measure(xl, out, workload, mode, pairs, warm):
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "body_text.xl",
                      reference=bench / "body_text_reference.c", peers=("xhttp",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "body_text", measure)
