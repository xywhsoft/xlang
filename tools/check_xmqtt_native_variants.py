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
ENGINE_IMPORTS = {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"}
REGRESSION_CASES = CASES | PROPERTY_CASES | CODEC_CASES | NEGOTIATION_CASES | SESSION_CASES | IMAGE_CASES | JOURNAL_CASES


def check(xl, out, timeout):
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
    args = parser.parse_args()
    try:
        out = args.out.resolve()
        result = check(args.xl.resolve(), out, args.timeout)
        report = out / "checks.json"
        report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(report)
    except (OSError, KeyError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xmqtt native variants failed: {error}\n")


if __name__ == "__main__":
    main()
