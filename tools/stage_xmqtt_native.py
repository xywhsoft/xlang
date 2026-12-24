"""Build matched native xmqtt providers with OS-loader thread-local storage."""

import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from check_xjwt import ROOT, run, sha256
from check_xrt_package_inputs import member
from xrt_native_archive import native_archive
from stage_xjwt_dynamic import exports_from_binary, write_text, xrt_imports
from xrt_gcov import add_gcov_option, compile_flags, link_flags
from stage_xrt_source_package import stage, tls_server_role_header


HOSTED = ROOT / "lib/bindings/xmqtt/hosted"
HOSTED_MODULES = ("XRT_MODULE_TASK_POOL", "XRT_MODULE_COND", "XRT_MODULE_NET_TCP_RETIRE", "XRT_MODULE_FUTURE",
                  "XRT_MODULE_NET_TCP_DIAL", "XRT_MODULE_TLS_STREAM_WRITE_PROGRESS", "XRT_MODULE_TLS_CLIENT_AUTH",
                  "XRT_MODULE_TLS_CLIENT_RESUME", "XRT_MODULE_TLS_SERVER", "XRT_MODULE_TLS_STREAM_RETIRE",
                  "XRT_MODULE_TLS_RECORD_AES", "XRT_MODULE_TLS_RECORD_CHACHA",
                  "XRT_MODULE_TLS_SCHEDULE_SHA256", "XRT_MODULE_TLS_SCHEDULE_SHA384",
                  "XRT_MODULE_TLS_KEY_EXCHANGE_X25519", "XRT_MODULE_TLS_KEY_EXCHANGE_P256",
                  "XRT_MODULE_TLS_KEY_EXCHANGE_P384", "XRT_MODULE_HTTP_TARGET", "XRT_MODULE_WEBSOCKET_UPGRADE",
                  "XRT_MODULE_WEBSOCKET_STREAM_WRITE_PROGRESS", "XRT_MODULE_WEBSOCKET_STREAM_RETIRE",
                  "XRT_MODULE_WEBSOCKET_STREAM_REF", "XRT_MODULE_WEBSOCKET_UPGRADE_STREAM",
                  # Standard WebSocket Upgrade also enables permessage-deflate.
                  "XRT_MODULE_WEBSOCKET_STREAM_DEFLATE", "XRT_MODULE_HTTP1_TLS",
                  "XRT_MODULE_WEBSOCKET_STREAM_TLS_WRITE_PROGRESS", "XRT_MODULE_WEBSOCKET_STREAM_TLS_TICKET",
                  "XRT_MODULE_MAP", "XRT_MODULE_AVL", "XRT_MODULE_RWLOCK", "XRT_MODULE_HASH_KEYED", "XRT_MODULE_RANDOM_SECURE")


def set_manifest(path, value):
    write_text(path, json.dumps(value, indent=2) + "\n")


def write_tls_server_role(package, sdk):
    declarations, inputs = tls_server_role_header(sdk, "XL6_XMQTT_TLS_SERVER_ROLE_H")
    header = package / "include/xmqtt_tls_server_role.h"
    write_text(header, declarations)
    return {"inputSha256": inputs, "generatedHeaderSha256": sha256(header)}


def native_header(source):
    """Enable hosted APIs only in the native consumer header."""
    marker = "#define XMQTT_MODULE_XMQTT_JOURNAL\n"
    if source.count(marker) != 1 or "#define XMQTT_MODULE_XMQTT_JOURNAL_WORKER" in source:
        raise ValueError("expected a single source-only MQTT journal definition")
    return source.replace(
        marker,
        "#define XMQTT_MODULE_XMQTT_JOURNAL\n#define XMQTT_MODULE_XMQTT_JOURNAL_WORKER\n"
        "#define XMQTT_MODULE_XMQTT_STORE_WRITE\n#define XMQTT_MODULE_XMQTT_STORE_CHECKPOINT_ONLINE\n"
        "#define XMQTT_MODULE_XMQTT_CLIENT_STORE\n#define XMQTT_MODULE_XMQTT_CLIENT_SESSION_DIAL\n"
        "#define XMQTT_MODULE_XMQTT_CLIENT_AUTH\n#define XMQTT_MODULE_XMQTT_CLIENT_SESSION_TLS\n"
        "#define XMQTT_MODULE_XMQTT_CLIENT_STORE_TLS\n#define XMQTT_MODULE_XMQTT_CLIENT_TLS_RESUME\n"
        "#define XMQTT_MODULE_XMQTT_CLIENT_WS_URI_TLS\n#define XMQTT_MODULE_XMQTT_CLIENT_STORE_WS\n"
        "#define XMQTT_MODULE_XMQTT_CLIENT_WS_TLS_RESUME\n#define XMQTT_MODULE_XMQTT_RECONNECT\n"
        "#define XMQTT_MODULE_XMQTT_RECONNECT_SUBSCRIPTIONS\n#define XMQTT_MODULE_XMQTT_RECONNECT_STORE\n"
        "#define XMQTT_MODULE_XMQTT_SERVER\n#define XMQTT_MODULE_XMQTT_SERVER_TLS\n#define XMQTT_MODULE_XMQTT_SERVER_AUTH\n#define XMQTT_MODULE_XMQTT_SERVER_STORE\n"
        "#define XMQTT_MODULE_XMQTT_SERVER_RETAINED_COMMIT\n#define XMQTT_MODULE_XMQTT_SERVER_WS_TLS\n")


def check_native_header(package):
    """Reject a source overlay before TCC encounters hosted types such as xmqttcommitstatus."""
    key = "include/xlang_xmqtt.h"
    expected = native_header((HOSTED.parent / key).read_text(encoding="utf-8"))
    if member(package, key).read_text(encoding="utf-8") != expected:
        raise ValueError("xmqtt native include/xlang_xmqtt.h differs from the staged header. "
                         "Rebuild the full native package with stage_xmqtt_native.py.")


def build_variants(package, sdk, work, static_clang=None, *, gcov=False):
    manifest_path = package / "xlang.package.json"
    manifest = json.loads(manifest_path.read_bytes())
    runtime = manifest["artifact"]
    runtime["xrtModules"] += list(HOSTED_MODULES)
    runtime["runtimeSymbols"] += ["xl6ExecutionResourceEnterV1", "xl6ExecutionResourceLeaveV1",
                                  "xl6ExecutionResourceRetainV1", "xl6ExecutionResourceReleaseV1",
                                  "xl6NetEngineHandlePolicyV1Get", "xl6NetAddressHandlePolicyV1Get",
                                  "xl6NetAddressListHandlePolicyV1Get", "xl6NetResolverHandlePolicyV1Get",
                                  "xl6ForeignNetClientVisitV1", "xl6TlsIdentityHandlePolicyV1Get",
                                  "xl6TlsServerContextHandlePolicyV1Get", "xl6TlsStreamOptionsHandlePolicyV1Get"]
    header = package / "include/xlang_xmqtt.h"
    write_text(header, native_header(header.read_text(encoding="utf-8")))
    examples = json.loads((package / "vendor/checkpoint-examples.json").read_bytes())
    pinned = json.loads((package / "upstream.json").read_bytes())
    if examples["revision"] != pinned["revision"] or set(examples["files"]) != {"journal_slot.h", "store_compact_online.h"}:
        raise ValueError("checkpoint selector examples differ from the pinned package revision")
    for name, item in examples["files"].items():
        if sha256(package / "vendor" / name) != item["sha256"]:
            raise ValueError(f"checkpoint selector source differs from the pin: {name}")
    for directory, names in (("xmqtt", ("journal.h", "store_checkpoint_online.h")),
                             ("xrt", ("crc32.h", "memory.h"))):
        includes = package / "include" / directory
        includes.mkdir()
        for name in names:
            write_text(includes / name, '#include "../xlang_xmqtt.h"\n')
    tls_server_role = write_tls_server_role(package, sdk)
    sdk_sha = sha256(sdk / "xrt.h")
    write_text(package / "include/xmqtt_host_header_sha.h", f'#define XMQTT_HOST_HEADER_SHA256 "{sdk_sha}"\n')
    shutil.copy2(HOSTED / "xmqtt_native_host.h", package / "include/xmqtt_native_host.h")
    shutil.copy2(HOSTED / "bootstrap.c", package / "native/host_bootstrap.c")
    shutil.copy2(HOSTED / "bootstrap.xl", package / "src/host_bootstrap.xl")
    shutil.copytree(HOSTED / "examples", package / "examples", dirs_exist_ok=True)
    readme = package / "README.md"
    write_text(readme, readme.read_text(encoding="utf8").replace("](hosted/examples/", "](examples/"))
    shutil.copy2(ROOT / "examples/learn/stdlib/21-tls/tls_lesson_identity.xl",
                 package / "examples/tls_lesson_identity.xl")

    env = dict(os.environ)
    windows = os.name == "nt"
    platform = "win_x64" if windows else "linux_x64"
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections"]
    if not windows:
        flags.append("-fPIC")
    flags += [*(f"-D{module}" for module in runtime["xrtModules"]),
              "-I", sdk, "-I", package / "include", "-I", package / "native", "-I", work]
    entry = package / "native/xmqtt.c"
    direct = work / "xmqtt-direct.o"
    direct_cc = ["gcc"]
    if static_clang:
        if not windows:
            raise ValueError("--static-clang targets Windows x64 only")
        # Some MinGW GCC builds implement _Thread_local through libgcc.
        # TinyCC can link PE TLS directly, without a private emutls runtime.
        sysroot = run(["gcc", "-print-sysroot"], work, env).strip()
        if not sysroot or not Path(sysroot).is_dir():
            sysroot = Path(shutil.which("gcc")).resolve().parent.parent
        direct_cc = [static_clang, "--target=x86_64-w64-windows-gnu", f"--sysroot={sysroot}", "-fno-emulated-tls"]
    # Clang's individually sectioned local constants all use .rdata with
    # NODUPLICATES and no external key. Keep function GC, but group those
    # constants so the COFF reader does not conflate their identities.
    direct_flags = [flag for flag in flags if not (static_clang and flag == "-fdata-sections")]
    if not windows:
        direct_flags.append("-ftls-model=initial-exec")
    run([*direct_cc, *direct_flags, "-c", entry, "-o", direct], work, env)
    if windows:
        unresolved = run(["nm", "-u", direct], work, env).split()
        if "__emutls_get_address" in unresolved:
            raise ValueError("MinGW emitted emulated TLS for the static worker. Use a native PE TLS GCC "
                             "or pass --static-clang PATH_TO_CLANG_EXE")
        if "_tls_index" not in unresolved:
            raise ValueError("the static worker lacks a Windows TLS index")
    providers = (ROOT / "src/runtime/xl6_host_xrt_symbols.h").read_text(encoding="utf-8")
    allowed = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", providers, re.M))
    imports = xrt_imports(direct, work, env)
    if missing := sorted(set(imports) - allowed):
        raise ValueError("the resident XRT resolver lacks " + ", ".join(missing))
    if not {"xrtTrySwapErrorTake", "xrtTaskSubmit", "xrtCalloc", "xrtFree"}.issubset(imports):
        raise ValueError("the object lost its host task, diagnostic or allocator dependencies")

    write_text(work / "xmqtt_host_slots.inc", "".join(f"XMQTT_HOST_SLOT({name})\n" for name in imports))
    write_text(work / "xmqtt_host_redirects.h", "".join(f"#undef {name}\n#define {name} (*host_{name})\n" for name in imports))
    hosted = work / "xmqtt-hosted.o"
    run(["gcc", *flags, *compile_flags(gcov), "-c", HOSTED / "provider.c", "-o", hosted], work, env)
    if xrt_imports(hosted, work, env):
        raise ValueError("the shared provider still imports a separate XRT")
    symbols = run(["nm", "-g", "--defined-only", direct], work, env)
    # Cross-module journal probes are declared only in an upstream internal
    # header. Keep them private to the native artifact.
    exports = sorted(set(re.findall(r"^\w+\s+T\s+(xmqtt(?!Internal)\w+)$", symbols, re.M))
                     - {"xmqttJournalReplayStart", "xmqttJournalCheckpointLimit", "xmqttJournalWriteStart",
                        "xmqttJournalReplayTransactionLimit"})
    new_exports = {"xmqttStoreDeltaConfigInit", "xmqttStoreDeltaSize", "xmqttStoreDeltaWrite", "xmqttStoreDeltaRead",
                   "xmqttStoreStateConfigInit", "xmqttStoreStateRecover", "xmqttStoreStateInfo",
                   "xmqttStoreStateView", "xmqttStoreStateDestroy", "xmqttStoreSessionConfigInit",
                   "xmqttStoreSessionRestore", "xmqttStoreSessionRestoreAssigned", "xmqttStoreCheckpointRecover",
                   "xmqttStoreCheckpointWrite", "xmqttStoreCheckpointDestroy", "xmqttStoreWriteConfigInit",
                   "xmqttStoreWriteCreate", "xmqttStoreWriteAppendAsync", "xmqttStoreWriteInfo", "xmqttStoreWriteRead",
                   "xmqttStoreWriteClose", "xmqttStoreWriteWaitFor", "xmqttStoreWriteDestroy",
                   "xmqttStoreWriteCheckpointAsync", "xmqttStoreCheckpointMeasure", "xmqttStoreCheckpointStage",
                   "xmqttStoreCheckpointPublish", "xmqttClientConfigInit", "xmqttClientConnect", "xmqttClientReady",
                   "xmqttClientPublishAsync", "xmqttClientPublish", "xmqttClientSubscribeAsync", "xmqttClientSubscribe",
                   "xmqttClientUnsubscribeAsync", "xmqttClientUnsubscribe", "xmqttClientDisconnectAsync",
                   "xmqttClientDisconnect", "xmqttClientTakeMessage", "xmqttMessagePacket", "xmqttMessageRetain",
                   "xmqttMessageRelease", "xmqttClientInfo", "xmqttClientClose", "xmqttClientPollRetired",
                   "xmqttClientWaitFor", "xmqttClientDestroy", "xmqttClientConnectSession",
                   "xmqttClientConnectStore", "xmqttClientStoreOutcome", "xmqttClientDialConfigInit",
                   "xmqttClientDial", "xmqttClientDialAddresses", "xmqttClientDialSession", "xmqttClientDialAddressesSession",
                   "xmqttClientDialStore", "xmqttClientDialAddressesStore", "xmqttAuthConfigInit",
                   "xmqttClientConnectAuth", "xmqttClientConnectSessionAuth", "xmqttClientConnectStoreAuth",
                   "xmqttClientDialAuth", "xmqttClientDialSessionAuth", "xmqttClientDialStoreAuth",
                   "xmqttClientDialAddressesAuth", "xmqttClientDialAddressesSessionAuth", "xmqttClientDialAddressesStoreAuth",
                   "xmqttClientTakeAuth", "xmqttAuthPhase", "xmqttAuthMessage", "xmqttAuthRelease", "xmqttAuthRespond",
                   "xmqttAuthComplete", "xmqttClientReauthenticate", "xmqttClientReauthenticateAsync"}
    new_exports.update(f"xmqttClientTls{transport}{state}{auth}"
                       for transport in ("Connect", "Dial", "DialAddresses")
                       for state in ("", "Session", "Store") for auth in ("", "Auth"))
    new_exports.update(("xmqttClientTlsConfigInit", "xmqttClientTlsResumeInfo", "xmqttClientTlsTakeResume"))
    new_exports.update(f"xmqttClient{scheme}{factory}" for scheme in ("Ws", "Wss")
                       for factory in ("Connect", "Dial", "DialAddresses", "ConnectUri", "ConnectUriStore"))
    new_exports.update(("xmqttClientWsAttachTcp", "xmqttClientWsAttachTls", "xmqttClientWsConfigInit",
                        "xmqttClientWsConnectConfigInit", "xmqttClientWsConnectInfo", "xmqttWsUriParse"))
    new_exports.update(f"xmqttReconnect{suffix}" for suffix in
                       ("ConfigInit", "Create", "Acquire", "Release", "Info", "Close", "WaitFor", "Destroy"))
    new_exports.update(("xmqttSubscriptionsConfigInit", "xmqttReconnectSubscribeIntent", "xmqttReconnectUnsubscribeIntent",
                        "xmqttReconnectSubscriptionsInfo", "xmqttReconnectSubscriptionInfo"))
    new_exports.update(f"xmqttServer{suffix}" for suffix in ("ConfigInit", "Create", "Attach", "Info", "Close", "WaitFor", "Destroy"))
    new_exports.update(("xmqttServerAttachWs", "xmqttServerAttachWss", "xmqttServerAttachTls", "xmqttServerAuthConfigInit", "xmqttServerCreateAuth", "xmqttServerCreateAuthRequired"))
    new_exports.update((
        "xmqttServerVisitRetained", "xmqttServerRestoreRetained",
        "xmqttServerCloseForCheckpoint", "xmqttServerVisitSessions",
        "xmqttServerRestoreSessions", "xmqttServerSetSessionReset",
        "xmqttServerCompleteSessionReset", "xmqttServerSetSessionCommit",
        "xmqttServerCompleteSessionCommit", "xmqttServerSetSessionTransactions",
        "xmqttServerEnableOutboundTransactions", "xmqttServerEnableQos1Transactions",
        "xmqttServerEnableSubscriptionTransactions", "xmqttServerEnableSessionExpiryTransactions",
        "xmqttServerEnableWillTransactions", "xmqttServerVisitTransactionSubscriptions",
        "xmqttServerVisitTransactionRecipients", "xmqttServerSetRetainedCommit",
        "xmqttServerCompleteRetained", "xmqttServerEnableRetainedTransactions",
    ))
    if len(exports) != 228 or "xmqttJournalWorkerAppendAsync" not in exports or not new_exports.issubset(exports):
        raise ValueError("the staged MQTT native API differs from the audited 228 symbols")
    binary = package / "native" / ("xmqtt_native.dll" if windows else "libxmqtt_native.so")
    shared_exports = sorted([*exports, "xl6XmqttNativeBindV1"])
    stack_probe = []
    if windows:
        # GCC's large WS/URI frames require the Microsoft x64 probe even when
        # TinyCC, rather than GCC, links the final program from this archive.
        probe_source = package / "vendor/win_stack_probe.S"
        shutil.copy2(HOSTED / "win_stack_probe.S", probe_source)
        probe = work / "win_stack_probe.o"
        run(["gcc", "-DCHKSTK_MS=1", "-Wa,--no-pad-sections", "-c", probe_source, "-o", probe], work, env)
        probe_exports = run(["nm", "-g", "--defined-only", probe], work, env)
        if not re.search(r"^\w+\s+T\s+___chkstk_ms$", probe_exports, re.M):
            raise ValueError("the Windows stack probe has the wrong public symbol")
        stack_probe.append(probe)
        spec = work / "xmqtt.def"
        write_text(spec, f"LIBRARY {binary.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in shared_exports))
        link = [spec, "-Wl,--exclude-all-symbols"]
    else:
        spec = work / "xmqtt.map"
        write_text(spec, "{\n    global:\n" + "".join(f"        {name};\n" for name in shared_exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{binary.name}", f"-Wl,--version-script={spec}", "-Wl,-z,defs", "-lm"]
    run(["gcc", *link_flags(gcov), "-shared", hosted, *stack_probe, *link, "-o", binary], work, env)
    if exports_from_binary(binary, work, env) != shared_exports:
        raise ValueError("the shared object has an unexpected export table")

    runtime["cSources"].remove("native/xmqtt.c")
    runtime["cSources"] += ["native/journal_worker.c", "native/store_writer.c", "native/store_slot.c", "native/online_checkpoint.c",
                            "native/checkpoint_callbacks.c", "native/client.c", "native/client_result.c", "native/ws.c",
                            "native/reconnect.c", "native/reconnect_subscriptions.c", "native/server.c", "native/server_transactions.c"]
    runtime["xlSources"] += ["src/journal_worker.xl", "src/store_writer.xl", "src/store_slot.xl",
                             "src/online_checkpoint.xl", "src/client.xl", "src/reconnect.xl",
                             "src/reconnect_subscriptions.xl", "src/server.xl", "src/server_transactions.xl", "src/host_bootstrap.xl"]
    runtime["xlSources"].append("src/attach.xl")
    runtime["cSourceGroups"] = [{
        "source": "native/ws_handoff.c",
        "providedSymbols": ["xl6XmqttAttachWsTcp", "xl6XmqttAttachWsTls"],
        "requiredSymbols": ["xl6ForeignTcpHandoffV1", "xl6ForeignTlsHandoffV1"],
    }]
    static = deepcopy(manifest)
    static_dir = package / "native/static"
    static_dir.mkdir()
    archive = static_dir / "libxmqtt_native.a"
    native_archive(work, env, archive, direct, *stack_probe)
    shutil.copy2(HOSTED / "static_bootstrap.c", static_dir / "bootstrap.c")
    static_runtime = static["artifact"]
    static_runtime["cSources"] = [f"../../{path}" for path in runtime["cSources"]] + ["bootstrap.c"]
    for group in static_runtime["cSourceGroups"]:
        source = package / group["source"]
        shutil.copy2(source, static_dir / source.name)
        group["source"] = source.name
    static_runtime["includeDirs"] = ["../../include"]
    static_runtime["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    static["links"] = [f"./{archive.name}"]
    static["loadlibs"] = []
    static["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"], "sha256": sha256(archive)}
    static_path = static_dir / "xlang.package.json"
    set_manifest(static_path, static)

    runtime["cSources"].append("native/host_bootstrap.c")
    runtime["runtimeSymbols"].append("xl6HostXrtResolveV1")
    relative = binary.relative_to(package).as_posix()
    manifest["links"] = [relative]
    manifest["loadlibs"] = [relative]
    manifest["native"] = {
        "linkage": "dynamic", "singleton": True, "platform": platform, "loadName": binary.name,
        "version": manifest["version"], "sha256": sha256(binary),
        "variants": {"static": static_path.relative_to(package).as_posix()},
    }
    entry.unlink()
    set_manifest(manifest_path, manifest)
    if sdk_sha != sha256(sdk / "xrt.h"):
        raise ValueError("the SDK changed during native artifact build")
    return {
        "platform": platform, "cc": run(["gcc", "--version"], work, env).splitlines()[0],
        "staticCompiler": run([direct_cc[0], "--version"], work, env).splitlines()[0],
        "sdkXrtHeaderSha256": sdk_sha, "nativeXMqttImplementationSha256": sha256(package / "vendor/xmqtt.h"),
        "windowsStackProbe": {"sourceSha256": sha256(probe_source), "objectSha256": sha256(probe)} if windows else None,
        "hostImports": imports, "apiExports": exports, "sdkTlsServerRole": tls_server_role,
        "shared": {"file": relative, "sha256": sha256(binary), "manifestSha256": sha256(manifest_path)},
        "static": {"file": archive.relative_to(package).as_posix(), "sha256": sha256(archive),
                   "manifestSha256": sha256(static_path)},
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--package-root", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--static-clang", type=Path,
                        help="use Clang with native PE TLS for the Windows static archive")
    add_gcov_option(parser)
    args = parser.parse_args()
    sdk, root, work = (p.resolve() for p in (args.sdk, args.package_root, args.out))
    try:
        target = root / "xmqtt"
        if target.exists() or target.is_symlink():
            raise ValueError(f"use a fresh package slot: {target}")
        root.mkdir(parents=True, exist_ok=True)
        work.mkdir(parents=True, exist_ok=False)
        with TemporaryDirectory(prefix=".xmqtt-native-", dir=root) as directory:
            package = stage("xmqtt", Path(directory))
            report = build_variants(package, sdk, work, args.static_clang.resolve() if args.static_clang else None, gcov=args.gcov)
            if args.gcov:
                report["gcov"] = True
            package.rename(target)
        report_path = work / "build.json"
        set_manifest(report_path, report)
        print(report_path)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xmqtt native package failed: {error}\n")


if __name__ == "__main__":
    main()
