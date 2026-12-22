"""Compare the installed IMAP wire and session provider from xlang and handwritten C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_ximap import PACKAGE, PEERS, check_installed


WORKLOADS = {"session": ("init", "auth", "noop", "noop-summary", "last", "last-summary"),
             "write": ("query", "reuse"),
             "wire": ("reply", "buffer", "literal", "code", "number", "miss", "cursor",
                      "atom", "sequence", "lookup", "quote", "command", "binary", "invalid",
                      "data", "status", "search", "esearch", "fetch", "body", "mutable", "children",
                      "parameters", "malformed")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs")
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / f"{workload}.xl",
                      reference=bench / "reference.c", peers=PEERS, scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "wire", measure)
