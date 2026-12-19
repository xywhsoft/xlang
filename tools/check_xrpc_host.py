"""Run the original XRT RPC tests against a restored static or dynamic xrpc package."""

import argparse
import json
import os
from pathlib import Path
import shutil

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xjwt import binary_imports, run, sha256
from check_xrpc import check_installed, lock_inputs
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text


DUPLEX_FILES = ("extlibs/xrpc/examples/duplex/app_dispatch.h", "extlibs/xrpc/include/xrpc/duplex.h",
                "include/xrt/thread.h", "include/xrt/json.h")
CASES = {
    "methods": ("[PASS] xrpc methods: immutable-copy/all-Unicode-scalars/escape/collision/4096-unsorted/"
                "dispatch/local-abort/limits/zero-heap/OOM/concurrent-lifetime"),
    "duplex": ("[PASS] xrpc duplex: APP reply tokens, wire/backpressure, exact IDs, typed stops, OOM, "
               "producers, lifetime and deadlines"),
    "call": ("[PASS] xrpc call: typed-Future/delivery/cancel-deadline/retained-payload/cause/"
             "observer-drop/reentry/nonblocking-cancel-tail/4096-OOM-prefixes/preallocated-completion"),
    "dispatch": ("[PASS] xrpc dispatch: full-validation/batches/notifications/exact-id/stack-lifetime/"
                 "reentry/sticky-failure/limits/10000-properties/zero-heap/OOM"),
    "dispatch_errors": ("".join(f"[DISPATCH NOTICES] old=0 fresh={n} expected={n}\n"
                                for n in [0] * 8 + [1, 1, 2, 1, 1, 1, 2, 1]) +
                        "[PASS]16 dispatch success/batch/notification/nesting/diagnostic ownership cases"),
    "encode": "[PASS] xrpc encode: requests/notifications/responses/batch/escaping/exact-id/limits/atomicity/zero-heap/OOM",
    "decode": "[PASS] xrpc decode: roles/batch/notification/exact-id/error/duplicate/limits/zero-heap/OOM",
    "response": ("[PASS] xrpc response: complete-envelope/owned-copy/rebased-views/raw-IDs/"
                 "10000-properties/limits/atomic-output/OOM/concurrent-refs"),
    "receive": ("[PASS] xrpc receive: full-document-before-removal/10000-batches/results-errors/repeated-unknown/"
                "owned-lifetime/key-capacity-OOM/atomic-pending/aliases"),
    "id": ("[PASS] xrpc ID keys: exact-decimal/huge-exponents/signed-zero/type-domains/all-Unicode/"
           "rational-properties/limits/atomicity/zero-heap/OOM"),
    "pending": ("[PASS] xrpc pending: exact-ID/response-cancel-expiry/single-removal/ABA/bounded-AVL/"
                "deadline-heap/100k-model/atomicity/zero-heap/OOM"),
}

ENTRY = """import "xrpc" as rpc
extern "xrpcTestRun" @no_raise func perform() as c_int
func main(...) as int
    assert rpc.Id.keySize("0") > 0
    return int(perform())
end
"""

PROBE = """#define XRT_MODULE_MEMORY_STATS
#define XRT_MODULE_THREAD
#define XRT_MODULE_EVENT
#include "xlang_xrpc.h"
#ifndef XRT_FEATURE_THREAD
#error "the RPC response reader test needs real thread support"
#endif
#define main xrpcTestRun
#include "extlibs/xrpc/tests/test_@CASE@.c"
#undef main
"""


def check(xl, xrt, out):
    package = xl.parent / "extlibs/xrpc"
    check_installed(package)
    providers = artifacts(package)
    out.mkdir(parents=True)
    table = lock_inputs(xrt, out)
    directory = "extlibs/xrpc/tests"
    files = [*DUPLEX_FILES, "tests/test.h", f"{directory}/test.h", *(f"{directory}/test_{name}.c" for name in CASES)]
    source = out / "upstream"
    for path, data in read_blobs(xrt, table["revision"], files).items():
        target = source / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    original = {name: sha256(source / name) for name in files}
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    results = {}
    for case, expected in CASES.items():
        for mode in ("static", "dynamic"):
            folder = out / case / mode
            folder.mkdir(parents=True)
            entry, peer = folder / "consumer.xl", folder / "probe.c"
            write_text(entry, ENTRY)
            write_text(peer, PROBE.replace("@CASE@", case))
            args = [entry, peer, "--inc-path", package / "include", "--inc-path", package / "vendor",
                    "--inc-path", source, "--native-linkage", mode]
            if case == "duplex":
                args.extend(["--inc-path", source / "include", "--inc-path", source / "extlibs/xrpc/include"])
            jit = run([xl, "run", *args], folder, env, expected, timeout=240)
            image = folder / ("consumer.exe" if os.name == "nt" else "consumer")
            inputs = folder / "inputs.json"
            run([xl, "build", *args, "--input-report", inputs, "-o", image], folder, env, timeout=240)
            report = json.loads(inputs.read_bytes())
            paths = {Path(r["path"]).resolve(): r["sha256"] for r in report["files"]}
            required = [entry, peer, providers[mode], package / "vendor/xrpc.h",
                        source / f"{directory}/test_{case}.c", source / "tests/test.h", source / directory / "test.h"]
            if case == "duplex":
                required.extend(source / path for path in DUPLEX_FILES)
            if (not report["complete"] or report.get("XLANG_PACKAGE_PATH")
                    or report["artifact"]["sha256"] != sha256(image)
                    or any(paths.get(path) != sha256(path) for path in required)):
                raise ValueError(f"unverified xrpc host inputs for {case} {mode}")
            imports = binary_imports(image, folder, env, run)
            loaded = {name.lower() for name in imports}
            dynamic = providers["dynamic"]
            if ENGINE_NAMES.intersection(loaded) or (dynamic.name.lower() in loaded) != (mode == "dynamic"):
                raise ValueError(f"unexpected xrpc standalone imports {imports}")
            active = dict(env)
            if mode == "dynamic":
                shutil.copy2(dynamic, folder)
                if os.name != "nt":
                    active["LD_LIBRARY_PATH"] = str(folder)
            aot = run([image], folder, active, expected, timeout=240)
            results[f"{case}-{mode}"] = dict(jit=jit, aot=aot, imports=imports, inputsSha256=sha256(inputs),
                                              imageSha256=sha256(image), providerSha256=sha256(providers[mode]),
                                              probeSha256=sha256(peer), entrySha256=sha256(entry))
            print(case, mode, "passed", flush=True)
    if any(sha256(source / name) != original[name] for name in files):
        raise ValueError("upstream RPC test inputs changed")
    result = dict(revision=table["revision"], compilerSha256=sha256(xl), upstream=original,
                  harnessSha256=sha256(Path(__file__)), cases=results)
    write_text(out / "report.json", json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("xl", "xrt", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    check(args.xl.resolve(strict=True), args.xrt.resolve(strict=True), args.out.resolve())
