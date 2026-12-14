"""Compare Redis command and reply operations against the same prebuilt codec in C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xredis import PACKAGE, check_installed


WORKLOADS = {"command": ("size", "write"), "reply": ("events", "replies", "get")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs/xredis")
    measure_installed(xl, out, workload, mode, pairs, warm, source=PACKAGE / f"bench/{workload}.xl",
                      reference=PACKAGE / "bench/reference.c", peers=("xredis",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "command", measure)
