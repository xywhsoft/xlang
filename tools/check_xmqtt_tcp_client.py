"""Run the MQTT TCP client against a local peer using matched native variants."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import shutil
import sys

from check_xjwt import binary_imports, run, sha256
from check_xmqtt_wire import PACKAGE


ENGINE_NAMES = {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"}


EXAMPLES = {
    "publish_over_loopback_tcp": "peer acknowledged 7 for tea",
    "resume_a_durable_tcp_publish": "durable replay acknowledged packet 7",
    "dial_a_loopback_broker": "hostname connected to loopback broker\nfallback connected to second endpoint",
    "answer_an_auth_challenge": "initial proof accepted\nreauthentication proof accepted",
    "publish_over_verified_tls": "verified localhost\npeer acknowledged tea",
    "attach_after_upgrade": "WS CONNACK\nWSS CONNACK",
    "publish_over_websocket": "upgraded /mqtt?room=tea\npeer acknowledged tea",
    "reconnect_a_loopback_session": "online generation 1\nonline generation 2",
    "restore_subscriptions_after_reconnect": "confirmed weather/+ in generation 1\nconfirmed weather/+ in generation 2",
    "reconnect_with_a_durable_session": "durable reconnect replayed packet 7 in generation 2",
    "forward_a_local_mqtt_message": "forwarded sensors/room 21",
    "forward_a_local_mqtt_message_over_tls": "forwarded sensors/room 21 over verified TLS",
    "run_a_broker_auth_exchange": "broker accepted two challenge responses\nbroker accepted online reauthentication",
    "restart_a_local_mqtt_broker": "saved retained publication and queued session delivery\nrestored retained publication and queued session delivery",
    "commit_a_retained_mqtt_message": "acknowledged retained weather after file commit\nrestored retained weather for a fresh subscriber",
    "commit_a_mqtt_subscription_edit": "acknowledged weather/+ after the session file commit",
}


def check(xl, out, timeout, static_only, durable=False, dial=False, auth=False, tls=False, websocket=False, reconnect=False,
          subscriptions=False, durable_reconnect=False, server=False, server_tls=False, server_auth=False,
          server_checkpoint=False, server_retained=False, server_transactions=False):
    server_retained = server_retained or server_transactions
    server_checkpoint = server_checkpoint or server_retained
    server_auth = server_auth or server_checkpoint
    server_tls = server_tls or server_auth
    server = server or server_tls
    durable_reconnect = durable_reconnect or server
    subscriptions = subscriptions or durable_reconnect
    reconnect = reconnect or subscriptions
    out.mkdir(parents=True, exist_ok=False)
    windows = os.name == "nt"
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    execute = partial(run, timeout=timeout)
    package = xl.parent / "extlibs/xmqtt"
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    variant = package / manifest["native"]["variants"]["static"]
    static = json.loads(variant.read_bytes())
    shared = (package / manifest["links"][0]).resolve()
    archive = (variant.parent / static["links"][0]).resolve()
    if sha256(shared) != manifest["native"]["sha256"] or sha256(archive) != static["native"]["sha256"]:
        raise ValueError("the TCP client package does not match its native manifests")
    if ENGINE_NAMES.intersection(name.lower() for name in binary_imports(shared, out, env, execute)):
        raise ValueError("the provider brings its own engine")
    demo = package / "examples/publish_over_loopback_tcp.xl"
    if demo.read_bytes() != (PACKAGE / "hosted/examples" / demo.name).read_bytes():
        raise ValueError("the staged TCP example differs from its source")
    test = PACKAGE / "test"
    cases = {
        "contract": (test / "tcp_client_contract.xl", [test / "tcp_client_thread_peer.c"],
                     "xmqtt TCP client MQTT 5 and 3.1.1 loopback passed"),
        "faults": (test / "tcp_client_failures.xl", [test / "tcp_client_fault_peer.c"],
                   "xmqtt TCP client rollback, cancellation, deadline and rejection passed"),
        "example": (demo, [], EXAMPLES["publish_over_loopback_tcp"]),
    }
    if durable or dial or auth or tls or websocket or reconnect:
        replay = package / "examples/resume_a_durable_tcp_publish.xl"
        if replay.read_bytes() != (PACKAGE / "hosted/examples" / replay.name).read_bytes():
            raise ValueError("the staged durable example differs from its source")
        cases.update({
            "durable-contract": (test / "tcp_durable_contract.xl",
                                 [test / "tcp_client_fault_peer.c", test / "tcp_client_thread_peer.c"],
                                 "xmqtt session ownership, replay and durable clock rollback passed"),
            "durable-example": (replay, [], EXAMPLES["resume_a_durable_tcp_publish"]),
        })
    if dial or auth or tls or websocket or reconnect:
        example = package / "examples/dial_a_loopback_broker.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged Dial example differs from its source")
        cases.update({
            "dial-contract": (test / "tcp_dial_contract.xl",
                              [test / "tcp_client_fault_peer.c", test / "tcp_client_thread_peer.c"],
                              "xmqtt dial fallback, cancellation, session replay and durable END passed"),
            "dial-example": (example, [], EXAMPLES["dial_a_loopback_broker"]),
        })
    if auth or tls or websocket or reconnect:
        example = package / "examples/answer_an_auth_challenge.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged authentication example differs from its source")
        cases.update({
            "auth-contract": (test / "tcp_auth_contract.xl",
                              [test / "tcp_client_fault_peer.c", test / "tcp_client_thread_peer.c"],
                              "xmqtt authentication thread handoff, proof gates, sync and async reauth passed"),
            "auth-compositions": (test / "tcp_auth_compositions.xl", [],
                                  "xmqtt all nine TCP auth factories and durable proof gates passed"),
            "auth-example": (example, [], EXAMPLES["answer_an_auth_challenge"]),
        })
    if tls or websocket or reconnect:
        example = package / "examples/publish_over_verified_tls.xl"
        identity = Path(__file__).resolve().parents[1] / "examples/learn/stdlib/21-tls/tls_lesson_identity.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged TLS example differs from its source")
        if (example.parent / identity.name).read_bytes() != identity.read_bytes():
            raise ValueError("the staged loopback TLS identity differs from its source")
        cases.update({
            "tls-contract": (test / "tls_client_contract.xl", [],
                             "xmqtt TLS certificate validation and resumed handshake passed"),
            "tls-compositions": (test / "tls_client_compositions.xl", [],
                                 "xmqtt TLS Session and Store compositions passed"),
            "tls-example": (example, [], EXAMPLES["publish_over_verified_tls"]),
        })
    if websocket or reconnect:
        example = package / "examples/publish_over_websocket.xl"
        peer = PACKAGE / "hosted/examples/ws_loopback_peer.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged WebSocket example differs from its source")
        if (example.parent / peer.name).read_bytes() != peer.read_bytes():
            raise ValueError("the staged loopback WebSocket peer differs from its source")
        handoff = package / "examples/attach_after_upgrade.xl"
        if handoff.read_bytes() != (PACKAGE / "hosted/examples" / handoff.name).read_bytes():
            raise ValueError("the staged MQTT handoff example differs from its source")
        cases.update({
            "ws-handoff": (test / "ws_handoff_contract.xl", [],
                           "xmqtt WS and WSS handoff, rollback, session and alias exclusion passed"),
            "ws-handoff-example": (handoff, [], EXAMPLES["attach_after_upgrade"]),
            "ws-contract": (test / "ws_client_contract.xl", [], "xmqtt WebSocket and secure URI routes passed"),
            "ws-store": (test / "ws_store_contract.xl", [], "xmqtt WebSocket durable upgrade, proof and journal passed"),
            "ws-example": (example, [], EXAMPLES["publish_over_websocket"]),
        })
    if reconnect:
        example = package / "examples/reconnect_a_loopback_session.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged reconnect example differs from its source")
        cases.update({
            "reconnect-contract": (test / "reconnect_contract.xl", [test / "tcp_client_thread_peer.c"],
                                   "xmqtt reconnect retry, generation leases and native Session replay passed"),
            "reconnect-transports": (test / "reconnect_transports.xl", [],
                                     "xmqtt reconnect all transport factories and authentication gates passed"),
            "reconnect-example": (example, [], EXAMPLES["reconnect_a_loopback_session"]),
        })
    if subscriptions:
        example = package / "examples/restore_subscriptions_after_reconnect.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged subscription recovery example differs from its source")
        cases.update({
            "reconnect-subscriptions": (test / "reconnect_subscription_contract.xl", [test / "tcp_client_thread_peer.c"],
                                        "xmqtt subscription intentions, recovery, result ownership and native retirement passed"),
            "subscription-example": (example, [],
                                     EXAMPLES["restore_subscriptions_after_reconnect"]),
            "subscription-batch-fault": (test / "subscription_batch_fault.xl", [test / "subscription_batch_fault_peer.c"],
                                         "xmqtt initial subscription batch allocation and rollback passed"),
        })
    if durable_reconnect:
        example = package / "examples/reconnect_with_a_durable_session.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged durable reconnect example differs from its source")
        cases.update({
            "durable-reconnect-contract": (test / "durable_reconnect_contract.xl",
                                           [test / "tcp_client_thread_peer.c", test / "durable_reconnect_fault_peer.c"],
                                           "xmqtt durable reconnect ownership, subscriptions, replay and cold recovery passed"),
            "durable-reconnect-example": (example, [], EXAMPLES["reconnect_with_a_durable_session"]),
        })
    if server:
        example = package / "examples/forward_a_local_mqtt_message.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged TCP broker example differs from its source")
        cases.update({
            "server-contract": (test / "server_contract.xl", [test / "server_fault_peer.c", test / "tcp_client_thread_peer.c"],
                                "xmqtt native TCP server routing, policy and listener retirement passed"),
            "server-example": (example, [], EXAMPLES["forward_a_local_mqtt_message"]),
        })
    if server_tls:
        example = package / "examples/forward_a_local_mqtt_message_over_tls.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged TLS broker example differs from its source")
        cases.update({
            "server-tls-contract": (test / "server_tls_contract.xl", [test / "server_fault_peer.c", test / "tcp_client_thread_peer.c"],
                                    "xmqtt native TLS broker verification, selector and retirement passed"),
            "server-tls-example": (example, [], EXAMPLES["forward_a_local_mqtt_message_over_tls"]),
        })
    if server_auth:
        example = package / "examples/run_a_broker_auth_exchange.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged broker auth example differs from its source")
        cases.update({
            "server-auth-contract": (test / "server_auth_contract.xl", [test / "server_fault_peer.c", test / "tcp_client_thread_peer.c"],
                                     "xmqtt broker auth phases, limits, policy and exchange retirement passed"),
            "server-auth-example": (example, [], EXAMPLES["run_a_broker_auth_exchange"]),
        })
    if server_checkpoint:
        example = package / "examples/restart_a_local_mqtt_broker.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged broker checkpoint example differs from its source")
        cases.update({
            "server-checkpoint-contract": (test / "server_checkpoint_contract.xl",
                                           [test / "server_fault_peer.c", test / "tcp_client_thread_peer.c"],
                                           "xmqtt broker checkpoint projection, rollback and retirement passed"),
            "server-checkpoint-example": (example, [], EXAMPLES["restart_a_local_mqtt_broker"]),
        })
    if server_retained:
        example = package / "examples/commit_a_retained_mqtt_message.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged retained commit example differs from its source")
        cases.update({
            "server-retained-contract": (test / "server_retained_contract.xl",
                                         [test / "server_fault_peer.c", test / "tcp_client_thread_peer.c"],
                                         "xmqtt retained acceptance, completion ownership and retirement passed"),
            "server-retained-example": (example, [], EXAMPLES["commit_a_retained_mqtt_message"]),
        })
    if server_transactions:
        example = package / "examples/commit_a_mqtt_subscription_edit.xl"
        if example.read_bytes() != (PACKAGE / "hosted/examples" / example.name).read_bytes():
            raise ValueError("the staged session transaction example differs from its source")
        cases.update({
            "server-transactions-contract": (test / "server_session_hooks_contract.xl",
                                             [test / "server_fault_peer.c", test / "transaction_socket_peer.c"],
                                             "xmqtt reset, compact commit and online transactions passed"),
            "server-transactions-example": (example, [], EXAMPLES["commit_a_mqtt_subscription_edit"]),
        })
    includes = ["--inc-path", test, "--inc-path", package / "include"]
    engine = ("xl.dll", "xlc.dll") if windows else ("libxl.so", "libxlc.so")
    report = {"compiler": execute([xl, "--version"], out, env),
              "host": {path.name: sha256(path) for path in (xl, *(xl.parent / name for name in engine))},
              "providers": {path.name: sha256(path) for path in (shared, archive)}, "cases": {}, "shared": {}}
    if not static_only:
        report["hostContract"] = execute([xl, "run", test / "native_worker_bind_contract.xl",
            test / "worker_native_peer.c", test / "worker_bind_peer.c", *includes, "--native-linkage", "dynamic"],
            out, env, "xmqtt native ABI refusal and intact original worker passed")

    def build(name, source, helpers, mode, library=False):
        directory = out / name
        directory.mkdir()
        output = directory / (("tcp.dll" if windows else "libtcp.so") if library else ("tcp.exe" if windows else "tcp"))
        inputs = directory / "inputs.json"
        execute([xl, "build", source, *helpers, *includes, "--native-linkage", mode, "--input-report", inputs,
                 *(["--shared"] if library else []), "-o", output], directory, env)
        observed = json.loads(inputs.read_bytes())
        provider = shared if mode == "dynamic" else archive
        if not observed["complete"] or observed.get("XLANG_PACKAGE_PATH") or not any(
                Path(entry["path"]).resolve() == provider and entry.get("sha256", "").lower() == sha256(provider)
                for entry in observed["files"]):
            raise ValueError(f"{name} did not use the expected native artifact")
        imports = binary_imports(output, directory, env, execute)
        if ENGINE_NAMES.intersection(name.lower() for name in imports) or (shared.name in imports) != (mode == "dynamic"):
            raise ValueError(f"{name} has unexpected imports {imports}")
        active = dict(env)
        if mode == "dynamic":
            shutil.copy2(shared, directory / shared.name)
            if not windows:
                active["LD_LIBRARY_PATH"] = str(directory)
        return output, active, {"artifactSha256": sha256(output), "inputsSha256": sha256(inputs), "imports": imports}

    modes = ("static",) if static_only else ("auto", "static", "dynamic")
    for name, (source, helpers, expected) in cases.items():
        case = {"jit": {}, "aot": {}}
        report["cases"][name] = case
        if not static_only:
            for mode in ("auto", "dynamic"):
                case["jit"][mode] = execute([xl, "run", source, *helpers, *includes, "--native-linkage", mode],
                                            out, env, expected)
        for mode in modes:
            output, active, evidence = build(f"{name}-aot-{mode}", source, helpers, mode)
            evidence["stdout"] = execute([output], output.parent, active, expected)
            case["aot"][mode] = evidence
        print(f"MQTT TCP {name} passed", flush=True)

    exported_case = ("server-transactions-contract" if server_transactions else
                     "server-retained-contract" if server_retained else
                     "server-checkpoint-contract" if server_checkpoint else
                     "server-auth-contract" if server_auth else "server-tls-contract" if server_tls else "server-contract" if server else "durable-reconnect-contract" if durable_reconnect else
                     "reconnect-subscriptions" if subscriptions else "reconnect-contract" if reconnect else
                     "ws-contract" if websocket else "tls-contract" if tls else
                     "auth-contract" if auth else "dial-contract" if dial else
                     "durable-contract" if durable else "contract")
    source, helpers, expected = cases[exported_case]
    exported = out / "export.xl"
    # A failed native export also returns the zero-initialized C result.
    # Require an explicit nonzero success token before starting retirement.
    source_text = source.read_text(encoding="utf-8")
    main = "func main(...) as int"
    if source_text.count(main) != 1:
        raise ValueError(f"{source} must declare one shared consumer entry")
    before, body = source_text.split(main)
    if body.count("    return 0\n") != 1:
        raise ValueError(f"{source} needs one explicit success return")
    source_text = (before + 'export "exercise_mqtt" func run() as c_int'
                   + body.replace("    return 0\n", "    return c_int(1)\n"))
    if tls or websocket or server_tls:
        shutil.copy2(identity, out / identity.name)
        source_text = source_text.replace("../../../../examples/learn/stdlib/21-tls/", "./")
    if websocket:
        shutil.copy2(peer, out / peer.name)
        source_text = source_text.replace("../hosted/examples/", "./")
    if durable_reconnect:
        shutil.copy2(test / "reconnect_store_fixture.xl", out / "reconnect_store_fixture.xl")
    exported.write_text(source_text, encoding="utf-8", newline="\n")
    host = out / "host.py"
    host.write_text("""
import _ctypes
import ctypes
import os
import sys

path = sys.argv[1]
if sys.platform == "win32":
    get_module = ctypes.WinDLL("kernel32").GetModuleHandleW
    get_module.argtypes = [ctypes.c_wchar_p]
    get_module.restype = ctypes.c_void_p

    def loaded():
        return bool(get_module(path))
else:
    loader = ctypes.CDLL("libdl.so.2")
    loader.dlopen.argtypes = [ctypes.c_char_p, ctypes.c_int]
    loader.dlopen.restype = ctypes.c_void_p
    loader.dlclose.argtypes = [ctypes.c_void_p]
    loader.dlclose.restype = ctypes.c_int

    def loaded():
        handle = loader.dlopen(os.fsencode(path), os.RTLD_NOW | os.RTLD_NOLOAD)
        if handle:
            assert loader.dlclose(handle) == 0
        return bool(handle)

assert not loaded()
package = ctypes.CDLL(path)
assert loaded()
exercise = package.exercise_mqtt
exercise.argtypes = []
exercise.restype = ctypes.c_int
if exercise() != 1:
    package.xl_script_print_uncaught()
    raise RuntimeError("MQTT shared exercise failed before retirement")
retire = package.xl_script_module_unit_checked
retire.argtypes = []
retire.restype = ctypes.c_int
assert retire() == 1
handle = package._handle
if sys.platform == "win32":
    # Terminal runtime retirement frees the XRT FLS callbacks before unloading their code.
    runtime_retire = package.xl_script_runtime_retire_checked
    runtime_retire.argtypes = []
    runtime_retire.restype = ctypes.c_int
    assert runtime_retire() == 1 and runtime_retire() == 1
    _ctypes.FreeLibrary(handle)
else:
    _ctypes.dlclose(handle)
assert not loaded()
print("MQTT TCP shared artifact physically unloaded")
""", encoding="utf-8", newline="\n")
    for mode in (("static",) if static_only else ("static", "dynamic")):
        output, active, evidence = build("shared-" + mode, exported, helpers, mode, library=True)
        evidence["stdout"] = execute([sys.executable, "-B", host, output], output.parent, active)
        if sorted(evidence["stdout"].splitlines()) != sorted((expected, "MQTT TCP shared artifact physically unloaded")):
            raise ValueError(f"{mode} shared consumer did not complete the MQTT contract")
        report["shared"][mode] = evidence
    print("MQTT TCP downstream consumer passed checked retirement", flush=True)
    (out / "checks.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=120)
    parser.add_argument("--static-only", action="store_true")
    parser.add_argument("--durable", action="store_true", help="also verify managed Session and durable Store replay")
    parser.add_argument("--dial", action="store_true", help="qualify all TCP Dial variants and prior TCP cases")
    parser.add_argument("--auth", action="store_true", help="qualify TCP enhanced authentication and prior TCP cases")
    parser.add_argument("--tls", action="store_true", help="qualify TLS client factories and prior TCP cases")
    parser.add_argument("--websocket", action="store_true", help="qualify WS/WSS factories and prior TCP/TLS cases")
    parser.add_argument("--reconnect", action="store_true", help="qualify reconnect factories, leases and prior transports")
    parser.add_argument("--subscriptions", action="store_true", help="qualify reconnect subscription recovery and prior transports")
    parser.add_argument("--durable-reconnect", action="store_true", help="qualify stored reconnect, cold recovery and composition")
    parser.add_argument("--server", action="store_true", help="qualify native TCP broker, policy callbacks and listener retirement")
    parser.add_argument("--server-tls", action="store_true", help="qualify native TLS broker, certificate policy and handshake retirement")
    parser.add_argument("--server-auth", action="store_true", help="qualify native broker authentication and exchange retirement")
    parser.add_argument("--server-checkpoint", action="store_true", help="qualify offline broker snapshots, restoration and prior broker cases")
    parser.add_argument("--server-retained", action="store_true", help="qualify online retained commits and prior broker cases")
    parser.add_argument("--server-transactions", action="store_true", help="qualify online session and combined broker transactions")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.timeout, args.static_only, args.durable, args.dial, args.auth,
          args.tls, args.websocket, args.reconnect, args.subscriptions, args.durable_reconnect, args.server, args.server_tls, args.server_auth,
          args.server_checkpoint, args.server_retained, args.server_transactions)
