"""Qualify the xmqtt native variants against real worker and journal workloads."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from check_xjwt import binary_imports, run, sha256
from check_xmqtt_wire import CASES, CODEC_CASES, IMAGE_CASES, JOURNAL_CASES, NEGOTIATION_CASES, PACKAGE, PROPERTY_CASES, SESSION_CASES


WORKER_OUTPUT = "xmqtt native worker dispatch and retirement passed"
TYPED_OUTPUT = "xmqtt typed worker transfer, bounded admission, and result lifetime passed"
FAULT_OUTPUT = "xmqtt typed worker cancellation, expiry, and allocation rollback passed"
WORKER_EXAMPLES = {
    "append_with_a_journal_worker.xl": "committed 1 11",
    "release_journal_result_credit.xl": "retained result count 1\nreleased result count 0",
}
STORE_WRITER_OUTPUT = "xmqtt live writer transfer, commit, read and replay passed"
STORE_WRITER_FAULTS = "xmqtt live writer allocation rollback, cancellation and expiry passed"
ONLINE_OUTPUT = "xmqtt online checkpoint publication, FIFO and restart passed"
ONLINE_FAULTS = "xmqtt online checkpoint cancellation, timeout and OOM rollback passed"
ONLINE_DEMO = "published generation 2\nreopened generation 2"
CALLBACK_OUTPUT = "xmqtt checkpoint callbacks prepare, select and expire passed"
CALLBACK_FAULTS = "xmqtt checkpoint callbacks cancel, retire and preserve failures passed"
CALLBACK_DEMO = "checkpoint skipped at generation 1"
ENGINE_IMPORTS = {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"}
REGRESSION_CASES = CASES | PROPERTY_CASES | CODEC_CASES | NEGOTIATION_CASES | SESSION_CASES | IMAGE_CASES | JOURNAL_CASES


def check(xl, out, timeout, store_writer=False, online_checkpoint=False, checkpoint_callbacks=False):
    out.mkdir(parents=True, exist_ok=False)
    package = xl.parent / "extlibs/xmqtt"
    manifest_path = package / "xlang.package.json"
    manifest = json.loads(manifest_path.read_bytes())
    native = manifest["native"]
    variant_manifest = package / native["variants"]["static"]
    static = json.loads(variant_manifest.read_bytes())
    binary = package / manifest["links"][0]
    archive = (variant_manifest.parent / static["links"][0]).resolve()
    if (native["linkage"] != "dynamic" or not native["singleton"] or binary.name != native["loadName"]
            or sha256(binary) != native["sha256"] or sha256(archive) != static["native"]["sha256"]
            or static["native"]["linkage"] != "static" or not archive.read_bytes().startswith(b"!<arch>\n")):
        raise ValueError("the paths and hashes do not identify the matched xmqtt native variants")

    windows = os.name == "nt"
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    run_command = partial(run, timeout=timeout)
    if ENGINE_IMPORTS.intersection(name.lower() for name in binary_imports(binary, out, env, run_command)):
        raise ValueError("the shared provider imports a second language engine")
    test = PACKAGE / "test/native_worker_contract.xl"
    peer = PACKAGE / "test/worker_native_peer.c"
    includes = ["--inc-path", test.parent, "--inc-path", package / "include"]
    report = {"host": {path.name: sha256(path) for path in (xl, xl.parent / ("xl.dll" if windows else "libxl.so"),
              xl.parent / ("xlc.dll" if windows else "libxlc.so"))},
              "compilerVersion": run_command([xl, "--version"], out, env),
              "sharedSha256": sha256(binary), "staticSha256": sha256(archive),
              "jit": {}, "aot": {}, "sharedConsumers": {}, "journalRegression": {}}
    for mode in ("auto", "dynamic"):
        run_command([xl, "run", test, peer, *includes, "--native-linkage", mode], out, env, WORKER_OUTPUT)
        report["jit"][mode] = WORKER_OUTPUT
    reject = subprocess.run([str(part) for part in [xl, "run", test, peer, *includes, "--native-linkage", "static"]],
                            cwd=out, env=env, capture_output=True, text=True, encoding="utf-8", errors="replace",
                            timeout=timeout)
    failure = (reject.stdout + reject.stderr).strip()
    if not reject.returncode or ("TLS" not in failure and "COFF section-relative" not in failure):
        raise ValueError(f"static JIT did not reject the thread-local input at the loader boundary: {failure}")
    report["jit"]["static"] = {"exitCode": reject.returncode, "diagnostic": failure}
    print("worker JIT: auto/dynamic passed, static TLS refused", flush=True)
    rebind = PACKAGE / "test/native_worker_bind_contract.xl"
    bind_peer = PACKAGE / "test/worker_bind_peer.c"
    report["hostContract"] = run_command([xl, "run", rebind, peer, bind_peer, *includes, "--native-linkage", "dynamic"],
                                         out, env, "xmqtt native ABI refusal and intact original worker passed")
    print("worker provider rejected an incompatible layout, missing symbol and alternate host", flush=True)
    typed = PACKAGE / "test/journal_worker_contract.xl"
    faults = PACKAGE / "test/journal_worker_failures.xl"
    gate = PACKAGE / "test/worker_gate.c"
    typed_results = {"jit": {}, "aot": {}, "sharedConsumers": {}, "examples": {}}
    report["typedWorker"] = typed_results
    for mode in ("auto", "dynamic"):
        typed_results["jit"][mode] = {
            "contract": run_command([xl, "run", typed, "--native-linkage", mode], out, env, TYPED_OUTPUT),
            "faults": run_command([xl, "run", faults, gate, *includes, "--native-linkage", mode], out, env, FAULT_OUTPUT),
        }
    for name, expected in WORKER_EXAMPLES.items():
        typed_results["examples"][name] = run_command([xl, "run", package / "examples" / name], out, env, expected)
    print("typed worker and both teaching examples passed in JIT", flush=True)

    # Read the actual build receipt and the platform imports to distinguish
    # a statically embedded provider from a coincidentally available DLL/DSO.
    def build(mode, source, folder, shared=False, helpers=(peer,)):
        folder.mkdir()
        artifact = folder / (("worker.dll" if windows else "libworker.so") if shared else ("worker.exe" if windows else "worker"))
        inputs = folder / "inputs.json"
        run_command([xl, "build", source, *helpers, *includes, "--native-linkage", mode,
                     *(["--shared"] if shared else []), "-o", artifact, "--input-report", inputs], folder, env)
        linked = json.loads(inputs.read_bytes())
        paths = {Path(item["path"]).resolve() for item in linked["files"]}
        selected = binary if mode == "dynamic" else archive
        if not linked["complete"] or linked.get("XLANG_PACKAGE_PATH") or selected not in paths:
            raise ValueError(f"{mode} did not build with the expected matched provider")
        imports = binary_imports(artifact, folder, env, run_command)
        if ENGINE_IMPORTS.intersection(name.lower() for name in imports) or (binary.name in imports) != (mode == "dynamic"):
            raise ValueError(f"{mode} has unexpected imported libraries: {imports}")
        execute_env = dict(env)
        if mode == "dynamic":
            shutil.copy2(binary, folder / binary.name)
            if not windows:
                execute_env["LD_LIBRARY_PATH"] = str(folder)
        return artifact, execute_env, {"sha256": sha256(artifact), "inputReportSha256": sha256(inputs),
                                       "nativeImports": imports, "providerSha256": sha256(selected)}

    for mode in ("auto", "static", "dynamic"):
        folder = out / f"aot-{mode}"
        artifact, execute_env, result = build(mode, test, folder)
        result["stdout"] = run_command([artifact], folder, execute_env, WORKER_OUTPUT)
        report["aot"][mode] = result
        print(f"worker standalone AOT {mode} passed", flush=True)
        for key, source, helpers, expected in (("contract", typed, (), TYPED_OUTPUT),
                                                ("faults", faults, (gate,), FAULT_OUTPUT)):
            artifact, execute_env, result = build(mode, source, out / f"typed-{key}-aot-{mode}", helpers=helpers)
            result["stdout"] = run_command([artifact], artifact.parent, execute_env, expected)
            typed_results["aot"].setdefault(mode, {})[key] = result
        print(f"typed worker standalone AOT {mode} passed", flush=True)

    shared_input = out / "worker_export.xl"
    shared_input.write_text(test.read_text(encoding="utf-8").replace(
        "func main(...) as int", 'export "xmqtt_check_native_worker" func check() as c_int').replace(
        "    return 0\n", "    return c_int(0)\n"), encoding="utf-8", newline="\n")
    host = out / "host.py"
    host.write_text("""\
import ctypes
import sys

module = ctypes.CDLL(sys.argv[1])
exercise = module.xmqtt_check_native_worker
exercise.argtypes = []
exercise.restype = ctypes.c_int
assert exercise() == 0
retire = module.xl_script_module_unit_checked
retire.argtypes = []
retire.restype = ctypes.c_int
assert retire() == 1
""", encoding="utf-8", newline="\n")
    typed_input = out / "typed_worker_export.xl"
    typed_input.write_text(typed.read_text(encoding="utf-8").replace(
        "func main(...) as int", 'export "xmqtt_check_native_worker" func check() as c_int').replace(
        "    return 0\n", "    return c_int(0)\n"), encoding="utf-8", newline="\n")
    for mode in ("static", "dynamic"):
        folder = out / f"shared-{mode}"
        artifact, execute_env, result = build(mode, shared_input, folder, shared=True)
        result["stdout"] = run_command([sys.executable, "-B", host, artifact], folder, execute_env, WORKER_OUTPUT)
        report["sharedConsumers"][mode] = result
        print(f"worker downstream shared {mode} passed", flush=True)
        artifact, execute_env, result = build(mode, typed_input, out / f"typed-shared-{mode}", shared=True, helpers=())
        result["stdout"] = run_command([sys.executable, "-B", host, artifact], artifact.parent, execute_env, TYPED_OUTPUT)
        typed_results["sharedConsumers"][mode] = result
        print(f"typed worker downstream shared {mode} passed", flush=True)

    if store_writer:
        contract = PACKAGE / "test/store_writer_contract.xl"
        rollback = PACKAGE / "test/store_writer_allocation_failures.xl"
        writer_peer = PACKAGE / "test/store_writer_peer.c"
        demo = package / "examples/commit_a_typed_inbox_batch.xl"
        source_demo = PACKAGE / "hosted/examples" / demo.name
        if demo.read_bytes() != source_demo.read_bytes():
            raise ValueError("the staged writer example differs from its source")
        writer_report = {"jit": {}, "aot": {}, "sharedConsumers": {}, "example": {}}
        report["storeWriter"] = writer_report
        for key, source, helpers, expected in (("contract", contract, (writer_peer,), STORE_WRITER_OUTPUT),
                                                ("faults", rollback, (writer_peer, gate), STORE_WRITER_FAULTS)):
            writer_report["jit"][key] = {
                mode: run_command([xl, "run", source, *helpers, *includes, "--native-linkage", mode], out, env, expected)
                for mode in ("auto", "dynamic")
            }
            writer_report["aot"][key] = {}
            for mode in ("auto", "static", "dynamic"):
                artifact, run_env, result = build(mode, source, out / f"writer-{key}-aot-{mode}", helpers=helpers)
                result["stdout"] = run_command([artifact], artifact.parent, run_env, expected)
                writer_report["aot"][key][mode] = result
            print(f"live writer {key} passed both JIT and all standalone AOT modes", flush=True)
        expected_v5 = "committed batch 1\npending deliveries 1 wire bytes 9"
        expected_v311 = "committed batch 1\npending deliveries 1 wire bytes 8"
        writer_report["example"]["jit"] = {
            "5": run_command([xl, "run", demo], out, env, expected_v5),
            "311": run_command([xl, "run", demo, "--", "311"], out, env, expected_v311),
        }
        for mode in ("static", "dynamic"):
            artifact, run_env, result = build(mode, demo, out / f"writer-demo-{mode}", helpers=())
            result["MQTT5"] = run_command([artifact], artifact.parent, run_env, expected_v5)
            result["MQTT311"] = run_command([artifact, "311"], artifact.parent, run_env, expected_v311)
            writer_report["example"][mode] = result
        writer_input = out / "store_writer_export.xl"
        writer_input.write_text(contract.read_text(encoding="utf-8").replace(
            "func main(...) as int", 'export "xmqtt_check_native_worker" func check() as c_int').replace(
            "    return 0\n", "    return c_int(0)\n"), encoding="utf-8", newline="\n")
        for mode in ("static", "dynamic"):
            artifact, run_env, result = build(mode, writer_input, out / f"writer-shared-{mode}", shared=True,
                                              helpers=(writer_peer,))
            result["stdout"] = run_command([sys.executable, "-B", host, artifact], artifact.parent, run_env,
                                           STORE_WRITER_OUTPUT)
            writer_report["sharedConsumers"][mode] = result
        print("live writer two-version example and downstream checked teardown passed", flush=True)

    if online_checkpoint:
        contract = PACKAGE / "test/store_online_checkpoint_contract.xl"
        faults = PACKAGE / "test/store_online_checkpoint_failures.xl"
        fault_peer = PACKAGE / "test/online_checkpoint_peer.c"
        demo = package / "examples/compact_a_running_store.xl"
        if demo.read_bytes() != (PACKAGE / "hosted/examples" / demo.name).read_bytes():
            raise ValueError("the staged online checkpoint example differs from its source")
        online = {"jit": {}, "aot": {}, "sharedConsumers": {}, "example": {}}
        report["onlineCheckpoint"] = online
        cases = (("contract", contract, (), ONLINE_OUTPUT), ("faults", faults, (gate, fault_peer), ONLINE_FAULTS))
        for key, source, helpers, expected in cases:
            online["jit"][key] = {
                mode: run_command([xl, "run", source, *helpers, *includes, "--native-linkage", mode], out, env, expected)
                for mode in ("auto", "dynamic")
            }
            online["aot"][key] = {}
            for mode in ("auto", "static", "dynamic"):
                artifact, run_env, result = build(mode, source, out / f"online-{key}-aot-{mode}", helpers=helpers)
                result["stdout"] = run_command([artifact], artifact.parent, run_env, expected)
                online["aot"][key][mode] = result
            print(f"online checkpoint {key} passed both JIT and all standalone AOT modes", flush=True)
        shared_input = out / "online_checkpoint_export.xl"
        shared_input.write_text(contract.read_text(encoding="utf-8").replace(
            "func main(...) as int", 'export "xmqtt_check_native_worker" func check() as c_int').replace(
            "    return 0\n", "    return c_int(0)\n"), encoding="utf-8", newline="\n")
        online["example"]["jit"] = run_command([xl, "run", demo], out, env, ONLINE_DEMO)
        for mode in ("static", "dynamic"):
            artifact, run_env, result = build(mode, demo, out / f"online-demo-{mode}", helpers=())
            result["stdout"] = run_command([artifact], artifact.parent, run_env, ONLINE_DEMO)
            online["example"][mode] = result
            artifact, run_env, result = build(mode, shared_input, out / f"online-shared-{mode}", shared=True, helpers=())
            result["stdout"] = run_command([sys.executable, "-B", host, artifact], artifact.parent, run_env, ONLINE_OUTPUT)
            online["sharedConsumers"][mode] = result
        print("online checkpoint example and downstream checked teardown passed", flush=True)

    if checkpoint_callbacks:
        contract = PACKAGE / "test/store_checkpoint_callbacks_contract.xl"
        faults = PACKAGE / "test/store_checkpoint_callbacks_failures.xl"
        demo = package / "examples/measure_a_live_checkpoint.xl"
        if demo.read_bytes() != (PACKAGE / "hosted/examples" / demo.name).read_bytes():
            raise ValueError("the staged checkpoint callback example differs from its source")
        result = {"jit": {}, "aot": {}, "sharedConsumers": {}, "example": {}}
        report["checkpointCallbacks"] = result
        cases = (("contract", contract, (), CALLBACK_OUTPUT),
                 ("faults", faults, (gate, PACKAGE / "test/online_checkpoint_peer.c"), CALLBACK_FAULTS))
        for key, source, helpers, expected in cases:
            result["jit"][key] = {
                mode: run_command([xl, "run", source, *helpers, *includes, "--native-linkage", mode], out, env, expected)
                for mode in ("auto", "dynamic")
            }
            result["aot"][key] = {}
            for mode in ("auto", "static", "dynamic"):
                artifact, run_env, evidence = build(mode, source, out / f"callbacks-{key}-aot-{mode}", helpers=helpers)
                evidence["stdout"] = run_command([artifact], artifact.parent, run_env, expected)
                result["aot"][key][mode] = evidence
            print(f"checkpoint callbacks {key} passed JIT and standalone AOT", flush=True)
        export = out / "store_checkpoint_callbacks_export.xl"
        export.write_text(contract.read_text(encoding="utf-8").replace(
            "func main(...) as int", 'export "xmqtt_check_native_worker" func check() as c_int').replace(
            "    return 0\n", "    return c_int(0)\n"), encoding="utf-8", newline="\n")
        result["example"]["jit"] = run_command([xl, "run", demo], out, env, CALLBACK_DEMO)
        for mode in ("static", "dynamic"):
            artifact, run_env, evidence = build(mode, demo, out / f"callbacks-demo-{mode}", helpers=())
            evidence["stdout"] = run_command([artifact], artifact.parent, run_env, CALLBACK_DEMO)
            result["example"][mode] = evidence
            artifact, run_env, evidence = build(mode, export, out / f"callbacks-shared-{mode}", shared=True, helpers=())
            evidence["stdout"] = run_command([sys.executable, "-B", host, artifact], artifact.parent, run_env, CALLBACK_OUTPUT)
            result["sharedConsumers"][mode] = evidence
        print("checkpoint callback example and downstream checked teardown passed", flush=True)

    for name, expected in REGRESSION_CASES.items():
        program = PACKAGE / "test" / f"{name}.xl"
        report["journalRegression"][name] = run_command([xl, "run", program], out, env, expected)
        print(f"existing JIT contract {name} passed", flush=True)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=120)
    parser.add_argument("--store-writer", action="store_true", help="also qualify the hosted live semantic writer")
    parser.add_argument("--online-checkpoint", action="store_true", help="also qualify online checkpoint publication")
    parser.add_argument("--checkpoint-callbacks", action="store_true", help="also qualify custom checkpoint callbacks")
    args = parser.parse_args()
    try:
        out = args.out.resolve()
        result = check(args.xl.resolve(), out, args.timeout, args.store_writer, args.online_checkpoint,
                       args.checkpoint_callbacks)
        report = out / "checks.json"
        report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(report)
    except (OSError, KeyError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xmqtt native variants failed: {error}\n")


if __name__ == "__main__":
    main()
