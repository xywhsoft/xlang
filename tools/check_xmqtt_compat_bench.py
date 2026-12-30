"""Measure the MQTT 3.1.1 migration API against direct XMQTT calls."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xmqtt_wire import PACKAGE


WORKLOADS = {"compat": ("header", "publish", "payload", "payload_range", "payload_into", "reuse", "buffer", "buffer_size",
                        "prefix_range", "prefix_into")}


def measure(xl, out, workload, mode, pairs, warm):
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "compat.xl",
                      reference=bench / "compat_reference.c", peers=("xmqtt",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "compat", measure)
