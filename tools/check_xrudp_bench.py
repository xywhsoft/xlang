"""Compare installed XRUDP wire, datagram and recovery operations against handwritten C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xrudp import PACKAGE, check_installed


WORKLOADS = {"wire": ("decode", "encode", "frames", "accept", "window", "info", "payload", "send", "read",
                      "full", "invalid", "create"),
             "recovery": ("encode", "decode", "range", "sample", "pto", "admission", "preflight", "full",
                          "commit", "discard", "feedback", "create", "setup")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs/xrudp")
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / f"{workload}.xl",
                      reference=bench / "reference.c", peers=("xrudp",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "wire", measure)
