"""Compare direct and snapshot query iteration with handwritten C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xhttp_url import PACKAGE


WORKLOADS = {"append": ("bad_escape", "empty"),
             "query": ("direct", "snapshot", "match", "flags_text", "flags",
                       "snapshot_cursor", "snapshot_text", "snapshot_match",
                       "find_fields", "find_index", "find_bytes", "find_value",
                       "buffer", "snapshot_buffer", "clone_buffer", "reuse_buffer",
                       "reader_new", "reader_seek", "reader_refill",
                       "reader_match", "reader_match_bytes",
                       "reader_index", "reader_value", "reader_flags", "reader_at")}


def measure(xl, out, workload, mode, pairs, warm):
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / f"{workload}.xl",
                      reference=bench / f"{workload}_reference.c", peers=("xhttp",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "query", measure)
