"""Exercise a failed Cluster wait against a private copy of the source package."""

import argparse
import json
from pathlib import Path
import shutil
from unittest.mock import patch

import check_xhttp_client as harness
from check_xjwt import sha256
from check_xredis import PACKAGE


CASE = "cluster_client_wait_fault"
EXPECTED = "xredis failed synchronous wait retained exactly one cancellable Cluster operation"
# Like the upstream explicit-slot white-box fixture, intercept the wait in
# the extension translation unit after including XRT declarations. Only this
# fixture issues a synchronous operation. The SDK and vendor bytes stay intact.
INJECTION = """static xwaitresult xredisTestWaitFailure(xfuture* future)
{
    (void)future;
    return XWAIT_ERROR;
}
#define xrtFutureWait xredisTestWaitFailure
"""


def check(xl, out):
    out.mkdir(parents=True)
    package = out / "bindings/xredis"
    fixture = f"test/{CASE}.xl"
    files = {p.relative_to(PACKAGE).as_posix(): sha256(p) for p in sorted(PACKAGE.rglob("*"))
             if p.is_file() and (p.relative_to(PACKAGE).parts[0] in {"native", "include", "src", "vendor"}
                                 or p.relative_to(PACKAGE).as_posix() in {"xlang.package.json", fixture})}
    for name in files:
        target = package / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(PACKAGE / name, target)
    driver = package / "native/xredis.c"
    body = driver.read_text(encoding="utf8")
    anchor = "#define XREDIS_IMPLEMENTATION"
    if body.count(anchor) != 1 or '#include "xlang_xredis.h"' not in body.split(anchor)[0]:
        raise ValueError("unexpected Redis implementation driver")
    driver.write_text(body.replace(anchor, INJECTION + anchor), encoding="utf8", newline="\n")
    modified = sha256(driver)
    with patch.object(harness, "BINDINGS", package.parent):
        harness.verify(xl, out / "runs", True, 240, source_root=package, peers=("xredis",),
                       contracts={CASE: EXPECTED}, examples={}, check_binding=False)
    for path, digest in files.items():
        wanted = modified if path == "native/xredis.c" else digest
        if sha256(PACKAGE / path) != digest or sha256(package / path) != wanted:
            raise ValueError(f"unexpected source change in {path}")
    report = out / "runs/report.json"
    data = json.loads(report.read_bytes())
    expected = data["cases"][CASE]["standalone"]["source"]
    trace = out / "runs" / CASE / "source/inputs.json"
    inputs = json.loads(trace.read_bytes())
    if (not inputs["complete"] or expected["inputsSha256"] != sha256(trace)
            or modified not in {row["sha256"] for row in inputs["files"]}):
        raise ValueError("injected implementation missing from compiler inputs")
    result = dict(originals=files, injectedDriverSha256=modified, runsSha256=sha256(report),
                  compilerSha256=sha256(xl), harnessSha256=sha256(Path(__file__)))
    (out / "report.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    check(args.xl.resolve(strict=True), args.out.resolve())
