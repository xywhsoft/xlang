"""Count legacy HTTP resource drops in private, instrumented copies of the packages."""

import argparse
from collections import Counter
import json
from pathlib import Path
import re
import shutil
import tempfile

import check_http_compat as suite


TARGETS = {
    "xhttp.body": {
        "xhttp_body_destroy_abi": "Body",
        "xhttp_body_reader_destroy_abi": "Reader",
        "xhttp_body_chunk_destroy_abi": "BodyChunk",
    },
    "xhttp.body_stream": {
        "xhttp_body_stream_destroy": "Stream",
        "xhttp_body_stream_info_destroy": "Info",
    },
}
# This source is appended to the test copy only. The native implementation still
# owns the reference, shares it with the reader and gives each chunk its own lease.
LEASE = r'''/* Instrumented only in the private test copy of xhttp.body. */
static const uint8 httpRetireData[] = "abcdef";
static int httpRetireLive;

static void httpRetireRelease(ptr context, cbytes data, size_t size)
{
    if (context != &httpRetireLive || !httpRetireLive || data != httpRetireData || size != 6) {
        puts("invalid release");
        return;
    }
    httpRetireLive = 0;
    puts("release lease");
}

XLANG_XHTTP_BODY_EXPORT void* http_retirement_fixture(void)
{
    httpRetireLive = 1;
    return xrtHttpBodyReference((xbytesview){httpRetireData, 6}, httpRetireRelease, &httpRetireLive);
}
'''
PROGRAM = '''import xhttp.body
import xhttp.body_stream
from xhttp.body import Body, BodyReader, BodyChunk
from xhttp.body_stream import BodyStream, BodyStreamInfo

extern "http_retirement_fixture" func makeLease() as point



// 持有普通别名、共享引用和独立数据租约，保留到模块退役。
bool early = MODE
Body source = Body(makeLease())
Body alias = source
Body shared = alias.share()
assert alias.handle == shared.handle
BodyReader reader = shared.open()
BodyChunk? first = reader.next(3)
if first == null then throw RuntimeError "missing lease" end
assert first.text() == "abc"
assert reader.bytesRead == 3
if early then
    source.handle = null
    assert alias.handle == null
    shared.handle = null
    reader.handle = null
    assert first.text() == "abc"
    println("lease after close")
end

BodyStream stream = BodyStream.open(8, 1)
BodyStream another = stream.share()
assert stream.nativeHandle() == another.nativeHandle()
assert stream.writeText("queue") == xhttp.body_stream.STREAM_OK
BodyStreamInfo snapshot = another.info()
assert snapshot.pendingBytes == 5
assert stream.close()
assert another.close()
if early then
    stream.handle = null
    another.handle = null
    assert snapshot.pendingBytes == 5
else
    assert source.length == 6 and shared.length == 6
end
println("top-level owners alive")
'''


# In its own temporary directory, leave a file unopened, a second reader
# partway through the file and its first leased chunk alive at retirement.
FILES = """import xhttp.body
import xhttp.body_async
import xhttp.body_file
from xhttp.body import Body, BodyChunk
from xhttp.body_async import AsyncBodyReader
from xhttp.body_file import BodyFileConfig

string path = "kept-file.txt"
assert not file.exists(path)
assert file.writeText(path, "abcde")
Body unopened = await xhttp.body_file.open(path)
Body partial = await xhttp.body_file.open(path, BodyFileConfig(2))
AsyncBodyReader reader = AsyncBodyReader(partial)
BodyChunk? chunk = await reader.nextAsync(1)
if chunk == null then throw RuntimeError "expected a byte" end
assert chunk.text() == "a" and unopened.length == 5
println("file leases ok")
"""


def instrument(packages, destination, names):
    for name in names:
        shutil.copytree(packages / name, destination / name)
    for name, drops in TARGETS.items():
        source = destination / name / "src/xlang" / (name.replace(".", "_") + "_native.c")
        text = "#include <stdio.h>\n" + source.read_text(encoding="utf-8-sig")
        for symbol, kind in drops.items():
            # Count entry to the real destructor with a non-null argument.
            signature = r"(void " + re.escape(symbol) + r"\(\s*void\* (\w+)\s*\)\s*\{)"
            text, count = re.subn(signature, rf'\1\n    if (\2) puts("drop {kind}");', text)
            if count != 1:
                raise ValueError(f"Expected one definition of {symbol}, found {count}")
        if name == "xhttp.body":
            text += "\n" + LEASE
        source.write_text(text, encoding="utf-8")


def verify_trace(stdout, expected):
    lines = stdout.splitlines()
    # Independent roots may be destroyed in any order. The final lease must
    # survive the last access, and every individual owning slot must be dropped.
    if lines.count("top-level owners alive") != 1:
        return False
    index = lines.index("top-level owners alive")
    before, after = lines[:index], lines[index + 1:]
    if expected == "early":
        if len(before) != 6 or before[3] != "lease after close":
            return False
        if Counter(before[:3]) != Counter({"drop Body": 2, "drop Reader": 1}):
            return False
        if before[4:] != ["drop Stream", "drop Stream"]:
            return False
    elif before:
        return False
    remaining = Counter({"drop Info": 1, "drop BodyChunk": 1, "release lease": 1})
    if expected == "global":
        remaining.update({"drop Body": 2, "drop Reader": 1, "drop Stream": 2})
    if Counter(after) != remaining:
        return False
    last_use = max(i for i, event in enumerate(after)
                   if event in ("drop BodyChunk", "drop Reader", "drop Body"))
    return after.index("release lease") > last_use


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, default=suite.RUNTIME / "xl.exe")
    parser.add_argument("--packages", type=Path, default=suite.RUNTIME / "extlibs")
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    cli, packages = args.cli.resolve(), args.packages.resolve()
    names = [*TARGETS, "xhttp.body_file"]
    inputs = suite.inputs(cli, packages, names)
    work = suite.ROOT / "build/test"
    work.mkdir(parents=True, exist_ok=True)
    results = []
    with tempfile.TemporaryDirectory(prefix="http-owners-", dir=work) as temp:
        root = Path(temp)
        staged = root / "extlibs"
        instrument(packages, staged, inputs["trees"])
        traced = suite.inputs(cli, staged, names)
        for mode in ("global", "early"):
            source = root / (mode + ".xl")
            source.write_text(PROGRAM.replace("MODE", str(mode == "early").lower()), encoding="utf-8")
            result = suite.run_case(("owners", source, mode), cli, staged, root,
                                    validate_output=verify_trace)
            results.append(result)
            print("PASS" if result["passed"] else "FAIL", mode, flush=True)
            if not result["passed"]:
                print(json.dumps(result["steps"], ensure_ascii=False), flush=True)
        source = root / "files.xl"
        source.write_text(FILES, encoding="utf-8")
        result = suite.run_case(("owners", source, "file leases ok"), cli, packages, root)
        results.append(result)
        print("PASS" if result["passed"] else "FAIL", "files", flush=True)
        if not result["passed"]:
            print(json.dumps(result["steps"], ensure_ascii=False), flush=True)
        stable = traced == suite.inputs(cli, staged, names)
    stable = stable and inputs == suite.inputs(cli, packages, names)
    report = {"inputs": inputs, "traceInputs": traced, "inputsUnchanged": stable, "results": results}
    if args.report:
        args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return int(not stable or any(not r["passed"] for r in results))


if __name__ == "__main__":
    raise SystemExit(main())
