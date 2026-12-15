"""Run the original XRT RUDP tests against a restored static or dynamic xrudp package."""

import argparse
import json
import os
from pathlib import Path
import shutil

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xjwt import binary_imports, run, sha256
from check_xrudp import check_installed, lock_inputs
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text


# cookie and cipher_memory install a process-wide allocator before the
# first XRT allocation. Run those two programs independently under GCC.
CASES = {
    "handshake": ("xrudp handshake: bound Noise/cookie/IDs, all-byte tamper, final DATA proof "
                  "and lossy cached retransmission passed"),
    "handshake_fault": ("xrudp handshake faults: no allocation before cookie, every constructor failure, "
                        "retained authenticated progress and balanced lifetimes passed"),
    "cipher": "xrudp cipher: all-bit tamper, no poisoning, independent directions, rotation and limits passed",
    "stun": ("xrudp STUN: independent IPv4/IPv6 vectors, fingerprint, bounded attributes, atomic rejection "
             "and40000 mutations passed"),
    "discovery": ("xrudp discovery: admitted retries, exact source+transaction, nonrenewable deadlines, bounded "
                  "completion and no I/O allocations passed"),
    "punch": ("xrudp punch: six fresh one-way indications, eight bounded targets, admission fairness, cancellation, "
              "route isolation, deadlines and512 varied schedules passed"),
    "receive": "xrudp receive: bounded ring/bitmap, flow/final/overlap errors and 100,000-step reassembly model passed",
    "receive_stop": ("xrudp receive stop: no plaintext/early reuse, frozen credit, real final-size validation "
                     "and 8192-step discard accounting passed"),
    "transmit": "xrudp transmit: selective ACK/retry/FIN, sparse bounded readiness and 100,000-step byte-history model passed",
    "message": "xrudp messages: bounded framing, atomic output, fragmented records, truncation, EOF/reset and fixed allocation passed",
    "ack": "xrudp ACK: independent bitmap oracle, bounded history, canonical vectors and time bounds passed",
    "sent": "xrudp sent: gap/future ACK rejection, atomic events, reserved probes and 50,000-step history model passed",
    "timing": "xrudp timing: big-integer vectors, bounded ACK delay, zero RTT and saturating deadlines passed",
    "congestion": "xrudp congestion: Reno epochs, bounded pacing/probes, exact integer vectors and 20,000-step ledger integration passed",
    "mtu_ledger": "xrudp MTU ledger: 1000 unique retire/late ACK cycles, isolated size-probe loss and bounded game queue trimming passed",
    "wire": "xrudp wire: golden, truncation, overflow, canonical ACK, bounded corpus passed",
    "replay": "xrudp replay: oracle, word boundaries, maximum sequence passed",
    "datagram": ("xrudp datagram weighted wire service 4:1: 15968:4032 packets\n"
                 "xrudp datagrams: expiry, stale suppression, replacement tickets, bounded queues, "
                 "100000-step model and fixed allocation passed"),
}

ENTRY = """import "xrudp" as rudp
extern "xrudpTestRun" @no_raise func perform() as c_int
func main(...) as int
    assert rudp.Datagrams.configInit().Channels == 16
    return int(perform())
end
"""

PROBE = """#define XRT_MODULE_MEMORY_DEBUG
#define TEST_MESSAGE_MEMORY
#include "xlang_xrudp.h"
#define main xrudpTestRun
#include "extlibs/xrudp/tests/test_@CASE@.c"
#undef main
"""


def check(xl, xrt, out):
    package = xl.parent / "extlibs/xrudp"
    check_installed(package)
    providers = artifacts(package)
    out.mkdir(parents=True)
    table = lock_inputs(xrt, out)
    directory = "extlibs/xrudp/tests"
    fixtures = {name: f"{directory}/fixtures/{name}_vectors.h" for name in ("timing", "congestion")}
    fixtures["handshake"] = f"{directory}/fixtures/handshake_vector.h"
    files = ["include/xrt/crypto.h", "include/xrt/memory_debug.h", "include/xrt/crc32.h", *fixtures.values(), *(f"{directory}/test_{name}.c" for name in CASES)]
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
            if case in ("datagram", "mtu_ledger", "message", "stun", "discovery", "punch", "cipher", "handshake", "handshake_fault"):
                args.extend(["--inc-path", source / "include"])
            jit = run([xl, "run", *args], folder, env, expected, timeout=240)
            image = folder / ("consumer.exe" if os.name == "nt" else "consumer")
            inputs = folder / "inputs.json"
            run([xl, "build", *args, "--input-report", inputs, "-o", image], folder, env, timeout=240)
            report = json.loads(inputs.read_bytes())
            paths = {Path(r["path"]).resolve(): r["sha256"] for r in report["files"]}
            required = [entry, peer, providers[mode], package / "vendor/xrudp.h",
                        source / f"{directory}/test_{case}.c"]
            if case in ("cipher", "handshake", "handshake_fault"):
                required.append(source / "include/xrt/crypto.h")
            if case == "stun":
                required.append(source / "include/xrt/crc32.h")
            if case in ("datagram", "mtu_ledger", "message", "discovery", "punch", "handshake_fault"):
                required.append(source / "include/xrt/memory_debug.h")
            if case in fixtures:
                required.append(source / fixtures[case])
            if (not report["complete"] or report.get("XLANG_PACKAGE_PATH")
                    or report["artifact"]["sha256"] != sha256(image)
                    or any(paths.get(path) != sha256(path) for path in required)):
                raise ValueError(f"unverified xrudp host inputs for {case} {mode}")
            imports = binary_imports(image, folder, env, run)
            loaded = {name.lower() for name in imports}
            dynamic = providers["dynamic"]
            if ENGINE_NAMES.intersection(loaded) or (dynamic.name.lower() in loaded) != (mode == "dynamic"):
                raise ValueError(f"unexpected xrudp standalone imports {imports}")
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
        raise ValueError("upstream RUDP test inputs changed")
    result = dict(revision=table["revision"], compilerSha256=sha256(xl), upstream=original,
                  harnessSha256=sha256(Path(__file__)), cases=results)
    write_text(out / "report.json", json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("xl", "xrt", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    check(args.xl.resolve(strict=True), args.xrt.resolve(strict=True), args.out.resolve())
