"""Compare xmail MIME operations against the same native provider in one image."""

from check_xhttp_client import BINDINGS
from check_xhttp_server_bench import measure_installed, run_cli


PACKAGE = BINDINGS / "xmail"
WORKLOADS = {"mime": ("encode", "decode")}


def measure(xl, out, workload, mode, pairs, warm):
    for name in ("include/xlang_xmail.h", "src/mail.xl"):
        if (xl.parent / "extlibs/xmail" / name).read_bytes() != (PACKAGE / name).read_bytes():
            raise ValueError(f"restage xmail before measuring {name}")
    measure_installed(xl, out, workload, mode, pairs, warm, source=PACKAGE / "bench/mime.xl",
                      reference=PACKAGE / "bench/reference.c", peers=("xmail",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "mime", measure)
