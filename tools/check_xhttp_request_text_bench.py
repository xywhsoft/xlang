"""Compare XHTTP request body updates and field access with hand-written C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xhttp_url import PACKAGE


WORKLOADS = {
    "request_text": ("direct", "typed", "handle", "reuse"),
    "request_fields": ("reuse", "borrow", "copy", "edit"),
}


def measure(xl, out, workload, mode, pairs, warm):
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / f"{workload}.xl",
                      reference=bench / f"{workload}_reference.c",
                      peers=("xhttp",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "request_text", measure)
