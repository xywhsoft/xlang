"""Measure packed command input versus the same prebuilt command provider in C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xredis import PACKAGE, check_installed


WORKLOADS = {"command": ("size", "write")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs/xredis")
    measure_installed(xl, out, workload, mode, pairs, warm, source=PACKAGE / "bench/command.xl",
                      reference=PACKAGE / "bench/reference.c", peers=("xredis",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "command", measure)
