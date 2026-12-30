"""Compare typed MQTT stored deltas and recovery with the same native provider in C."""

import argparse
import json
import os
from pathlib import Path
from statistics import median

from check_xjwt import run, sha256
from check_xmqtt_wire import PACKAGE
from xrt_bench_records import run_standalone


WORKLOADS = ("decode_reused", "encode_reused", "open_recover_snapshot_close", "decode_fresh_batch")
CONTINUITY = ("import_session_reused", "import_session_fresh_controller", "capture_checkpoint", "write_checkpoint")
STORE_WRITER = ("setup", "append_wait_poll", "read_into", "retire")
STORE_ONLINE = ("setup", "skip_wait_poll", "publish_wait_poll", "retire")
TCP_CLIENT = ("connect", "info", "publish_wait_poll", "retire")
TCP_STORE = ("connect", "durable_ready", "durable_publish", "retire")
TCP_DIAL = ("host_admission", "host_ready", "host_retire", "endpoints_admission", "endpoints_ready", "endpoints_retire")
TCP_AUTH = ("connect", "challenge_ready", "reauthenticate", "retire")
TCP_TLS = ("connect", "verified_ready", "publish_wait_poll", "retire")
TCP_WS = ("connect_uri", "upgrade_and_ready", "publish_wait_poll", "retire")
TCP_RECONNECT = ("start", "initial_online", "lease_roundtrip", "reconnect_online", "retire")
TCP_SUBSCRIPTIONS = ("start_with_one_group", "exact_filter_lookup", "replace_offline_intent", "retire")
TCP_STORE_RECONNECT = ("start_transfer", "initial_durable_open", "publish_cut_end", "reconnect_replay_commit", "retire_end")
TCP_SERVER = ("start_listen", "authorize_open", "route_message", "info_snapshot", "retire")
SERVER_AUTH = ("start_listen", "authenticate", "reauthenticate", "retire")
SERVER_CHECKPOINT = ("create", "restore_retained", "restore_sessions", "seal_wait", "visit_fields", "visit_bytes", "copy_bytes", "retire")
SERVER_RETAINED = ("start_listen", "sync_accept_ack", "take_duty", "async_complete_ack", "retire")
SERVER_TRANSACTIONS = ("start_listen", "session_connect", "sub_handoff", "visit_filter", "sub_ack", "retire")
MODES = ("handwrittenC", "xlang")
HEAP = ("allocs", "frees", "reallocs", "liveBlocksDelta", "liveBytesDelta")


def samples(output, workloads):
    rows = {(workload, mode): {"ns": [], "heap": []} for workload in range(len(workloads)) for mode in range(len(MODES))}
    for line in output.splitlines():
        kind, *values = line.split()
        workload, mode, count, *rest = map(int, values)
        if count == 4:
            continue
        row = rows[workload, mode]
        if kind == "sample":
            ticks, frequency = rest
            row["ns"].append(ticks * 1e9 / (frequency * count))
        elif kind == "counts":
            row["heap"].append(dict(zip(HEAP, rest, strict=True)))
        else:
            raise ValueError(f"unexpected benchmark line: {line}")
    result = {}
    for (workload, mode), row in rows.items():
        if len(row["ns"]) != 8 or len(row["heap"]) != 8:
            raise ValueError("measurement requires eight complete pairs after warmup")
        row["medianNs"] = median(row["ns"])
        result.setdefault(workloads[workload], {})[MODES[mode]] = row
    return result


def bench(xl, out, continuity, writer, online_checkpoint=False, checkpoint_callbacks=False, tcp_client=False,
          static_only=False, tcp_store=False, tcp_dial=False, tcp_auth=False, tcp_tls=False, tcp_ws=False, tcp_reconnect=False,
          subscriptions=False, durable_reconnect=False, server=False, server_tls=False, server_auth=False,
          server_checkpoint=False, server_retained=False, server_transactions=False):
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    package = xl.parent / "extlibs/xmqtt"
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    variant = package / manifest["native"]["variants"]["static"]
    static = json.loads(variant.read_bytes())
    shared = (package / manifest["links"][0]).resolve()
    archive = (variant.parent / static["links"][0]).resolve()
    if sha256(shared) != manifest["native"]["sha256"] or sha256(archive) != static["native"]["sha256"]:
        raise ValueError("paired benchmark provider differs from the staged manifests")
    work = PACKAGE / "bench"
    prefix = "store"
    workloads = WORKLOADS
    if continuity:
        prefix, workloads = "store_continuity", CONTINUITY
    elif writer:
        prefix, workloads = "store_writer", STORE_WRITER
    elif online_checkpoint or checkpoint_callbacks:
        prefix, workloads = "store_online", STORE_ONLINE
    elif tcp_client:
        prefix, workloads = "tcp_client", TCP_CLIENT
    elif tcp_store:
        prefix, workloads = "tcp_store", TCP_STORE
    elif tcp_dial:
        prefix, workloads = "tcp_dial", TCP_DIAL
    elif tcp_auth:
        prefix, workloads = "tcp_auth", TCP_AUTH
    elif tcp_tls:
        prefix, workloads = "tcp_tls", TCP_TLS
    elif tcp_ws:
        prefix, workloads = "tcp_ws", TCP_WS
    elif tcp_reconnect:
        prefix, workloads = "tcp_reconnect", TCP_RECONNECT
    elif subscriptions:
        prefix, workloads = "tcp_subscriptions", TCP_SUBSCRIPTIONS
    elif durable_reconnect:
        prefix, workloads = "tcp_store_reconnect", TCP_STORE_RECONNECT
    elif server_transactions:
        prefix, workloads = "server_transactions", SERVER_TRANSACTIONS
    elif server_retained:
        prefix, workloads = "server_retained", SERVER_RETAINED
    elif server_checkpoint:
        prefix, workloads = "server_checkpoint", SERVER_CHECKPOINT
    elif server_auth:
        prefix, workloads = "server_auth", SERVER_AUTH
    elif server or server_tls:
        prefix, workloads = "tcp_server", TCP_SERVER
    reference = "tcp_store" if durable_reconnect else ("tcp_server" if server_auth else prefix)
    args = [work / f"{prefix}_workload.xl", work / f"{reference}_reference.c", work / "reference.c",
            "--inc-path", work, "--inc-path", package / "include"]
    if continuity:
        args += [PACKAGE / "test/store_continuity_peer.c", "--inc-path", PACKAGE / "test"]
    artifact = out / ("bench.exe" if os.name == "nt" else "bench")
    inputs = out / "inputs.json"
    run([xl, "build", *args, "--native-linkage", "static", "--input-report", inputs, "-o", artifact], out, env)
    linked = json.loads(inputs.read_bytes())
    paths = {Path(item["path"]).resolve() for item in linked["files"]}
    if not linked["complete"] or linked.get("XLANG_PACKAGE_PATH") or archive not in paths:
        raise ValueError("standalone benchmark missed the declared archive")
    result = {"compilerSha256": sha256(xl), "upstreamSha256": sha256(package / "vendor/xmqtt.h"),
              "providerHashes": {item.name: sha256(item) for item in (shared, archive)},
              "aotInputReportSha256": sha256(inputs), "aotBinarySha256": sha256(artifact)}
    aot = [artifact]
    jit = [xl, "run", *args, "--native-linkage", "dynamic"]
    if checkpoint_callbacks:
        aot.append("callbacks")
        jit.extend(["--", "callbacks"])
    if server_tls:
        aot.append("tls")
        jit.extend(["--", "tls"])
    modes = (("staticAot", aot),) if static_only else (("staticAot", aot), ("dynamicJit", jit))
    for key, command in modes:
        output = run(command, out, env)
        (out / f"{key}.log").write_text(output + "\n", encoding="utf-8", newline="\n")
        result[key] = samples(output, workloads)
        print(key, {workload: {mode: round(row["medianNs"]) for mode, row in pair.items()}
                    for workload, pair in result[key].items()}, flush=True)
    (out / "bench.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--continuity", action="store_true", help="measure Session restore and offline checkpoints")
    mode.add_argument("--writer", action="store_true", help="measure the hosted semantic writer")
    mode.add_argument("--online-checkpoint", action="store_true", help="measure the hosted online checkpoint")
    mode.add_argument("--checkpoint-callbacks", action="store_true", help="measure custom Apply with the same online selector")
    mode.add_argument("--tcp-client", action="store_true", help="measure Client cold and warm paths against the same TCP peer")
    mode.add_argument("--tcp-store", action="store_true", help="compare durable OPEN, QoS 1 and END against handwritten C")
    mode.add_argument("--tcp-dial", action="store_true", help="compare hostname and ordered-endpoint setup against handwritten C")
    mode.add_argument("--tcp-auth", action="store_true", help="compare a native TCP challenge exchange and repeated reauthentication")
    mode.add_argument("--tcp-tls", action="store_true", help="compare verified TLS setup, QoS 1 and physical retirement")
    mode.add_argument("--tcp-ws", action="store_true", help="compare WS URI setup, HTTP Upgrade, QoS 1 and retirement")
    mode.add_argument("--tcp-reconnect", action="store_true", help="compare native Reconnect, lease operations and physical retirement")
    mode.add_argument("--subscriptions", action="store_true", help="compare initial subscription groups, exact lookup, offline admission and retirement")
    mode.add_argument("--durable-reconnect", action="store_true", help="compare session transfer, durable OPEN/END and replay of a stored publish")
    mode.add_argument("--server", action="store_true", help="compare TCP broker startup, policy, routing, snapshots and retirement")
    mode.add_argument("--server-tls", action="store_true", help="compare the native TLS broker with a verified TLS workload")
    mode.add_argument("--server-auth", action="store_true", help="compare native broker AUTH, online reauthentication and retirement")
    parser.add_argument("--static-only", action="store_true", help="measure independent static AOT only")
    mode.add_argument("--server-checkpoint", action="store_true", help="compare native broker snapshot restoration and traversal")
    mode.add_argument("--server-retained", action="store_true", help="compare retained commit setup, synchronous ACK and cross-thread completion")
    mode.add_argument("--server-transactions", action="store_true", help="compare native session commit and typed filter visits")
    args = parser.parse_args()
    run_standalone(bench, args.xl.resolve(), args.out, args.continuity, args.writer, args.online_checkpoint,
                   args.checkpoint_callbacks, args.tcp_client, args.static_only, args.tcp_store, args.tcp_dial,
                   args.tcp_auth, args.tcp_tls, args.tcp_ws, args.tcp_reconnect, args.subscriptions,
                   args.durable_reconnect, args.server, args.server_tls, args.server_auth,
                   args.server_checkpoint, args.server_retained, args.server_transactions)
