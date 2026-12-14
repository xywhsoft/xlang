"""Compare xmail operations against the same native provider in one image."""

from check_xhttp_client import BINDINGS
from check_xhttp_server_bench import measure_installed, run_cli
from check_xmail_content import check_installed


PACKAGE = BINDINGS / "xmail"
WORKLOADS = {"mime": ("encode", "decode"), "message": ("inspect", "lookup", "multipart", "reuse", "owned"),
             "tree": ("inspect", "nested", "attachment"), "stream": ("builder", "reuse", "dot"),
             "param": ("missing", "read", "save")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs/xmail")
    measure_installed(xl, out, workload, mode, pairs, warm, source=PACKAGE / f"bench/{workload}.xl",
                      reference=PACKAGE / "bench/reference.c", peers=("xmail",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "mime", measure)
