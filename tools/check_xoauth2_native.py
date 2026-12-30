"""Exercise the XOAUTH2 source or both installed native providers and their consumers."""

import argparse
from http.server import ThreadingHTTPServer
import json
import os
import threading
from pathlib import Path

from check_xoauth2 import EXAMPLES, FIXTURES, LocalProvider, PACKAGE
from check_xhttp_client import verify
from check_xhttp_policy import artifacts
from check_xhttp_native import ENGINE_NAMES
from check_xjwt import binary_imports, prepare_dynamic_deployment, run, sha256
from stage_xrt_source_package import stage
from check_xrt_shared_consumer import verify as shared


CONTRACTS = {
    "refresh_expiry": "xoauth2 local refresh expiry and independent token ownership passed",
    "http_callback": "xoauth2 callback retention, reply ownership, failures and replacement passed",
    "callback_reentry": "xoauth2 callback reentry and close during dispatch passed",
    "callback_form": "xoauth2 callback form and exception propagation passed",
    "transport_lifecycle": "xoauth2 transport lifecycle and rejected transitions passed",
    "transport_oom": "xoauth2 transport allocation rollback and retry passed",
    "transport_loopback": "xoauth2 direct transport requests and response ownership passed",
    "preset_contract": "xoauth2 preset contract checks passed",
    "preset_allocation_failures": "xoauth2 allocation checks passed",
    "offline_utilities": "xoauth2 offline utilities checks passed",
}


def loopback(xl, out):
    # The OIDC fixture alone imports xjwt. Give it an isolated search path
    # which contains no copy of xoauth2 and is absent at standalone run time.
    package = xl.parent / "extlibs/xoauth2"
    providers = artifacts(package)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    stage("xjwt", out / "test-only")
    compile_env = dict(env, XLANG_PACKAGE_PATH=str(out / "test-only"))
    source = PACKAGE / "test/loopback_login.xl"
    expected = "xoauth2 loopback login checks passed"
    key = FIXTURES / "rsa-private-test.pem"
    evidence = {}
    with ThreadingHTTPServer(("127.0.0.1", 0), LocalProvider) as server:
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            args = [f"http://127.0.0.1:{server.server_port}", key]
            for mode in ("dynamic", "static"):
                target = out / mode
                target.mkdir(parents=True)
                binary = target / ("check.exe" if os.name == "nt" else "check")
                inputs = target / "inputs.json"
                flags = [source, "--native-linkage", mode]
                run([xl, "run", *flags, "--", *args], target, compile_env, expected)
                run([xl, "build", *flags, "-o", binary, "--input-report", inputs], target, compile_env)
                proof = json.loads(inputs.read_bytes())
                recorded = {Path(row["path"]).resolve(): row["sha256"].lower() for row in proof["files"]}
                selected = providers[mode]
                required = [source, selected, out / "test-only/xjwt/vendor/xjwt.h",
                            package / "vendor/xoauth2.h", package / "native/client.c"]
                if (not proof["complete"] or any(recorded.get(p) != sha256(p) for p in required)
                        or len(recorded.keys() & set(providers.values())) != 1):
                    raise ValueError(f"unexpected {mode} XOAUTH2 loopback inputs")
                active = env
                if mode == "dynamic":
                    active, imports = prepare_dynamic_deployment(binary, selected, target, env, run)
                else:
                    imports = binary_imports(binary, target, env, run)
                names = {lib.lower() for lib in imports}
                if ENGINE_NAMES & names or (providers["dynamic"].name.lower() in names) != (mode == "dynamic"):
                    raise ValueError(f"unexpected {mode} standalone imports")
                run([binary, *args], target, active, expected)
                evidence[mode] = dict(imports=imports, inputSha256=sha256(inputs), binarySha256=sha256(binary),
                                      providerSha256=sha256(selected), jit=expected, standalone=expected)
        finally:
            server.shutdown()
            worker.join()
    (out / "report.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")


def check(xl, out, source):
    if {p.stem for p in (PACKAGE / "examples").glob("*.xl")} != EXAMPLES.keys():
        raise ValueError("missing XOAUTH2 lesson or expectation")
    if not source:
        package = xl.parent / "extlibs/xoauth2"
        artifacts(package)
        for part in ("examples", "src", "include", "vendor"):
            for item in (PACKAGE / part).glob("*"):
                if item.is_file() and item.name != ".gitattributes" and sha256(item) != sha256(package / part / item.name):
                    raise ValueError(f"stale XOAUTH2 file {item}")
    controls = {"preset_state": ("preset_peer.c", "xoauth2 native reset state checks passed")}
    verify(xl, out, source, 360, source_root=PACKAGE, peers=("xoauth2",), contracts=CONTRACTS,
           examples=EXAMPLES, example_peers={"verify_login_nonce": ("xjwt",)},
           native_controls=controls, control_includes=(PACKAGE / "test",))
    if not source:
        loopback(xl, out / "loopback")
        for case, expected in CONTRACTS.items():
            shared(xl, out / ("shared-" + case), "xoauth2", case, expected)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.source)
