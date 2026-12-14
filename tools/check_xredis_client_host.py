"""Run upstream Redis client C tests on the XRT embedded in xl and standalone AOT."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from check_xhttp_native import ENGINE_NAMES
from check_xjwt import binary_imports, run, sha256
from check_xredis import HOST, PACKAGE, lock_inputs
from inventory_xrt_extlibs import BASELINE
from snapshot_xrt_extlibs import git, read_blobs
from stage_xjwt_dynamic import write_text, xrt_imports


CASES = {
    "test_tls_auth": ("TLS authentication: retained signer/configs before DNS; three factories; "
                      "binary pipeline; no-request policy; faults/quota/close/lifetimes"),
    "test_tls_host": "16 Redis DNS/IPv4/IPv6/long-host cases, wire SNI, pinned identity, explicit overrides and quiet inference",
    "test_transaction": ("atomic transactions: staged MULTI/QUEUED/EXEC/DISCARD; exclusive FIFO; "
                         "typed uncertainty; TLS; failure/cancel/quota/lifetimes"),
    "test_watch": ("WATCH: exclusive ready/idle claim; binary reads; sealed commit; conflict/queue/runtime errors; "
                   "abort/deadline/cleanup/physical retirement"),
    "test_tls": ("TLS: fixture/numeric/host/fallback/partial init/binary pipeline/cancel/deadline/"
                 "close/verification/limits/OOM/lifetime"),
    "test_client": "client: TCP/async/sync/pipeline/binary/push/deadline/cancel/tombstone/grace/close",
    "test_client_init": "managed setup: HELLO3/AUTH/ACL/name/database/RESP2/fallback/READONLY/barrier/deadline/OOM/close/reentry",
    "test_dial": "Dial: host snapshot/async DNS/address fallback/init/deadline/cancel/close/limits/OOM/late resolver lifetime",
}
TESTS = "extlibs/xredis/tests"
HEADER = "single/extlibs/xredis.h"
GUARDS = {f"if defined(XREDIS_FEATURE_XREDIS_{name})" for name in
          ("CLIENT", "DIAL", "TRANSACTION", "WATCH", "TLS", "TLS_AUTH")}
INFERENCE = "tests/fixtures/tls_host_inference.h"
FIXTURES = ("tests/fixtures/tls_server.h", "tests/fixtures/tls_identity_legacy.h",
            "tests/fixtures/x509_legacy_cert.h", f"{TESTS}/support/tls_peer.h", "include/xrt/core.h")
MODULES = ("CORE", "ATOMIC", "NUMBER_FLOAT", "NUMBER_INTEGER", "FUTURE", "NET_TCP_DIAL", "THREAD",
           "TLS_STREAM", "TLS_CLIENT_RESUME", "TLS_RECORD_AES", "TLS_RECORD_CHACHA", "TLS_SCHEDULE_SHA256",
           "TLS_SCHEDULE_SHA384", "TLS_KEY_EXCHANGE_X25519", "TLS_KEY_EXCHANGE_P256", "TLS_KEY_EXCHANGE_P384",
           "TLS_CLIENT_AUTH", "TLS_IDENTITY_RSA", "MEMORY_STATS")
PREAMBLE = "".join(f"#define XRT_MODULE_{name}\n" for name in MODULES) + """\
#include <xrt.h>
#define XREDIS_MODULE_XREDIS_DIAL
#define XREDIS_MODULE_XREDIS_WATCH
#define XREDIS_MODULE_XREDIS_TLS_AUTH
#include <xredis.h>
"""
IMPLEMENTATION = """\
#define XREDIS_IMPLEMENTATION
#include <xredis.h>
#undef XREDIS_IMPLEMENTATION
"""
ENTRY = """\
extern "xredisHostTest" @no_raise func test() as c_int
func main(...) as int
    assert test() == 0
    println("xredis host done")
    return 0
end
"""


def materialize(xrt, ref, out):
    paths = [*FIXTURES, INFERENCE, "tests/test.h", f"{TESTS}/test.h", f"{TESTS}/support/client_peer.h",
             f"{TESTS}/support/client_init_peer.h", f"{TESTS}/support/dial_peer.h",
             f"{TESTS}/support/transaction_peer.h", f"{TESTS}/support/watch_peer.h",
             *(f"{TESTS}/{case}.c" for case in CASES), HEADER]
    blobs = read_blobs(xrt, ref, paths)
    if blobs[HEADER] != (PACKAGE / "vendor/xredis.h").read_bytes():
        raise ValueError("test revision has a different xredis implementation")
    for path, data in blobs.items():
        target = out / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    return {path: hashlib.sha256(data).hexdigest() for path, data in blobs.items()}


def expect_run(command, work, env, case):
    text = run(command, work, env, timeout=150)
    match = re.search(r"^redis local peer backend: (\S+)$", text, re.M)
    prefix = "[PASS]" if case == "test_tls_host" else "[PASS] xredis "
    notices = ["[HOST NOTICES] old=0 new=0"] * 16 if case == "test_tls_host" else []
    if not match or sorted(text.splitlines()) != sorted(
            [match[0], *notices, prefix + CASES[case], "xredis host done"]):
        raise ValueError(f"unexpected {case} output: {text}")
    return {"backend": match[1], "output": text}


def check_inputs(inputs, required, image):
    data = json.loads(inputs.read_bytes())
    if not data["complete"] or data.get("XLANG_PACKAGE_PATH") or data["artifact"]["sha256"] != sha256(image):
        raise ValueError("incomplete, unisolated or stale xl input report")
    files = set()
    for row in data["files"]:
        path = Path(row["path"]).resolve()
        if sha256(path) != row["sha256"]:
            raise ValueError(f"changed build input: {path}")
        files.add(path)
    for path in required:
        if path.resolve() not in files:
            raise ValueError(f"missing build input: {path}")
    return len(data["files"])


def check(xl, xrt, ref, out):
    out.mkdir(parents=True)
    table = lock_inputs(xrt, out)
    ref = ref or table["revision"]
    if not re.fullmatch(r"[0-9a-f]{40}", ref):
        raise ValueError("use a full XRT commit ID")
    tree = git(xrt, "rev-parse", f"{ref}:extlibs/xredis").decode().strip()
    if tree != json.loads(BASELINE.read_bytes())["products"]["xredis"]["tree"]:
        raise ValueError("review changes in upstream xredis and refresh the inventory first")
    source = out / "upstream"
    hashes = materialize(xrt, ref, source)
    client = {name for name, (row,) in table["functions"].items() if GUARDS.intersection(row["guards"])}
    if not client:
        raise ValueError("missing client declarations")
    sdk = xl.parent / "include"
    vendor = (source / HEADER).parent
    env = dict(os.environ, TEMP=str(out), TMP=str(out), TMPDIR=str(out))
    env.pop("XLANG_PACKAGE_PATH", None)
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
             "-I", sdk, "-I", vendor, "-I", source, "-I", source / "include"]
    unit, obj = out / "client.c", out / "client.o"
    write_text(unit, PREAMBLE + IMPLEMENTATION)
    run([*flags, "-c", unit, "-o", obj], out, env)
    symbols = run(["nm", "-g", "--defined-only", obj], out, env)
    exports = set(re.findall(r"^\w+\s+T\s+(xredis(?:Client|Watch)[A-Z]\w+)$", symbols, re.M))
    if delta := exports ^ client:
        raise ValueError(f"client exports differ from inventory: {sorted(delta)}")
    resident = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))
    imports = xrt_imports(obj, out, env)
    if missing := set(imports) - resident:
        raise ValueError(f"client needs unavailable host symbols: {sorted(missing)}")
    cases = {}
    referenced = set()
    for case in CASES:
        work = out / case
        work.mkdir()
        entry, peer, probe = work / "entry.xl", work / "host.c", work / "probe.c"
        include = f'#define main xredisHostTest\n#include "{TESTS}/{case}.c"\n#undef main\n'
        write_text(entry, ENTRY)
        if case == "test_tls_auth":
            # This upstream test includes test_tls.c under its own main macro,
            # then undefines it. Rename only its final entry for the xl driver.
            include = f'#include "{TESTS}/{case}.c"\n'
            original = (source / TESTS / f"{case}.c").read_text(encoding="utf8")
            if original.count("int main(void)") != 1:
                raise ValueError("review TLS auth test entry")
            unit_test = original.replace("int main(void)", "int xredisHostTest(void)")
        else:
            unit_test = include
        write_text(peer, PREAMBLE + IMPLEMENTATION + unit_test)
        # Compile the unmodified tests separately to check actual symbol references.
        write_text(probe, PREAMBLE + include)
        test_obj = work / "probe.o"
        run([*flags, "-c", probe, "-o", test_obj], work, env)
        undefined = run(["nm", "-u", test_obj], work, env)
        calls = set(re.findall(r"\b(xredis(?:Client|Watch)[A-Z]\w+)\s*$", undefined, re.M))
        referenced.update(calls)

        args = [entry, peer, "--inc-path", vendor, "--inc-path", source, "--inc-path", source / "include"]
        if case == "test_tls_auth":
            args.extend(["--inc-path", source / TESTS])
        jit = expect_run([xl, "run", *args], work, env, case)
        image = work / ("standalone.exe" if os.name == "nt" else "standalone")
        inputs = work / "inputs.json"
        run([xl, "build", *args, "--input-report", inputs, "-o", image], work, env, timeout=150)
        required = [source / path for path in hashes if path.endswith(".h") or path.endswith("/" + case + ".c")]
        if case != "test_tls_host":
            required.remove(source / INFERENCE)
        if case == "test_tls_auth":
            required.remove(source / TESTS / "test_tls_auth.c")
            required.append(source / TESTS / "test_tls.c")
        if case in ("test_client", "test_client_init", "test_dial"):
            for path in FIXTURES:
                required.remove(source / path)
        if case in ("test_client", "test_client_init"):
            required.remove(source / TESTS / "support/dial_peer.h")
        if case == "test_client":
            required.remove(source / TESTS / "support/client_init_peer.h")
        if case != "test_watch":
            required.remove(source / TESTS / "support/watch_peer.h")
        if case not in ("test_watch", "test_transaction"):
            required.remove(source / TESTS / "support/transaction_peer.h")
        count = check_inputs(inputs, [entry, peer, sdk / "xrt.h", *required], image)
        dependencies = binary_imports(image, work, env, run)
        if not dependencies or ENGINE_NAMES.intersection(name.lower() for name in dependencies):
            raise ValueError(f"unexpected standalone imports: {dependencies}")
        aot = expect_run([image], work, env, case)
        cases[case] = dict(jit=jit, aot=aot, referenced=sorted(calls), dependencies=dependencies, verifiedInputs=count,
                           imageSha256=sha256(image), inputsSha256=sha256(inputs), peerSha256=sha256(peer),
                           entrySha256=sha256(entry), probeSha256=sha256(probe), testObjectSha256=sha256(test_obj))
    if delta := referenced ^ client:
        raise ValueError(f"client test references differ from the public API: {sorted(delta)}")
    for path, digest in hashes.items():
        if sha256(source / path) != digest:
            raise ValueError(f"changed upstream source: {path}")
    engine = {name: sha256(xl.parent / name) for name in sorted(ENGINE_NAMES) if (xl.parent / name).is_file()}
    report = dict(scope="Upstream TCP and TLS fixture tests only. "
                        "No xlang Client binding or packaged provider is exercised.",
                  revision=ref, productTree=tree, toolSha256=sha256(Path(__file__)), runtimeFiles=engine,
                  inventoryRevision=table["revision"], inventorySha256=sha256(out / "xredis.json"),
                  upstream=hashes, compilerSha256=sha256(xl), sdkSha256=sha256(sdk / "xrt.h"), hostSha256=sha256(HOST),
                  gcc=run(["gcc", "--version"], out, env).splitlines()[0], moduleInputs=MODULES,
                  unitSha256=sha256(unit), objectSha256=sha256(obj), clientExports=sorted(exports),
                  resident=imports, cases=cases)
    write_text(out / "report.json", json.dumps(report, sort_keys=True, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("xl", "xrt", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--ref", help="XRT test commit with the same xredis tree and header as the pinned inventory")
    args = parser.parse_args()
    try:
        check(args.xl.resolve(), args.xrt.resolve(), args.ref, args.out.resolve())
    except (KeyError, ValueError, OSError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, f"xredis client host test failed: {error}\n")


if __name__ == "__main__":
    main()
