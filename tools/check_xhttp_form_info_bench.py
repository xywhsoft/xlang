"""Compare two ways to total multipart upload sizes with handwritten C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xhttp_url import PACKAGE


WORKLOADS = {"form_info": ("info", "text", "full")}


def measure(xl, out, workload, mode, pairs, warm):
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "form_info.xl",
                      reference=bench / "form_info_reference.c", peers=("xhttp",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "form_info", measure)
