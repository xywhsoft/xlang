"""Run the original XRT IMAP wire, data and body tests against restored XMail and XIMAP providers."""

from pathlib import Path

from check_xmail_wire_host import check as run_original, run_cli
from check_ximap import check_installed


CASES = {"wire": "", "data": "", "body": ""}

FIXTURES = {"wire": "test_imap.c", "data": "test_imap_data.c", "body": "test_imap_body.c"}


ENTRY = """import "ximap" as imap
extern "ximapTestRun" @no_raise func perform() as c_int
func main(...) as int
    assert imap.Imap.capability("IDLE") == imap.XIMAP_CAP_IDLE
    assert perform() == 0
    return 0
end
"""

PROBE = """#include "xlang_ximap.h"
#define main ximapTestRun
#include "@FIXTURE@"
#undef main
"""


def check(xl, xrt, out):
    for case, expected in CASES.items():
        fixture = "extlibs/ximap/tests/" + FIXTURES[case]
        run_original(xl, xrt, out / case, product="ximap", cases={case: expected}, fixture=fixture,
                     entry_source=ENTRY, probe_source=PROBE, check_installed=check_installed, harness=Path(__file__))


if __name__ == "__main__":
    run_cli(__doc__, check)
