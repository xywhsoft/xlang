"""Qualify xmqtt WS/WSS with the independent MQTT peer from a pinned XRT checkout."""

import argparse
from functools import partial
import importlib
import json
import os
from pathlib import Path
from queue import Queue
import select
import shutil
import socket
import ssl
import statistics
import subprocess
import sys
from threading import Thread
from time import perf_counter_ns
from unittest.mock import patch

from check_xjwt import binary_imports, run, sha256
from check_xmqtt_tcp_client import ENGINE_NAMES
from check_xmqtt_wire import PACKAGE


EXAMPLE = "forwarded sensors/tea 21 from WS to verified WSS"
FAULTS = "MQTT WebSocket listener validation and rollback passed"


def cold_upgrades(peer, endpoint, context, count):
    samples = []
    for _ in range(count):
        begin = perf_counter_ns()
        with context.wrap_socket(socket.create_connection(endpoint, timeout=10), "localhost") as client:
            client.sendall(peer.small_frame(0x10, b"\0\4MQTT\5\2\0\0\0" + peer.topic(b"measure-cold")))
            peer.connack(client)
            samples.append((perf_counter_ns() - begin) / 1000)
            peer.finish(client)
    return {"samples": count, "median_us": statistics.median(samples), "max_us": max(samples)}


def run_admission(binary, env, credentials, secure, exercise, fault=None):
    env = dict(env, XMQTT_SERVER_WS_TEST_ADMISSION="1")
    if secure:
        env["XMQTT_SERVER_WS_CREDENTIALS"] = str(credentials)
    if fault:
        env["XMQTT_SERVER_WS_TEST_WORKER_FAULT"] = fault
    if os.name != "nt":
        env["LD_LIBRARY_PATH"] = str(binary.parent)
    with subprocess.Popen([binary], cwd=binary.parent, env=env, stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True) as server:
        first_line = Queue(maxsize=1)
        Thread(target=lambda: first_line.put(server.stdout.readline()), daemon=True).start()
        try:
            address, separator, port = first_line.get(timeout=12).strip().partition(":")
            if address != "127.0.0.1" or not separator or not port.isdecimal():
                raise RuntimeError(f"unexpected broker endpoint: {address}{separator}{port}")
            context = ssl.create_default_context(cafile=credentials / "certificate.pem") if secure else None
            exercise((address, int(port)), context)
            _, stderr = server.communicate(input="\n", timeout=12)
            if server.returncode:
                raise RuntimeError(f"broker exited with {server.returncode}: {stderr}")
        finally:
            if server.poll() is None:
                server.kill()
    marker = f"worker-fault {fault} 1 1" if fault else None
    if marker and marker not in stderr.splitlines():
        raise RuntimeError(f"missing worker failure evidence {marker}: {stderr}")
    return {"retired": True, **({"fault": marker} if marker else {})}


def connect_transport(endpoint, context):
    raw = socket.create_connection(endpoint, timeout=3)
    if context is None:
        return raw
    try:
        return context.wrap_socket(raw, server_hostname="localhost")
    except BaseException:
        raw.close()
        raise


def expect_refusal(open_transport):
    try:
        with open_transport() as conn:
            if conn.recv(1) != b"":
                raise AssertionError("refused transport emitted application data")
    except (ConnectionError, ssl.SSLEOFError):
        pass


def connack(peer, transport, client_id):
    client = peer.WsPeer(transport)
    try:
        client.sendall(peer.small_frame(0x10, b"\0\4MQTT\5\2\0\0\0" + peer.topic(client_id)))
        peer.connack(client)
        return client
    except BaseException:
        client.close()
        raise


def exercise_cap(peer, endpoint, context):
    with connect_transport(endpoint, context) as first:
        if context:
            # Completing TLS proves the first connection reached the accept callback.
            expect_refusal(lambda: connect_transport(endpoint, context))
            survivor = first
        else:
            with connect_transport(endpoint, None) as second:
                ready, _, _ = select.select([first, second], [], [], 3)
                assert len(ready) == 1, "exactly one incomplete connection should be refused"
                refused = ready[0]
                expect_refusal(lambda: refused)
                survivor = second if refused is first else first
                complete_two(peer, endpoint, context, survivor)
                return
        complete_two(peer, endpoint, context, survivor)


def complete_two(peer, endpoint, context, survivor):
    # A capacity slot is freed at Upgrade, even while this MQTT client stays connected.
    with connack(peer, survivor, b"previously-pending") as first:
        with connect_transport(endpoint, context) as next_transport:
            with connack(peer, next_transport, b"capacity-reused") as second:
                peer.finish(second)
        peer.finish(first)


def exercise_worker_fault(peer, phase, endpoint, context):
    if phase == "handoff":
        with connect_transport(endpoint, context) as transport:
            # Abort may discard or flush the queued 101. No MQTT response can follow it.
            request = (b"GET /mqtt HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\n"
                       b"Connection: Upgrade\r\nSec-WebSocket-Version: 13\r\n"
                       b"Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Protocol: mqtt\r\n\r\n")
            opening = peer.small_frame(0x10, b"\0\4MQTT\5\2\0\0\0" + peer.topic(b"handoff-fault"))
            transport.sendall(request + peer.websocket_frame(2, opening))
            try:
                head = peer.read_http_head(transport)
                assert not head or head.startswith(b"HTTP/1.1 101 "), head
                assert transport.recv(1) == b"", "failed handoff emitted an MQTT response"
            except (ConnectionError, ssl.SSLEOFError):
                pass
    else:
        expect_refusal(lambda: connect_transport(endpoint, context))
    with connect_transport(endpoint, context) as retry:
        with connack(peer, retry, b"worker-fault-retry") as client:
            peer.finish(client)


def instrumented_compiler(xl, out, test):
    runtime = out / "instrumented-runtime"
    package = runtime / "extlibs/xmqtt"
    shutil.copytree(xl.parent / "extlibs/xmqtt", package)
    for name in (xl.name, *ENGINE_NAMES):
        path = xl.parent / name
        if path.is_file():
            shutil.copy2(path, runtime / name)
    manifest_path = package / "xlang.package.json"
    manifest = json.loads(manifest_path.read_bytes())
    variant_path = package / manifest["native"]["variants"]["static"]
    variant = json.loads(variant_path.read_bytes())
    variant["artifact"]["xrtModules"].append("XRT_MODULE_MEMORY_DEBUG")
    variant_path.write_text(json.dumps(variant, indent=2) + "\n", encoding="utf-8")
    broker = package / "native/server.c"
    original = broker.read_text(encoding="utf-8")
    insertion = "#include <string.h>\n"
    assert original.count(insertion) == 1
    instrumentation = test / "server_ws_worker_fault.h"
    shutil.copy2(instrumentation, broker.parent / instrumentation.name)
    broker.write_text(original.replace(insertion, insertion + '#include "server_ws_worker_fault.h"\n'),
                      encoding="utf-8", newline="\n")
    return runtime / xl.name, {"headerSha256": sha256(instrumentation), "brokerSourceSha256": sha256(broker),
                               "variantManifestSha256": sha256(variant_path)}


def check(xl, out, xrt, credentials, native_baseline, pings, timeout, worker_faults=False):
    out.mkdir(parents=True, exist_ok=False)
    interop = xrt / "extlibs/xmqtt/tests/interop"
    sys.path.insert(0, str(interop))
    peer = importlib.import_module("run_server_ws")
    sys.path.pop(0)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    env.pop("XMQTT_EXAMPLE_BACKEND", None)
    env.pop("XMQTT_SERVER_WS_CREDENTIALS", None)
    env.pop("XMQTT_SERVER_WS_TEST_ADMISSION", None)
    env.pop("XMQTT_SERVER_WS_TEST_WORKER_FAULT", None)
    execute = partial(run, timeout=timeout)
    windows = os.name == "nt"
    suffix = ".exe" if windows else ""
    package = xl.parent / "extlibs/xmqtt"
    test = PACKAGE / "test"
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    variant = package / manifest["native"]["variants"]["static"]
    archive = (variant.parent / json.loads(variant.read_bytes())["links"][0]).resolve()
    provider = (package / manifest["links"][0]).resolve()
    includes = ["--inc-path", test, "--inc-path", package / "include"]
    example = package / "examples/forward_a_local_mqtt_message_over_websocket.xl"
    cases = {
        "example": (example, [], EXAMPLE),
        "listener-faults": (test / "server_ws_contract.xl", [test / "server_fault_peer.c"], FAULTS),
    }
    report = {"compiler": execute([xl, "--version"], out, env),
              "xlSha256": sha256(xl), "archiveSha256": sha256(archive), "providerSha256": sha256(provider),
              "upstreamPeer": {name: sha256(interop / name) for name in
                               ("run_server_ws.py", "run_server_tls.py", "run_server_handshake.py")},
              "hostContract": execute([xl, "run", test / "native_worker_bind_contract.xl",
                                       test / "worker_native_peer.c", test / "worker_bind_peer.c", *includes,
                                       "--native-linkage", "dynamic"], out, env,
                                      "xmqtt native ABI refusal and intact original worker passed"),
              "jit": {}, "standalone": {}}
    for mode in ("auto", "dynamic"):
        report["jit"][mode] = {name: execute([xl, "run", source, *helpers, *includes,
                                             "--native-linkage", mode], out, env, expected)
                               for name, (source, helpers, expected) in cases.items()}

    def build(mode, name, source, helpers, compiler=xl):
        folder = out / mode / name
        folder.mkdir(parents=True)
        executable = folder / (name + suffix)
        inputs = folder / "inputs.json"
        active_includes = ["--inc-path", test, "--inc-path", compiler.parent / "extlibs/xmqtt/include"]
        execute([compiler, "build", source, *helpers, *active_includes, "--native-linkage", mode, "--input-report", inputs,
                 "-o", executable], folder, env)
        observed = json.loads(inputs.read_bytes())
        dependency = compiler.parent / (provider if mode == "dynamic" else archive).relative_to(xl.parent)
        if not observed["complete"] or observed.get("XLANG_PACKAGE_PATH") or not any(
                Path(item["path"]).resolve() == dependency and item.get("sha256", "").lower() == sha256(dependency)
                for item in observed["files"]):
            raise ValueError(f"{mode} {name} did not use its matching native dependency")
        imports = binary_imports(executable, folder, env, execute)
        if ENGINE_NAMES.intersection(item.lower() for item in imports) or (provider.name in imports) != (mode == "dynamic"):
            raise ValueError(f"{mode} {name} has unexpected imports {imports}")
        if mode == "dynamic":
            shutil.copy2(dependency, folder / provider.name)
        return executable, {"sha256": sha256(executable), "inputReportSha256": sha256(inputs), "imports": imports}

    native_ping = peer.ping_measurement

    def measured(endpoint, context, count):
        return {"warm": native_ping(endpoint, context, count), "cold": cold_upgrades(peer, endpoint, context, 24)}

    if pings:
        peer.ping_measurement = measured

    def wire(binary, staged, measure=False):
        results = {}
        for name, secure in (("ws", False), ("wss", True)):
            binary_env = dict(env)
            if secure and staged:
                binary_env["XMQTT_SERVER_WS_CREDENTIALS"] = str(credentials)
            if staged and not windows:
                binary_env["LD_LIBRARY_PATH"] = str(binary.parent)
            with patch.dict(os.environ, binary_env, clear=True):
                results[name] = peer.probe(binary, credentials, secure, pings if measure else 0)
        return results

    for mode in ("auto", "static", "dynamic"):
        evidence = {}
        report["standalone"][mode] = evidence
        for name, (source, helpers, expected) in cases.items():
            executable, details = build(mode, name, source, helpers)
            active = env if windows else dict(env, LD_LIBRARY_PATH=str(executable.parent))
            details["stdout"] = execute([executable], executable.parent, active, expected)
            evidence[name] = details
        executable, details = build(mode, "wire", test / "server_ws_interop.xl", [])
        details["cases"] = wire(executable, staged=True, measure=mode == "static")
        details["admission"] = {name: run_admission(executable, env, credentials, secure, partial(exercise_cap, peer))
                                for name, secure in (("ws", False), ("wss", True))}
        evidence["wire"] = details
        print(f"MQTT broker {mode} WS and WSS passed", flush=True)
    if worker_faults:
        compiler, instrumentation = instrumented_compiler(xl, out, test)
        executable, details = build("static", "worker-fault-instrumented", test / "server_ws_interop.xl", [], compiler)
        details.update(instrumentation)
        details["faults"] = {f"{name}-{fault}": run_admission(executable, env, credentials, secure,
                                                             partial(exercise_worker_fault, peer, fault), fault)
                             for name, secure in (("ws", False), ("wss", True))
                             for fault in (("request", "timer", "tls", "handoff") if secure else ("request", "timer", "handoff"))}
        report["workerFaultInstrumentation"] = details
        print("MQTT broker Worker allocation fault rollback passed", flush=True)
    if native_baseline:
        report["nativeBaseline"] = {"sha256": sha256(native_baseline),
                                    "cases": wire(native_baseline, staged=False, measure=True)}
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("xl", "out", "xrt", "credentials"):
        parser.add_argument("--" + arg, required=True, type=Path)
    parser.add_argument("--native-baseline", type=Path)
    parser.add_argument("--pings", type=int, default=0)
    parser.add_argument("--timeout", type=int, default=120)
    parser.add_argument("--worker-faults", action="store_true",
                        help="compile a separate broker snapshot for Worker allocation fault injection")
    args = parser.parse_args()
    if args.pings < 0 or (args.pings and not args.native_baseline):
        parser.error("positive ping counts require a matching native baseline")
    check(args.xl.resolve(), args.out.resolve(), args.xrt.resolve(), args.credentials.resolve(),
          args.native_baseline.resolve() if args.native_baseline else None, args.pings, args.timeout, args.worker_faults)


if __name__ == "__main__":
    main()
