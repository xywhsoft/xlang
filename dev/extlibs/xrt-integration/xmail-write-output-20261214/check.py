"""Reproduce the bool plus output-size projection gap against an installed xmail candidate."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess


CONTROL = r'''#include "xlang_xmail.h"
#include <string.h>

bool verifyWrite(void)
{
    size_t count = 0;
    char result[7] = "!!!!!!";
    if (!xrtMailBase64Write("A", 1, 0, NULL, 0, &count) || count != 6) return false;
    count = 0;
    if (xrtMailBase64Write("A", 1, 0, result, 6, &count) || count != 6 ||
        memcmp(result, "!!!!!!", 7) || !xrtGetError()) return false;
    xrtClearError();
    count = 0;
    return xrtMailBase64Write("A", 1, 0, result, 7, &count) &&
        count == 6 && memcmp(result, "QQ==\r\n", 7) == 0;
}
'''

ENTRY = '''import "xmail" as mail
extern "verifyWrite" @no_raise func verify() as bool
func main(...) as int
    assert mail.headerNameValid("Subject") and verify()
    println("write control passed")
    return 0
end
'''

DIRECT = '''import "xmail" as mail
extern "xrtMailBase64Write" @header("xlang_xmail.h") @no_raise @c_span(0,"const void*","size_t") @c_span(2,"char*","size_t") @c_outputs(-1,5) func base64Write(bytes data, c_size lineSize, Buffer? output=null) as (bool,c_size)
func main(...) as int
    auto ok, count = base64Write(b"A", c_size(0))
    assert ok and count == c_size(6)
    return 0
end
'''


def check(xl, out):
    out.mkdir(parents=True)
    for name, text in (("write_peer.c", CONTROL), ("control.xl", ENTRY), ("direct.xl", DIRECT)):
        (out / name).write_text(text, encoding="utf8", newline="\n")
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    result = {"compilerSha256": hashlib.sha256(xl.read_bytes()).hexdigest(), "runs": {}}
    for mode in ("static", "dynamic"):
        for case in ("control", "direct"):
            args = [xl, "run", out / (case + ".xl"), "--native-linkage", mode]
            if case == "control":
                args.extend([out / "write_peer.c", "--inc-path", xl.parent / "extlibs/xmail/include"])
            proc = subprocess.run(args, cwd=out, env=env, capture_output=True, timeout=120)
            log = proc.stdout + proc.stderr
            name = case + "-" + mode
            (out / (name + ".log")).write_bytes(log)
            if case == "control":
                valid = proc.returncode == 0 and proc.stdout.strip() == b"write control passed"
            else:
                valid = proc.returncode != 0 and b"[sem] C return projection requires c_int at logical ordinal zero" in log
            if not valid:
                raise RuntimeError(f"{name}: review a changed outcome\n{log.decode('utf8', 'replace')}")
            result["runs"][name] = {"status": proc.returncode, "logSha256": hashlib.sha256(log).hexdigest()}
    (out / "report.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    print("C controls passed. Direct bool plus output-size projection remains unavailable.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve())
