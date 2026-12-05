"""Qualify xmqtt WS/WSS with the independent MQTT peer from a pinned XRT checkout."""

import argparse
from functools import partial
import importlib
import json
import os
from pathlib import Path
import shutil
import socket
import statistics
import sys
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


def check(xl, out, xrt, credentials, native_baseline, pings, timeout):
    out.mkdir(parents=True, exist_ok=False)
    interop = xrt / "extlibs/xmqtt/tests/interop"
    sys.path.insert(0, str(interop))
    peer = importlib.import_module("run_server_ws")
    sys.path.pop(0)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    env.pop("XMQTT_EXAMPLE_BACKEND", None)
    env.pop("XMQTT_SERVER_WS_CREDENTIALS", None)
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

    def build(mode, name, source, helpers):
        folder = out / mode / name
        folder.mkdir(parents=True)
        executable = folder / (name + suffix)
        inputs = folder / "inputs.json"
        execute([xl, "build", source, *helpers, *includes, "--native-linkage", mode, "--input-report", inputs,
                 "-o", executable], folder, env)
        observed = json.loads(inputs.read_bytes())
        dependency = provider if mode == "dynamic" else archive
        if not observed["complete"] or observed.get("XLANG_PACKAGE_PATH") or not any(
                Path(item["path"]).resolve() == dependency and item.get("sha256", "").lower() == sha256(dependency)
                for item in observed["files"]):
            raise ValueError(f"{mode} {name} did not use its matching native dependency")
        imports = binary_imports(executable, folder, env, execute)
        if ENGINE_NAMES.intersection(item.lower() for item in imports) or (provider.name in imports) != (mode == "dynamic"):
            raise ValueError(f"{mode} {name} has unexpected imports {imports}")
        if mode == "dynamic":
            shutil.copy2(provider, folder / provider.name)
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
        evidence["wire"] = details
        print(f"MQTT broker {mode} WS and WSS passed", flush=True)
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
    args = parser.parse_args()
    if args.pings < 0 or (args.pings and not args.native_baseline):
        parser.error("positive ping counts require a matching native baseline")
    check(args.xl.resolve(), args.out.resolve(), args.xrt.resolve(), args.credentials.resolve(),
          args.native_baseline.resolve() if args.native_baseline else None, args.pings, args.timeout)


if __name__ == "__main__":
    main()
