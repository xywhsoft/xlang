"""Run the original XRT mail protocol tests through the installed provider pair."""

import argparse
import json
import os
from pathlib import Path
import shutil

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xjwt import binary_imports, run, sha256
from check_xmail_products import locked_inputs
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text


def check(xl, xrt, out, *, product, cases, fixture, entry_source, probe_source, check_installed, harness):
    package = xl.parent / "extlibs" / product
    check_installed(package.parent)
    mail = package.parent / "xmail"
    mail_libs = artifacts(mail)
    providers = artifacts(package)
    out.mkdir(parents=True)
    table, _ = locked_inputs(xrt, out)
    directory = f"extlibs/{product}/tests"
    files = ["tests/test.h", f"{directory}/test.h", fixture]
    source = out / "upstream"
    for path, data in read_blobs(xrt, table["revision"], files).items():
        target = source / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    original = {name: sha256(source / name) for name in files}
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    results = {}
    for case, expected in cases.items():
        for mode in ("static", "dynamic"):
            folder = out / case / mode
            folder.mkdir(parents=True)
            entry, peer = folder / "consumer.xl", folder / "probe.c"
            write_text(entry, entry_source)
            probe = probe_source.replace("@FIXTURE@", fixture)
            write_text(peer, probe)
            args = [entry, peer, "--inc-path", package / "include", "--inc-path", package / "vendor",
                    "--inc-path", mail / "include", "--inc-path", source, "--native-linkage", mode]
            jit = run([xl, "run", *args], folder, env, expected, timeout=240)
            image = folder / ("consumer.exe" if os.name == "nt" else "consumer")
            inputs = folder / "inputs.json"
            run([xl, "build", *args, "--input-report", inputs, "-o", image], folder, env, timeout=240)
            report = json.loads(inputs.read_bytes())
            paths = {Path(r["path"]).resolve(): r["sha256"] for r in report["files"]}
            required = [entry, peer, providers[mode], mail_libs[mode], mail / "vendor/xmail.h",
                        package / f"vendor/{product}.h", package / f"include/xlang_{product}.h",
                        source / "tests/test.h", source / f"{directory}/test.h",
                        source / fixture]
            if (not report["complete"] or report.get("XLANG_PACKAGE_PATH")
                    or report["artifact"]["sha256"] != sha256(image)
                    or any(paths.get(path) != sha256(path) for path in required)):
                raise ValueError(f"unverified {product} host inputs for {case} {mode}")
            imports = binary_imports(image, folder, env, run)
            loaded = {name.lower() for name in imports}
            images = [mail_libs["dynamic"], providers["dynamic"]]
            names = {lib.name.lower() for lib in images}
            if ENGINE_NAMES.intersection(loaded) or loaded & names != (names if mode == "dynamic" else set()):
                raise ValueError(f"unexpected {product} standalone imports {imports}")
            active = dict(env)
            if mode == "dynamic":
                for lib in images:
                    shutil.copy2(lib, folder)
                if os.name != "nt":
                    active["LD_LIBRARY_PATH"] = str(folder)
            aot = run([image], folder, active, expected, timeout=240)
            results[f"{case}-{mode}"] = dict(jit=jit, aot=aot, imports=imports, inputsSha256=sha256(inputs),
                                              imageSha256=sha256(image), providerSha256=sha256(providers[mode]),
                                              mailSha256=sha256(mail_libs[mode]), probeSha256=sha256(peer), entrySha256=sha256(entry))
            print(case, mode, "passed", flush=True)
    if any(sha256(source / name) != original[name] for name in files):
        raise ValueError("upstream protocol test inputs changed")
    result = dict(revision=table["revision"], compilerSha256=sha256(xl), upstream=original,
                  harnessSha256=sha256(harness), runnerSha256=sha256(Path(__file__)), cases=results)
    write_text(out / "report.json", json.dumps(result, indent=2) + "\n")


def run_cli(description, checker):
    parser = argparse.ArgumentParser(description=description)
    for arg in ("xl", "xrt", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    checker(args.xl.resolve(strict=True), args.xrt.resolve(strict=True), args.out.resolve())
