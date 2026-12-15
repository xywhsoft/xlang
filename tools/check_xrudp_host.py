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
    "endpoint": ("xrudp native endpoint: backend=5 family=4 case=0 passed\n"
                 "xrudp native endpoint: backend=5 family=6 case=0 passed\n"
                 "xrudp native endpoint: backend=5 family=4 case=1 passed\n"
                 "xrudp native endpoint: backend=5 family=4 case=2 passed\n"
                 "xrudp native endpoint: backend=5 family=4 case=3 passed\n"
                 "xrudp native endpoint: backend=5 family=4 case=4 passed"),
    "endpoint_future": "xrudp async: family=4 native=0 lifecycle/bytes/messages/timeout/cancel/quota/abort-order/Engine-safe results passed",
    "endpoint_checks": ("PASS authenticated checks family=4 dialer=0 mode=0 APDM, return path, encrypted data and close\n"
                        "PASS authenticated checks family=4 dialer=1 mode=0 APDM, return path, encrypted data and close\n"
                        "PASS authenticated checks family=6 dialer=0 mode=0 APDM, return path, encrypted data and close\n"
                        "PASS authenticated checks family=6 dialer=1 mode=0 APDM, return path, encrypted data and close\n"
                        "PASS authenticated checks family=4 dialer=0 mode=1 APDM, return path, encrypted data and close\n"
                        "PASS authenticated checks family=4 dialer=0 mode=2 APDM, return path, encrypted data and close\n"
                        "PASS authenticated checks family=4 dialer=0 mode=3 APDM, return path, encrypted data and close\n"
                        "PASS authenticated checks family=4 dialer=0 mode=4 APDM, return path, encrypted data and close\n"
                        "PASS authenticated checks family=4 dialer=0 mode=5 APDM, return path, encrypted data and close"),
    "endpoint_stream": ("xrudp native byte stream: backend=5 family=4 mode=0 batch=0 passed\n"
                        "xrudp native byte stream: backend=5 family=6 mode=0 batch=0 passed\n"
                        "xrudp native byte stream: backend=5 family=4 mode=1 batch=0 passed\n"
                        "xrudp native byte stream: backend=5 family=4 mode=2 batch=0 passed\n"
                        "xrudp native byte stream: backend=5 family=4 mode=0 batch=1 passed\n"
                        "xrudp native byte stream: backend=5 family=6 mode=0 batch=1 passed"),
    "endpoint_multi": ("xrudp native multistream: backend=5 family=4 mode=0 passed\n"
                       "xrudp native multistream: backend=5 family=6 mode=0 passed\n"
                       "xrudp native multistream: backend=5 family=4 mode=1 passed\n"
                       "xrudp native multistream: backend=5 family=4 mode=2 passed\n"
                       "xrudp native multistream: backend=5 family=4 mode=3 passed\n"
                       "xrudp native multistream: backend=5 family=4 mode=4 passed\n"
                       "xrudp native multistream: backend=5 family=4 mode=5 passed"),
    "endpoint_discovery": ("xrudp discovery native: backend=5 family=4 mode=0 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=4 mode=0 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=6 mode=0 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=4 mode=1 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=4 mode=2 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=4 mode=3 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=4 mode=4 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=4 mode=5 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=4 mode=6 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=4 mode=7 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=4 mode=10 same socket/port and bounded callbacks passed\n"
                           "xrudp discovery native: backend=5 family=6 mode=11 same socket/port and bounded callbacks passed"),
    "endpoint_punch": ("xrudp punch native: backend=5 family=4 mode=1 bounded callbacks and NAT filtering passed\n"
                       "xrudp punch native: backend=5 family=4 mode=0 bounded callbacks and NAT filtering passed\n"
                       "xrudp punch native: backend=5 family=4 mode=1 bounded callbacks and NAT filtering passed\n"
                       "xrudp punch native: backend=5 family=4 mode=2 bounded callbacks and NAT filtering passed\n"
                       "xrudp punch native: backend=5 family=4 mode=3 bounded callbacks and NAT filtering passed\n"
                       "xrudp punch native: backend=5 family=4 mode=4 bounded callbacks and NAT filtering passed\n"
                       "xrudp punch native: backend=5 family=4 mode=5 bounded callbacks and NAT filtering passed\n"
                       "xrudp punch native: backend=5 family=4 mode=6 bounded callbacks and NAT filtering passed\n"
                       "xrudp punch native: backend=5 family=4 mode=7 bounded callbacks and NAT filtering passed\n"
                       "xrudp punch native: backend=5 family=6 mode=1 bounded callbacks and NAT filtering passed"),
    "endpoint_path": ("xrudp native path: backend=5 family=4 mode=0 real NAT port rebind passed\n"
                      "xrudp native path: backend=5 family=4 mode=0 real NAT port rebind passed\n"
                      "xrudp native path: backend=5 family=6 mode=0 real NAT port rebind passed\n"
                      "xrudp native path: backend=5 family=4 mode=1 real NAT port rebind passed\n"
                      "xrudp native path: backend=5 family=4 mode=2 real NAT port rebind passed\n"
                      "xrudp native path: backend=5 family=4 mode=3 real NAT port rebind passed\n"
                      "xrudp native path: backend=5 family=4 mode=4 real NAT port rebind passed\n"
                      "xrudp native path: backend=5 family=6 mode=4 real NAT port rebind passed"),
    "endpoint_fault": "xrudp native endpoint faults: 60 constructor/dial/close schedules, allocation-free cancellation and balanced object lifetimes passed",
    "endpoint_future_fault": "xrudp native endpoint faults: 60 constructor/dial/close schedules, allocation-free cancellation and balanced object lifetimes passed",
    "endpoint_quota": "xrudp endpoint quota: family=4 backend=5 64 retained-handle cycles, 192 closes, recovery and joined Engine passed",
    "endpoint_datagrams": ("xrudp native multistream: backend=5 family=4 mode=0 passed\n"
                           "xrudp native multistream: backend=5 family=4 mode=0 passed\n"
                           "xrudp native multistream: backend=5 family=6 mode=0 passed\n"
                           "xrudp native multistream: backend=5 family=4 mode=1 passed\n"
                           "xrudp native multistream: backend=5 family=4 mode=2 passed\n"
                           "xrudp native multistream: backend=5 family=4 mode=3 passed\n"
                           "xrudp native multistream: backend=5 family=4 mode=4 passed\n"
                           "xrudp native multistream: backend=5 family=4 mode=5 passed\n"
                           "xrudp native multistream: all endpoint/stream/closed-handle lifetimes returned to baseline"),
    "endpoint_messages": ("xrudp native multistream: backend=5 family=4 mode=0 passed\n"
                          "xrudp native multistream: backend=5 family=4 mode=0 passed\n"
                          "xrudp native multistream: backend=5 family=6 mode=0 passed\n"
                          "xrudp native multistream: backend=5 family=4 mode=1 passed\n"
                          "xrudp native multistream: backend=5 family=4 mode=2 passed\n"
                          "xrudp native multistream: backend=5 family=4 mode=3 passed\n"
                          "xrudp native multistream: backend=5 family=4 mode=4 passed\n"
                          "xrudp native multistream: backend=5 family=4 mode=5 passed\n"
                          "xrudp native multistream: all endpoint/stream/closed-handle lifetimes returned to baseline"),
    "session": ("xrudp session seed=2268380183 capacity=512 datagram=1200 ticks=16487 lost=475 PTO=54 keys=98\n"
                "xrudp session seed=324512207 capacity=1024 datagram=512 ticks=14250 lost=437 PTO=35 keys=90\n"
                "xrudp session seed=3866178921 capacity=4096 datagram=1200 ticks=3918 lost=137 PTO=14 keys=28\n"
                "xrudp session seed=2435528849 capacity=65536 datagram=1200 ticks=2484 lost=57 PTO=12 keys=14\n"
                "xrudp default session: full packet admission, bounded duplex recovery, finite deadlines and UDP backpressure passed"),
    "session_datagrams": "xrudp game session: real packet admission, shared ledger/cwnd, no payload retry, atomic receive/policy drops and fixed budgets passed",
    "session_fault": ("xrudp session seed=2268380183 capacity=512 datagram=1200 ticks=16487 lost=475 PTO=54 keys=98\n"
                      "xrudp session seed=324512207 capacity=1024 datagram=512 ticks=14250 lost=437 PTO=35 keys=90\n"
                      "xrudp session seed=3866178921 capacity=4096 datagram=1200 ticks=3918 lost=137 PTO=14 keys=28\n"
                      "xrudp session seed=2435528849 capacity=65536 datagram=1200 ticks=2484 lost=57 PTO=12 keys=14\n"
                      "xrudp default session: full packet admission, bounded duplex recovery, finite deadlines and UDP backpressure passed"),
    "session_message_validation": "xrudp messages: authenticated head validation is atomic across ACK/data/grants; reset wins and 16 allocation positions balance",
    "session_mtu": ("MTU growth ceiling=1200 limit=512 side=0 effective=512 sent=4 ack=1 fail=3 attempts=0 drop=3 next=63471000\n"
                    "MTU growth ceiling=1200 limit=512 side=1 effective=512 sent=4 ack=1 fail=3 attempts=0 drop=3 next=63471000\n"
                    "MTU growth ceiling=1200 limit=768 side=0 effective=768 sent=5 ack=2 fail=3 attempts=0 drop=3 next=64466000\n"
                    "MTU growth ceiling=1200 limit=768 side=1 effective=768 sent=5 ack=2 fail=3 attempts=0 drop=3 next=64466000\n"
                    "MTU growth ceiling=1200 limit=1024 side=0 effective=1024 sent=6 ack=3 fail=3 attempts=0 drop=3 next=65468000\n"
                    "MTU growth ceiling=1200 limit=1024 side=1 effective=1024 sent=6 ack=3 fail=3 attempts=0 drop=3 next=65468000\n"
                    "MTU growth ceiling=1200 limit=1200 side=0 effective=1200 sent=4 ack=4 fail=0 attempts=0 drop=0 next=18446744073709551615\n"
                    "MTU growth ceiling=1200 limit=1200 side=1 effective=1200 sent=4 ack=4 fail=0 attempts=0 drop=0 next=18446744073709551615\n"
                    "MTU growth ceiling=700 limit=700 side=0 effective=700 sent=2 ack=2 fail=0 attempts=0 drop=0 next=18446744073709551615\n"
                    "MTU growth ceiling=700 limit=700 side=1 effective=700 sent=2 ack=2 fail=0 attempts=0 drop=0 next=18446744073709551615\n"
                    "xrudp MTU shrink: slots=32 fallback=9000000 us, reliable bytes/messages complete while reverse small traffic stays live\n"
                    "xrudp MTU shrink: slots=1 fallback=9000000 us, reliable bytes/messages complete while reverse small traffic stays live\n"
                    "xrudp sparse ACK: 32 authenticated gaps fit safe512 budget without acknowledging undelivered nonces or flight growth\n"
                    "xrudp session MTU: padded ACK proof, failed growth, base failure, backpressure, size black hole and zero I/O allocations passed"),
    "session_path": ("xrudp path return: fresh A-B-A in64ms, old nonce/token and stale passive proof cannot bounce the active path\n"
                     "xrudp paths: address quarantine, fresh-byte amplification, fixed deadlines, real migration and conservative recovery passed"),
    "session_shutdown": ("xrudp shutdown impairment: seed=108096113 packets=32 elapsed_ms=1289 dropped=30 pressure=3\n"
                         "xrudp shutdown impairment: seed=5712311 packets=1 elapsed_ms=4577 dropped=15 pressure=1\n"
                         "xrudp shutdown: atomic declarations, two-sided drain, bounded linger, encoded ACK proof and impaired message/byte drain passed"),
    "session_stop": "xrudp stop session: atomic peer requests, independent halves, frozen credit, staged-message discard, bounded retries and final-before-retire passed",
    "session_messages": ("xrudp staged messages seed=1935937683 stall=0: tick=23329 connection=16 stream=16 max-record=512 drop=836 duplicate=505 pressure=196 deferred=0\n"
                         "xrudp staged messages seed=1820464603 stall=1: tick=24856 connection=64 stream=16 max-record=512 drop=685 duplicate=391 pressure=138 deferred=0\n"
                         "xrudp staged messages: three impaired bidirectional streams exceed shared credit without deadlock or partial delivery; fixed memory balanced"),
    "session_congestion": ("xrudp loss evidence: exact threshold, late ACKs, pending holes, local/MTU/no-RTT barriers, overflow and 7000 ring retirements passed\n"
                           "recovery period 0: window=2400 minimum=2400 pto=50000 lost=4 packets=7 proven=1\n"
                           "recovery period 1: window=6000 minimum=2400 pto=50000 lost=3 packets=5 proven=0\n"
                           "recovery period 2: window=6000 minimum=2400 pto=55000 lost=5 packets=6 proven=0\n"
                           "recovery period 3: window=3000 minimum=2400 pto=46248 lost=3 packets=7 proven=0\n"
                           "recovery period 4: window=12000 minimum=2400 pto=50000 lost=0 packets=2 proven=0\n"
                           "recovery period 5: window=12000 minimum=2400 pto=55000 lost=0 packets=7 proven=0\n"
                           "xrudp session seed=2268380183 capacity=512 datagram=1200 ticks=16487 lost=475 PTO=54 keys=98\n"
                           "xrudp session seed=324512207 capacity=1024 datagram=512 ticks=14250 lost=437 PTO=35 keys=90\n"
                           "xrudp session seed=3866178921 capacity=4096 datagram=1200 ticks=3918 lost=137 PTO=14 keys=28\n"
                           "xrudp session seed=2435528849 capacity=65536 datagram=1200 ticks=2484 lost=57 PTO=12 keys=14\n"
                           "xrudp default session: full packet admission, bounded duplex recovery, finite deadlines and UDP backpressure passed\n"
                           "xrudp session persistent congestion passed"),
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
    files = ["include/xrt/atomic.h", "include/xrt/thread.h", "include/xrt/time.h", "include/xrt/crypto.h", "include/xrt/memory_debug.h", "include/xrt/crc32.h", *fixtures.values(), *(f"{directory}/test_{name}.c" for name in CASES)]
    files.extend([f"{directory}/test_message_transport.c", "extlibs/xrudp/src/internal/xrudp_loss.h",
                  "extlibs/xrudp/include/xrudp/sent.h"])
    source = out / "upstream"
    for path, data in read_blobs(xrt, table["revision"], files).items():
        target = source / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    original = {name: sha256(source / name) for name in files}
    # Several session tests define and then undefine main while including
    # their common fixture. An outer -Dmain would not reach their own entry.
    # Keep the locked originals and rename just that definition in a sibling.
    adapted = {}
    for case in CASES:
        test = source / f"{directory}/test_{case}.c"
        data = test.read_bytes()
        if b"#undef main" in data:
            if not case.startswith("session_") or data.count(b"int main(void)") != 1:
                raise ValueError(f"review upstream entry for {case}")
            sibling = test.with_name(f"entry_{case}.c")
            sibling.write_bytes(data.replace(b"int main(void)", b"int xrudpTestRun(void)"))
            adapted[case] = sha256(sibling)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    results = {}
    for case, expected in CASES.items():
        for mode in ("static", "dynamic"):
            folder = out / case / mode
            folder.mkdir(parents=True)
            entry, peer = folder / "consumer.xl", folder / "probe.c"
            write_text(entry, ENTRY)
            probe = PROBE.replace("@CASE@", case)
            if case in ("endpoint_future", "endpoint_quota"):
                probe = probe.replace("main xrudpTestRun", "main xrudpTestEntry")
                probe += 'int xrudpTestRun(void) { char name[] = "xrudp"; char* args[] = {name, NULL}; return xrudpTestEntry(1, args); }\n'
            if case in adapted:
                probe = probe.replace("#define main xrudpTestRun\n", "").replace(f"test_{case}.c", f"entry_{case}.c")
            write_text(peer, probe)
            args = [entry, peer, "--inc-path", package / "include", "--inc-path", package / "vendor",
                    "--inc-path", source, "--native-linkage", mode]
            if case.startswith(("session", "endpoint")) or case in ("datagram", "mtu_ledger", "message", "stun", "discovery", "punch", "cipher", "handshake", "handshake_fault"):
                args.extend(["--inc-path", source / "include"])
            if case == "session_congestion":
                args.extend(["--inc-path", source / "extlibs/xrudp/include"])
            jit = run([xl, "run", *args], folder, env, expected, timeout=240)
            image = folder / ("consumer.exe" if os.name == "nt" else "consumer")
            inputs = folder / "inputs.json"
            run([xl, "build", *args, "--input-report", inputs, "-o", image], folder, env, timeout=240)
            report = json.loads(inputs.read_bytes())
            paths = {Path(r["path"]).resolve(): r["sha256"] for r in report["files"]}
            required = [entry, peer, providers[mode], package / "vendor/xrudp.h",
                        source / f"{directory}/test_{case}.c"]
            if case in adapted:
                required[-1] = source / f"{directory}/entry_{case}.c"
                if sha256(required[-1]) != adapted[case]:
                    raise ValueError(f"modified host fixture for {case}")
            if case.startswith("endpoint"):
                required.extend([source / "include/xrt/thread.h", source / "include/xrt/time.h"])
                if case != "endpoint_future":
                    required.append(source / "include/xrt/atomic.h")
                if case not in ("endpoint_future", "endpoint_fault", "endpoint_future_fault"):
                    required.append(source / "include/xrt/crypto.h")
                if case not in ("endpoint", "endpoint_checks", "endpoint_stream", "endpoint_multi", "endpoint_quota"):
                    required.append(source / "include/xrt/memory_debug.h")
                if case in ("endpoint_datagrams", "endpoint_messages"):
                    required.append(source / f"{directory}/test_endpoint_multi.c")
                if case == "endpoint_future_fault":
                    required.append(source / f"{directory}/test_endpoint_fault.c")
            if case == "session_messages":
                required.extend([source / f"{directory}/test_message_transport.c", source / "include/xrt/memory_debug.h"])
            elif case.startswith("session"):
                required.append(source / "include/xrt/crypto.h")
                if case != "session":
                    required.append(source / f"{directory}/test_session.c")
                    if case == "session_congestion":
                        required.extend([source / "extlibs/xrudp/src/internal/xrudp_loss.h",
                                         source / "extlibs/xrudp/include/xrudp/sent.h"])
                    else:
                        required.append(source / "include/xrt/memory_debug.h")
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
    result = dict(revision=table["revision"], compilerSha256=sha256(xl), upstream=original, adapted=adapted,
                  harnessSha256=sha256(Path(__file__)), cases=results)
    write_text(out / "report.json", json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("xl", "xrt", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    check(args.xl.resolve(strict=True), args.xrt.resolve(strict=True), args.out.resolve())
