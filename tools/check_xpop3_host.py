"""Run the original XRT POP3 wire tests against restored XMail and XPOP3 providers."""

from pathlib import Path

from check_xmail_wire_host import check as run_original, run_cli
from check_xpop3 import check_installed


CASES = {"wire": "\n".join([*(f"[PASS] POP3 UIDL length {n}" for n in (0, 1, 69, 70, 71, 510)),
                             "[PASS] POP3 UIDL all 256 octets"])}

FIXTURE = "extlibs/xpop3/tests/test_pop3.c"


ENTRY = """import "xpop3" as pop
extern "xpop3TestRun" @no_raise func perform() as c_int
func main(...) as int
    assert pop.Pop3.capability("UIDL") == pop.XPOP3_CAP_UIDL
    assert perform() == 0
    return 0
end
"""

PROBE = """#include "xlang_xpop3.h"
#define main xpop3TestRun
#include "@FIXTURE@"
#undef main
"""


def check(xl, xrt, out):
    run_original(xl, xrt, out, product="xpop3", cases=CASES, fixture=FIXTURE, entry_source=ENTRY,
                 probe_source=PROBE, check_installed=check_installed, harness=Path(__file__))


if __name__ == "__main__":
    run_cli(__doc__, check)
