"""Prove the real xjwt package selects its declared native alternatives."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from check_xjwt import (PACKAGE, binary_imports, dynamic_image, prepare_dynamic_deployment,
                        run, sha256, static_variant)
from check_xjwt_artifacts import SHARED_HOST


def copy_runtime(xl, dest):
    dest.mkdir()
    engine = ("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so")
    for name in (xl.name, *engine):
        shutil.copy2(xl.parent / name, dest)
    shutil.copytree(xl.parent / "extlibs/xjwt", dest / "extlibs/xjwt")
    return dest / xl.name


def verify(xl, out, timeout):
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    run_command = partial(run, timeout=timeout)
    out.mkdir(parents=True, exist_ok=False)
    package = xl.parent / "extlibs/xjwt"
    dynamic = dynamic_image(package).relative_to(package)
    manifest, archive = static_variant(package)
    static = manifest.relative_to(package)
    cases = {}

    def reject(label, command, diagnostic):
        result = subprocess.run(command, cwd=out, env=env, timeout=timeout, capture_output=True,
                                text=True, encoding="utf-8", errors="replace")
        log = out / f"{label}.log"
        output = result.stdout + result.stderr
        log.write_text(output, encoding="utf-8")
        if result.returncode == 0 or diagnostic not in output:
            raise ValueError(f"{label} failed to reject the selected artifact: {log}")
        cases[label] = {"exitCode": result.returncode, "diagnostic": diagnostic, "logSha256": sha256(log)}

    def example(runtime):
        return runtime.parent / "extlibs/xjwt/examples/sign_and_verify.xl"

    extension = ".exe" if os.name == "nt" else ""
    no_static = copy_runtime(xl, out / "without-static")
    missing_manifest = no_static.parent / "extlibs/xjwt" / static
    missing_manifest.rename(missing_manifest.with_suffix(".disabled"))
    run_command([no_static, "run", example(no_static)], out, env, "account-42")
    cases["auto-jit-without-static"] = {"output": "account-42"}
    reject("auto-aot-without-static", [no_static, "build", example(no_static), "-o", out / f"absent{extension}"],
           "unavailable static native manifest")
    executable = out / f"forced-dynamic{extension}"
    run_command([no_static, "build", example(no_static), "--native-linkage", "dynamic", "-o", executable], out, env)
    deploy_env, dependencies = prepare_dynamic_deployment(executable, no_static.parent / "extlibs/xjwt" / dynamic,
                                                          out, env, run_command)
    run_command([executable], out, deploy_env, "account-42")
    cases["forced-dynamic-without-static"] = {"output": "account-42", "nativeImports": dependencies}

    no_dynamic = copy_runtime(xl, out / "without-dynamic")
    missing_image = no_dynamic.parent / "extlibs/xjwt" / dynamic
    missing_image.rename(missing_image.with_suffix(".disabled"))
    reject("auto-jit-without-dynamic", [no_dynamic, "run", example(no_dynamic)], dynamic.name)
    run_command([no_dynamic, "run", example(no_dynamic), "--native-linkage", "static"], out, env, "account-42")
    cases["forced-static-jit-without-dynamic"] = {"output": "account-42"}
    executable = out / "without-dynamic" / f"auto-static{extension}"
    run_command([no_dynamic, "build", example(no_dynamic), "-o", executable], out, env)
    run_command([executable], executable.parent, env, "account-42")
    cases["auto-aot-without-dynamic"] = {"output": "account-42", "binarySha256": sha256(executable)}

    shared = out / ("xjwt-static-consumer.dll" if os.name == "nt" else "xjwt-static-consumer.so")
    shared_report = out / "static-shared-inputs.json"
    run_command([no_dynamic, "build", PACKAGE / "test/ffi_export.xl", "--shared", "--native-linkage", "static",
                 "-o", shared, "--input-report", shared_report], out, env)
    imports = binary_imports(shared, out, env, run_command)
    inputs = json.loads(shared_report.read_bytes())
    files = {Path(item["path"]).resolve() for item in inputs["files"]}
    selected_package = no_dynamic.parent / "extlibs/xjwt"
    expected_inputs = {selected_package / static, selected_package / archive.relative_to(package)}
    if not inputs["complete"] or expected_inputs - files or dynamic.name in imports:
        raise ValueError("the static shared consumer did not exclusively link the xjwt archive")
    run_command([sys.executable, "-B", "-c", SHARED_HOST, shared], out, env)
    cases["forced-static-shared-without-dynamic"] = {"output": "initialized, called twice and unloaded",
                                                       "nativeImports": imports, "binarySha256": sha256(shared),
                                                       "inputReportSha256": sha256(shared_report)}

    incompatible = copy_runtime(xl, out / "incompatible-static")
    variant_path = incompatible.parent / "extlibs/xjwt" / static
    variant = json.loads(variant_path.read_bytes())
    variant["abiVersion"] = f"{variant['abiVersion']}-incompatible"
    variant_path.write_text(json.dumps(variant), encoding="utf-8")
    reject("auto-aot-incompatible-static", [incompatible, "build", example(incompatible), "-o", out / f"abi{extension}"],
           "native variant changes package identity")
    return {"compilerSha256": sha256(xl), "staticArchiveSha256": sha256(archive),
            "dynamicImageSha256": sha256(package / dynamic), "cases": cases}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    try:
        out = args.out.resolve()
        evidence = verify(args.xl.resolve(), out, args.timeout)
        report = out / "selection.json"
        report.write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
        print(report)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xjwt selection verification failed: {error}\n")


if __name__ == "__main__":
    main()
