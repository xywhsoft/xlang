"""Run the original XRT SSH wire and packet tests against a restored static or dynamic xssh package."""

import argparse
import json
import os
from pathlib import Path
import shutil

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xjwt import binary_imports, run, sha256
from check_xssh import check_installed, lock_inputs
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text


CASES = {name: f"xssh upstream {name} checks passed" for name in (
    "wire", "packet", "packet_random", "packet_aes_gcm", "packet_codec", "packet_codec_random",
    "channel_window", "channel_state", "reply_queue", "channel_core", "channel_message", "connection_message", "channel_io", "channel_pty",
    "channel_request", "channels", "transport_message", "kexinit", "kexinit_random", "transport_state", "transport_rekey", "transport_core",
    "hostkey", "hostkey_ed25519", "key_text", "fingerprint", "known_host", "known_host_hash", "known_host_db",
    "kex_ecdh", "kex_sha256", "kex_curve25519", "kex_curve25519_random", "kex_session", "kex_session_random", "kex_exchange", "kex_exchange_random", "auth_message", "auth_keyboard", "auth_guard",
    "auth_password", "auth_publickey", "auth_hostbased", "auth_session", "forward_message", "connection_session",
    "session_core", "session_core_random", "transport_tcp", "transport_tcp_random",
    "session_tcp", "session_tcp_random", "session_reader", "private_key", "private_key_pem", "private_key_ed25519",
    "client_core", "client_core_runtime", "client_auth_ed25519", "session_stream", "client",
    "client_session", "client_forward", "client_pty", "client_future", "client_dial")}

# The upstream fixture prints its native x64 layout and default capacity.
CASES["channel_io"] = "channel-io=480 default-limit=2097152\n" + CASES["channel_io"]

CASES["session_core"] = "ssh connection-level session core tests passed\n" + CASES["session_core"]
CASES["session_core_random"] = "ssh random session core tests passed\n" + CASES["session_core_random"]
CASES["auth_session"] = "auth-session=328 messages=7 bytes=157\n" + CASES["auth_session"]
CASES["kex_session"] = "kex-session=528 transcript=580 session-id=32\n" + CASES["kex_session"]
CASES["kex_session_random"] = "ssh KEX session secure ephemeral key enabled\n" + CASES["kex_session_random"]
CASES["kex_exchange"] = "ssh dynamic KEX exchange tests passed\n" + CASES["kex_exchange"]
CASES["kex_exchange_random"] = "ssh KEX exchange secure ephemeral adapter enabled\n" + CASES["kex_exchange_random"]


def fixture(case):
    section = "connection" if case.startswith(("channel_", "connection_")) or case in ("reply_queue", "channels", "forward_message") else case.split("_", 1)[0]
    if case in ("key_text", "fingerprint") or case.startswith(("known_host", "private_key")):
        section = "key"
    if case == "client" or case.startswith("client_"):
        section = "session"
    if case.startswith(("kexinit", "hostkey")):
        section = "kex"
    return f"extlibs/xssh/tests/{section}/test_ssh_{case}.c"

ENTRY = """import "xssh" as ssh
extern "xsshTestRun" @no_raise func perform() as c_int
func main(...) as int
    assert ssh.NameList.valid("a,b")
    assert perform() == 0
    println("xssh upstream @CASE@ checks passed")
    return 0
end
"""

PROBE = """#include "xlang_xssh.h"
#define main xsshTestRun
#include "@FIXTURE@"
#undef main
"""


# The upstream fixture calls the native API. Check the language adapter as
# well, with an empty error slot and with a pre-existing caller diagnostic.
VERIFY_PROBE = """#include "xlang_xssh_hostkey.h"
#define main xsshOriginalVerify
#include "@FIXTURE@"
#undef main

int xsshTestRun(void)
{
    unsigned char rawKey[XSSH_ED25519_PUBLIC_SIZE] = {0};
    unsigned char rawSignature[XSSH_ED25519_SIGNATURE_SIZE] = {0};
    unsigned char key[96], signature[112];
    xsshwriter left = {key, sizeof(key), 0}, right = {signature, sizeof(signature), 0};
    if (xrtSshEd25519PublicKeyWrite(&left, (xbytesview){rawKey, sizeof(rawKey)}) != XSSH_OK ||
        xrtSshEd25519SignatureWrite(&right, (xbytesview){rawSignature, sizeof(rawSignature)}) != XSSH_OK)
        return 1;
    xbytesview a = {key, left.Size}, b = {signature, right.Size}, message = {NULL, 0};
    if (xrtGetError() || xl6SshEd25519HostKeyVerify(a, b, message) != XSSH_ERROR_AUTHENTICATION ||
        xrtGetError()) return 2;
    xrtSetErrorKind(XERR_STATE);
    const xerror* prior = xrtGetError();
    if (!prior || xl6SshEd25519HostKeyVerify(a, b, message) != XSSH_ERROR_AUTHENTICATION ||
        xrtGetError() != prior || xrtErrorKind(prior) != XERR_STATE) return 3;
    xrtClearError();
    return xsshOriginalVerify();
}
"""


PEM_PROBE = """#include "xlang_xssh_identity.h"
#define main xsshOriginalPem
#include "@FIXTURE@"
#undef main

int xsshTestRun(void)
{
    size_t size = 1;
    unsigned char output[64];
    XL6SshPrivateKeyView fields;
    if (xrtGetError() || xl6SshPrivateKeyPemReadSize("bad", 3, &size) != XSSH_ERROR_PROTOCOL ||
        size != 0 || xrtGetError()) return 1;
    xrtSetErrorKind(XERR_STATE);
    const xerror* prior = xrtGetError();
    if (!prior || xl6SshPrivateKeyPemRead("bad", 3, output, sizeof(output), &fields) != XSSH_ERROR_PROTOCOL ||
        fields.KeyCount != 0 || xrtGetError() != prior || xrtErrorKind(prior) != XERR_STATE) return 2;
    xrtClearError();
    memset(output, 'A', sizeof(output));
    if (xl6SshPrivateKeyPemRead(output, sizeof(output), output, sizeof(output), &fields) != XSSH_ERROR_ARGUMENT ||
        output[0] != 'A') return 3;
    return xsshOriginalPem();
}
"""


def check(xl, xrt, out):
    package = xl.parent / "extlibs/xssh"
    check_installed(package)
    providers = artifacts(package)
    out.mkdir(parents=True)
    table = lock_inputs(xrt, out)
    directory = "extlibs/xssh/tests"
    files = ["tests/test.h", f"{directory}/test.h", *(fixture(name) for name in CASES)]
    if "transport_tcp" in CASES:
        files.append("include/xrt/detail/wait.h")
    if any(name.startswith("private_key") for name in CASES):
        files.append(f"{directory}/key/private_key_fixture.h")
    source = out / "upstream"
    # Connect may publish Open before returning to the initiating thread.
    # Use the synchronized upstream fixture only. Keep the package, headers
    # and all other inputs on the original delivery revision.
    fixtures = {}
    if "session_stream" in CASES:
        fixtures[fixture("session_stream")] = "9bae69fc3df8a8444f0fde063612653aa6248c5d"
    inputs = read_blobs(xrt, table["revision"], [name for name in files if name not in fixtures])
    for name, revision in fixtures.items():
        inputs.update(read_blobs(xrt, revision, [name]))
    for path, data in inputs.items():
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
            write_text(entry, ENTRY.replace("@CASE@", case))
            template = {"hostkey_ed25519": VERIFY_PROBE, "private_key_pem": PEM_PROBE}.get(case, PROBE)
            probe = template.replace("@FIXTURE@", fixture(case))
            write_text(peer, probe)
            args = [entry, peer, "--inc-path", package / "include", "--inc-path", package / "vendor",
                    "--inc-path", source, "--native-linkage", mode]
            if case == "transport_tcp":
                args.extend(["--inc-path", source / "include"])
            jit = run([xl, "run", *args], folder, env, expected, timeout=240)
            image = folder / ("consumer.exe" if os.name == "nt" else "consumer")
            inputs = folder / "inputs.json"
            run([xl, "build", *args, "--input-report", inputs, "-o", image], folder, env, timeout=240)
            report = json.loads(inputs.read_bytes())
            paths = {Path(r["path"]).resolve(): r["sha256"] for r in report["files"]}
            required = [entry, peer, providers[mode], package / "vendor/xssh.h", package / "include/xlang_xssh.h",
                        source / fixture(case)]
            # These fixtures declare their own assertions and include xssh.h directly.
            if case not in ("session_tcp", "session_tcp_random", "session_stream"):
                required.extend((source / "tests/test.h", source / f"{directory}/test.h"))
            if case == "transport_tcp":
                required.append(source / "include/xrt/detail/wait.h")
            if case.startswith("private_key"):
                required.append(source / f"{directory}/key/private_key_fixture.h")
            if case == "private_key_pem":
                required.append(package / "include/xlang_xssh_identity.h")
            if case == "hostkey_ed25519":
                required.append(package / "include/xlang_xssh_hostkey.h")
            if (not report["complete"] or report.get("XLANG_PACKAGE_PATH")
                    or report["artifact"]["sha256"] != sha256(image)
                    or any(paths.get(path) != sha256(path) for path in required)):
                raise ValueError(f"unverified xssh host inputs for {case} {mode}")
            imports = binary_imports(image, folder, env, run)
            loaded = {name.lower() for name in imports}
            dynamic = providers["dynamic"]
            if ENGINE_NAMES.intersection(loaded) or (dynamic.name.lower() in loaded) != (mode == "dynamic"):
                raise ValueError(f"unexpected xssh standalone imports {imports}")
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
        raise ValueError("upstream XSSH test inputs changed")
    result = dict(revision=table["revision"], compilerSha256=sha256(xl), upstream=original,
                  harnessSha256=sha256(Path(__file__)), fixtureRevisions=fixtures, cases=results)
    write_text(out / "report.json", json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("xl", "xrt", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    check(args.xl.resolve(strict=True), args.xrt.resolve(strict=True), args.out.resolve())
