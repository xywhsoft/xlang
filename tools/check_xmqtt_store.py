"""Qualify xmqtt typed store recovery in source and matched native packages."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import shutil
import sys

from check_xjwt import binary_imports, run, sha256
from check_xmqtt_wire import PACKAGE


PROGRAMS = {
    "store_delta_contract.xl": "xmqtt store delta exact batches and rollback passed",
    "store_state_contract.xl": "xmqtt store state recovery and all-or-nothing publication passed",
    "store_state_allocation_failures.xl": "xmqtt store recovery allocation failure prefixes passed",
    "encode_a_store_delta_batch.xl": "operations 2 encoded bytes 139\nexpiry seconds 60",
    "recover_an_inbox_after_expiry.xl": "incoming identities 0 pending deliveries 1\ndelivery key 1 wire bytes 9",
    "store_continuity_contract.xl": "xmqtt offline checkpoint and Session replay contract passed",
    "store_continuity_allocation_failures.xl": "xmqtt checkpoint and Session allocation rollback passed",
    "resume_a_journaled_qos2_publish.xl": "offline outgoing 1\nPUBREL 17 62020011",
    "write_an_offline_checkpoint.xl": "generation 2 transactions 2\npending deliveries 1 last key 1",
}
EXAMPLES = {"encode_a_store_delta_batch.xl", "recover_an_inbox_after_expiry.xl", "resume_a_journaled_qos2_publish.xl",
            "write_an_offline_checkpoint.xl"}
NATIVE_PEERS = {"store_state_allocation_failures.xl": "store_fault_peer.c",
                "store_continuity_allocation_failures.xl": "store_continuity_peer.c"}
ENGINE = {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"}


def check(xl, out, timeout):
    out.mkdir(parents=True, exist_ok=False)
    win = os.name == "nt"
    command = partial(run, timeout=timeout)
    native = xl.parent / "extlibs/xmqtt"
    manifest = json.loads((native / "xlang.package.json").read_bytes())
    static_manifest = native / manifest["native"]["variants"]["static"]
    static = json.loads(static_manifest.read_bytes())
    shared = (native / manifest["links"][0]).resolve()
    archive = (static_manifest.parent / static["links"][0]).resolve()
    if sha256(shared) != manifest["native"]["sha256"] or sha256(archive) != static["native"]["sha256"]:
        raise ValueError("native package hashes do not match the declared providers")
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    result = {"compiler": command([xl, "--version"], out, env), "compilerSha256": sha256(xl),
              "providers": {filename.name: sha256(filename) for filename in (shared, archive)}, "cases": {}}

    def build(name, source, args, mode, compile_env, library=False):
        folder = out / f"{name}-{mode}"
        folder.mkdir()
        if library:
            artifact = folder / ("test.dll" if win else "libtest.so")
        else:
            artifact = folder / ("test.exe" if win else "test")
        inputs = folder / "inputs.json"
        flags = ["--native-linkage", mode] if mode != "source" else []
        command([xl, "build", source, *args, *flags, *(["--shared"] if library else []), "--input-report", inputs,
                 "-o", artifact], folder, compile_env)
        linked = json.loads(inputs.read_bytes())
        paths = {Path(item["path"]).resolve() for item in linked["files"]}
        provider = {"source": PACKAGE / "native/xmqtt.c", "static": archive, "dynamic": shared}[mode]
        target = PACKAGE if mode == "source" else native
        required = {provider, target / "native/store_delta.c", target / "native/store_state.c", target / "native/store_session.c"}
        if not linked["complete"] or required - paths or (mode != "source" and linked.get("XLANG_PACKAGE_PATH")):
            raise ValueError(f"{name} did not build against the inspected inputs for {mode}: {required - paths}")
        imports = binary_imports(artifact, folder, env, command)
        if ENGINE.intersection(name.lower() for name in imports) or (shared.name in imports) != (mode == "dynamic"):
            raise ValueError(f"{name} {mode} has unexpected imports: {imports}")
        run_env = dict(env)
        if mode == "dynamic":
            shutil.copy2(shared, folder / shared.name)
            if not win:
                run_env["LD_LIBRARY_PATH"] = str(folder)
        evidence = {"sha256": sha256(artifact), "inputReportSha256": sha256(inputs), "imports": imports}
        return artifact, run_env, evidence

    source_env = dict(env, XLANG_PACKAGE_PATH=str(PACKAGE.parent))
    for name, expected in PROGRAMS.items():
        folder = "examples" if name in EXAMPLES else "test"
        source = PACKAGE / folder / name
        case = result["cases"][name] = {}
        for mode, compile_env in (("source", source_env), ("static", env), ("dynamic", env)):
            target = PACKAGE if mode == "source" else native
            entry = target / folder / name if folder == "examples" else source
            args = [source.parent / NATIVE_PEERS[name], "--inc-path", source.parent,
                    "--inc-path", target / "include"] if name in NATIVE_PEERS else []
            if folder == "examples" and entry.read_bytes() != source.read_bytes():
                raise ValueError(f"staged example bytes differ for {name}")
            artifact, run_env, evidence = build(source.stem, entry, args, mode, compile_env)
            evidence["stdout"] = command([artifact], artifact.parent, run_env, expected)
            if mode != "static":
                flags = [] if mode == "source" else ["--native-linkage", "dynamic"]
                evidence["jit"] = command([xl, "run", entry, *args, *flags], out, compile_env, expected)
            case[mode] = evidence
        print(name, "source JIT/AOT, native JIT and static/dynamic AOT passed", flush=True)

    loader = out / "host.py"
    loader.write_text("""\
import ctypes
import sys

dll = ctypes.CDLL(sys.argv[1])
dll.check_store.argtypes = []
dll.check_store.restype = ctypes.c_int
dll.xl_script_module_unit_checked.argtypes = []
dll.xl_script_module_unit_checked.restype = ctypes.c_int
assert dll.check_store() == 0
assert dll.xl_script_module_unit_checked() == 1
""", encoding="utf-8", newline="\n")
    result["sharedConsumers"] = {}
    for test in ("store_state_contract", "store_continuity_contract"):
        source = PACKAGE / "test" / f"{test}.xl"
        exported = out / f"{test}_export.xl"
        exported.write_text(source.read_text(encoding="utf-8").replace(
            "func main(...) as int", 'export "check_store" func checkStore() as c_int').replace(
            "    return 0\n", "    return c_int(0)\n"), encoding="utf-8", newline="\n")
        result["sharedConsumers"][test] = {}
        for mode in ("static", "dynamic"):
            artifact, run_env, evidence = build(f"share-{test}", exported, [], mode, env, library=True)
            evidence["stdout"] = command([sys.executable, "-B", loader, artifact], artifact.parent, run_env,
                                         PROGRAMS[source.name])
            result["sharedConsumers"][test][mode] = evidence
    print("downstream shared module static/dynamic and checked teardown passed", flush=True)
    (out / "checks.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.timeout)
