"""Compare installed xws-server bindings with C in the same standalone image."""

from check_xhttp_server import BINDINGS
from check_xhttp_server_bench import measure_installed, run_cli, summarize


BENCH = BINDINGS / "xws-server" / "bench"
PEERS = ("xhttp", "xhttp-server", "xws", "xws-server")
WORKLOADS = {"route": ("empty", "register", "dispatch", "dispatch_copy"), "future": ("upgrade",),
             "preview": ("present", "inspect", "snapshot", "protocol", "protocol_copy")}


def measure(xl, out, workload, mode, pairs, warm, *, xhttp_build=None):
    packages = xl.parent / "extlibs"
    for path in ("native/server.c", "native/upgrade_events.c", "include/xlang_xws_server.h", "src/server.xl"):
        installed = (packages / "xws-server" / path).read_text(encoding="utf-8")
        if installed != (BENCH.parent / path).read_text(encoding="utf-8"):
            raise ValueError(f"stale xws-server adapter {path}")
    measure_installed(xl, out, workload, mode, pairs, warm, source=BENCH / f"{workload}_workload.xl",
                      reference=BENCH / "reference.c", peers=PEERS, scenarios=WORKLOADS[workload],
                      xhttp_build=xhttp_build)


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "route", measure, http_server=True)
