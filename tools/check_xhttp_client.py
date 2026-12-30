"""Exercise the xhttp-client source or three-package native candidate."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import shutil
import subprocess

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xjwt import ROOT, binary_imports, run, sha256


BINDINGS = ROOT / "lib/bindings"
PACKAGE = BINDINGS / "xhttp-client"
PEERS = ("xhttp", "xhttp-policy", "xhttp-client")
CONTRACTS = {
    "scoped_client": "xhttp-client scoped open, cleanup and rollback passed",
    "scoped_expiry": "expired loan rejected",
    "generated_retry": "xhttp-client generated PUT replay and one-shot upload passed",
    "stream_call_contract": "xhttp-client HTTP/1 worker handoff, reuse, cancellation and rollback passed",
    "resolver_contract": "xhttp-client resolver loan, interrupted visitor and rollback passed",
    "borrow_contract": "xhttp-client scoped engine, worker, response and transport access passed",
    "client_contract": "xhttp-client real loopback, pool, redirect and ownership passed",
    "client_failures": "xhttp-client allocation rollback, cancellation and error causes passed",
    "client_only_https": "xhttp-client standalone HTTPS started and cancelled",
    "https_contract": "xhttp-client verified TLS, name rejection and session ticket reuse passed",
    "client_suffix_contract": "xhttp-client retained suffix policy survives client shutdown",
    "client_policy_contract": "xhttp-client proxy, cookies, response decoding and partitioned cache passed",
    "retry_contract": "xhttp-client retry defaults, Retry-After and replay contract passed",
    "retry_failures": "xhttp-client retry validation, allocation, transport and timer cancellation passed",
    "sse_contract": "xhttp-client SSE reconnect, pause and callback lifetimes passed",
    "sse_failures": "xhttp-client SSE callback errors, cancellation and allocation rollback passed",
    "call_contract": "xhttp-client direct Call, streaming callbacks and response transfer passed",
    "call_failures": "xhttp-client direct Call callback causes, cancellation and allocation rollback passed",
    "call_async_body": "xhttp-client asynchronous request producer, framing and cancellation passed",
    "upgrade_contract": "xhttp-client TCP and TLS Upgrade ownership, buffered bytes and raw I/O passed",
    "upgrade_failures": "xhttp-client Upgrade slot occupancy, allocation rollback and abandoned transport cleanup passed",
    "easy_contract": "xhttp-client direct convenience calls, bodies, proxy and token passed",
    "easy_failures": "xhttp-client convenience validation and allocation rollback passed",
}
EXAMPLES = {"scoped_request": "after scope 204",
            "resume_https": "ticket hits 1 cleared 1",
            "request_over_tunnel": "tunnel 200",
            "pause_sse": "resumed 2",
            "reconnect_sse": "reconnects 1 status 204",
            "reuse_connection": "requests 2 opened 1 reused 1",
            "follow_redirect": "redirects 1 here",
            "send_binary_methods": "POST PATCH PUT 3",
            "keep_request_snapshot": "GET /readings\nPUT /readings 3",
            "retain_client_policy": "cookies 1 cached 0",
            "share_resolver": "two clients shared one resolver",
            "inspect_http_engine": "HTTP workers 2", "inspect_before_take": "status 200 format csv",
            "get_over_loopback": "200 hello", "cancel_pending_request": "request cancelled",
            "reuse_cached_response": "200 cached", "retry_get_over_loopback": "200 ready 1",
            "choose_retry_per_request": "503 busy 0\n200 ready 1",
            "receive_sse_over_loopback": "reading 21.5 7", "stream_response_body": "streamed 9 hello sse",
            "pause_download": "resumed 6 abcdef",
            "post_generated_body": "uploaded 7", "upgrade_tcp_over_loopback": "buffered 3",
            "upgrade_tls_over_loopback": "TLS reading 21 acknowledged",
            "post_over_loopback": "accepted 202"}


def verify(xl, out, source_package, timeout, *, source_root=PACKAGE, peers=None, contracts=None, examples=None,
           check_binding=True, native_controls=None, control_includes=(), requires_native_tls=False,
           example_peers=None):
    name = source_root.name
    peers = PEERS if peers is None else peers
    contracts = CONTRACTS if contracts is None else contracts
    examples = EXAMPLES if examples is None else examples
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    package = source_root if source_package else xl.parent / "extlibs" / name
    compile_env = dict(env, XLANG_PACKAGE_PATH=str(BINDINGS)) if source_package else env
    execute = partial(run, timeout=timeout)
    example_peers = example_peers or {}
    if not example_peers.keys() <= examples.keys():
        raise ValueError(f"unknown examples with native dependencies: {sorted(example_peers.keys() - examples.keys())}")
    peers = tuple(peers)
    all_peers = set(peers).union(*example_peers.values())
    available = {} if source_package else {peer: artifacts(package.parent / peer) for peer in sorted(all_peers)}
    known_images = {dep["dynamic"].name.lower() for dep in available.values()}
    cases = {case: (source_root / "test" / f"{case}.xl", [], expected) for case, expected in contracts.items()}
    cases.update({case: (package / "examples" / f"{case}.xl", [], expected) for case, expected in examples.items()})
    for case, (peer, expected) in (native_controls or {}).items():
        if case in cases or case == "native_binding_contract":
            raise ValueError(f"duplicate control {case}")
        cases[case] = (source_root / "test" / f"{case}.xl",
                       [source_root / "test" / peer, "--inc-path", package / "include",
                    *(arg for path in control_includes for arg in ("--inc-path", path))], expected)
    if not source_package and check_binding:
        helper = [source_root / "test/native_peer.c", "--inc-path", package / "include"]
        cases["native_binding_contract"] = (source_root / "test/native_binding_contract.xl", helper,
                                            f"{name} provider rejected ABI and symbol mismatches")
    windows = os.name == "nt"
    report = {
        "compiler": execute([xl, "--version"], out, env),
        "compilerSha256": sha256(xl),
        "toolchain": {name: sha256(xl.parent / name) for name in ("xl.dll", "xlc.dll") if windows}
        if windows else {name: sha256(xl.parent / name) for name in ("libxl.so", "libxlc.so")},
        "providers": {name: {mode: sha256(path) for mode, path in choices.items()} for name, choices in available.items()},
        "cases": {},
    }
    for name, (source, helpers, expected) in cases.items():
        # Only deploy extra libraries to the examples that actually import them.
        providers = {} if source_package else {
            peer: available[peer] for peer in (*peers, *example_peers.get(name, ()))
        }
        case = {"jit": {}, "standalone": {}}
        report["cases"][name] = case
        binding_check = name == "native_binding_contract" and check_binding
        jit = ("source",) if source_package else ("auto", "dynamic", "static")
        if not source_package and (binding_check or requires_native_tls):
            jit = ("auto", "dynamic")
        if not source_package and requires_native_tls and "staticJitRejection" not in report:
            # The OS loader supplies thread-local storage for native workers.
            # Check that forcing their archive into JIT memory fails explicitly.
            rejected = subprocess.run([xl, "run", source, *helpers, "--native-linkage", "static"],
                                      cwd=out, env=compile_env, capture_output=True, text=True,
                                      encoding="utf8", errors="replace", timeout=timeout)
            message = (rejected.stdout + rejected.stderr).strip()
            if not rejected.returncode or ("TLS" not in message and "COFF section-relative" not in message):
                raise ValueError(f"expected the native thread-local storage guard for {name}: {message}")
            report["staticJitRejection"] = {"case": name, "message": message}
        for mode in jit:
            linkage = [] if mode == "source" else ["--native-linkage", mode]
            case["jit"][mode] = execute([xl, "run", source, *helpers, *linkage], out, compile_env, expected)

        modes = ("source",) if source_package else ("dynamic",) if binding_check else ("auto", "dynamic", "static")
        for mode in modes:
            target = out / name / mode
            target.mkdir(parents=True)
            image = target / ("check.exe" if windows else "check")
            inputs = target / "inputs.json"
            linkage = [] if mode == "source" else ["--native-linkage", mode]
            execute([xl, "build", source, *helpers, *linkage, "--input-report", inputs, "-o", image], target, compile_env)
            proof = json.loads(inputs.read_bytes())
            recorded = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in proof["files"]}
            if not proof["complete"] or (not source_package and proof.get("XLANG_PACKAGE_PATH")):
                raise ValueError(f"{name} {mode} has incomplete or overridden compiler inputs")
            if helpers and any(recorded.get(p.resolve()) != sha256(p) for p in (source, helpers[0])):
                raise ValueError(f"{name} {mode} has missing or stale control inputs")
            if source_package:
                expected_source = {source_root / path for path in (
                    "xlang.package.json", f"native/{source_root.name.replace('-', '_')}.c", f"vendor/{source_root.name}.h")}
                if not expected_source.issubset(recorded):
                    raise ValueError(f"{name} did not compile the pinned source package")
            else:
                for dependency in providers.values():
                    chosen = dependency["dynamic" if mode == "dynamic" else "static"]
                    if recorded.get(chosen) != sha256(chosen):
                        raise ValueError(f"{name} {mode} used an unexpected provider for {chosen.name}")
            imports = binary_imports(image, target, env, execute)
            libraries = {lib.lower() for lib in imports}
            expected_images = {dep["dynamic"].name.lower() for dep in providers.values()}
            if ENGINE_NAMES.intersection(libraries) or libraries.intersection(known_images) != (
                expected_images if mode == "dynamic" else set()
            ):
                raise ValueError(f"{name} {mode} has unexpected standalone imports: {imports}")
            active = dict(env)
            if mode == "dynamic":
                for dependency in providers.values():
                    lib = dependency["dynamic"]
                    shutil.copy2(lib, target / lib.name)
                if not windows:
                    active["LD_LIBRARY_PATH"] = str(target)
            stdout = execute([image], target, active, expected)
            case["standalone"][mode] = {"inputsSha256": sha256(inputs), "imageSha256": sha256(image),
                                        "imports": imports, "stdout": stdout}
        print(f"{name} qualified", flush=True)
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    try:
        verify(args.xl.resolve(), args.out.resolve(), args.source, args.timeout)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xhttp-client verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
