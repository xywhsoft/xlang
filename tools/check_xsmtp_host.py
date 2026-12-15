"""Run the original XRT SMTP wire tests against restored XMail and XSMTP providers."""

from pathlib import Path

from check_xmail_wire_host import check as run_original, run_cli
from check_xsmtp import check_installed


CASES = {"wire": ""}

FIXTURE = "extlibs/xsmtp/tests/test_smtp.c"


ENTRY = """import "xsmtp" as smtp
extern "xsmtpTestRun" @no_raise func perform() as c_int
func main(...) as int
    assert smtp.Smtp.capability("SIZE") == smtp.XSMTP_CAP_SIZE
    assert perform() == 0
    return 0
end
"""

PROBE = """#include "xlang_xsmtp.h"
#define main xsmtpTestRun
#include "@FIXTURE@"
#undef main
"""


def check(xl, xrt, out):
    run_original(xl, xrt, out, product="xsmtp", cases=CASES, fixture=FIXTURE, entry_source=ENTRY,
                 probe_source=PROBE, check_installed=check_installed, harness=Path(__file__))


if __name__ == "__main__":
    run_cli(__doc__, check)
