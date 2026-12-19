"""Compare the installed POP3 provider from xlang and handwritten C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xpop3 import PACKAGE, PEERS, check_installed


WORKLOADS = {"session": ("init", "auth", "totals"),
             "write": ("query", "reuse"),
             "wire": ("reply", "buffer", "stat", "list", "uidl", "capability", "lookup", "command", "binary", "invalid")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs")
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / f"{workload}.xl",
                      reference=bench / "reference.c", peers=PEERS, scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "wire", measure)
