"""Verify the pinned xcron calendar and scheduler package with the real compiler and SDK."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import re
import subprocess

from check_xjwt import BASELINE, ROOT, binary_imports, run, sha256


PACKAGE = ROOT / "lib/bindings/xcron"
CONTRACTS = {
    "local_contract": "xcron local expression, description and time bounds passed",
    "scheduler_contract": "xcron scheduler contract checks passed",
    "scheduler_prepared": "xcron prepared callbacks passed",
    "calendar_contract": "xcron calendar contract checks passed",
    "calendar_allocation_failures": "xcron calendar allocation checks passed",
}

EXAMPLES = {
    "local_schedule": "two local appointments",
    "describe_local": "minute=5/15; hour=9-17; day=*; month=*; weekday=1-5",
    "schedule_job": "job ran\ndispatched 1",
    "wake_scheduler": "woken 0",
    "reuse_callback": "ticks 1",
    "poll_scheduler": "next true\nidle 0 false\ntimeout 0",
    "diagnose": "2\ntrue",
    "next_utc": "900000",
    "seconds": "true\nfalse",
    "reset_cursor": "60000\n120000",
    "next_boundary": "60000\n120000\ntrue",
    "leap_day_civil": "2104 2 29",
    "month_budget": "2104 2 29",
}


def verify(xl, sdk, out, default_package, timeout):
    baseline = json.loads(BASELINE.read_bytes())
    product = baseline["products"]["xcron"]
    package = xl.parent / "extlibs/xcron" if default_package else PACKAGE
    header = package / "vendor/xcron.h"
    if sha256(header) != product["implementationHeader"]["sha256"]:
        raise ValueError("xcron.h differs from the pinned upstream snapshot")
    if sha256(package / "vendor/LICENSE") != baseline["rootLicense"]["sha256"]:
        raise ValueError("the xcron license differs from the upstream baseline")

    language = "\n".join((package / f"src/{part}.xl").read_text(encoding="utf-8")
                         for part in ("calendar", "scheduler"))
    constants = dict(re.findall(r"^export const c_(?:u?int) (XCRON_\w+) = (-?\d+)$", language, re.M))
    if len(constants) != 39:
        raise ValueError("the expression, calendar and scheduler constant map is incomplete")
    out.mkdir(parents=True, exist_ok=False)
    probe = out / "constant-check.c"
    lines = ['#include "xlang_xcron_scheduler.h"']
    lines.extend(f'_Static_assert({name} == {value}, "{name}");' for name, value in constants.items())
    sentinel = re.search(r"^export const int64 WAIT_FOREVER = (-?\d+)$", language, re.M)[1]
    lines.append(f'_Static_assert(XRT_WAIT_FOREVER == {sentinel}, "XRT_WAIT_FOREVER");')
    probe.write_text("\n".join(lines) + "\n", encoding="utf-8")
    default_env = dict(os.environ)
    default_env.pop("XLANG_PACKAGE_PATH", None)
    package_env = default_env if default_package else dict(default_env, XLANG_PACKAGE_PATH=str(PACKAGE.parent))
    run_command = partial(run, timeout=timeout)
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    artifact = manifest["artifact"]
    flags = ["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", *("-D" + key for key in artifact["xrtModules"]),
             "-I", sdk, "-I", package / "include", "-fsyntax-only"]
    run_command([*flags, probe, *(package / name for name in artifact["cSources"])], out, default_env)

    windows = os.name == "nt"
    runtime_names = ("xl.dll", "xlc.dll") if windows else ("libxl.so", "libxlc.so")
    tools = [xl, *(xl.parent / name for name in runtime_names)]
    result = {
        "upstreamRevision": baseline["revision"],
        "compilerVersion": run_command([xl, "--version"], out, default_env),
        "toolchainSha256": {path.name: sha256(path) for path in tools},
        "sdkHeaderSha256": sha256(sdk / "xrt.h"),
        "checkedConstants": {name: int(value) for name, value in constants.items()},
        "constantProbeSha256": sha256(probe),
        "defaultPackage": str(package) if default_package else None,
        "cases": {},
    }
    clock_source = PACKAGE / "test/scheduler_clock_contract.c"
    # The clock probe replaces two functions before including xcron.c. Native
    # packages ship that implementation as an archive and a shared library.
    # Use the matching source implementation only for this white-box probe.
    clock_native = package / "native"
    if "native" in manifest:
        if sha256(PACKAGE / "vendor/xcron.h") != sha256(header):
            raise ValueError("scheduler clock probe and native package disagree")
        clock_native = PACKAGE / "native"
    clock_binary = out / ("scheduler-clock.exe" if windows else "scheduler-clock")
    clock_flags = [] if windows else ["-pthread", "-lm"]
    run_command(["gcc", "-std=gnu11", "-O2", "-I", sdk, "-I", package / "include",
                 "-I", package / "native", "-I", clock_native, clock_source, "-o", clock_binary, *clock_flags], out, default_env)
    run_command([clock_binary], out, default_env, "xcron scheduler terminal callback checks passed")
    result["schedulerClock"] = {"sourceSha256": sha256(clock_source), "binarySha256": sha256(clock_binary)}
    expected_sources = {package / relative for relative in (
        "xlang.package.json", "vendor/xcron.h", "src/calendar.xl", "native/calendar.c",
        "src/local.xl", "native/local.c", "include/xlang_xcron_local.h",
        "src/scheduler.xl", "native/scheduler.c", "include/xlang_xcron_scheduler.h")}
    if "native" in manifest:
        # Default standalone builds must select the installed static variant.
        static = package / manifest["native"]["variants"]["static"]
        variant = json.loads(static.read_bytes())
        archive, = variant["links"]
        library = static.parent / archive
        if variant["native"]["linkage"] != "static" or sha256(library) != variant["native"]["sha256"]:
            raise ValueError("xcron static provider mismatch")
        expected_sources.update((static, library))
    else:
        expected_sources.add(package / "native/xcron.c")
    for name, expected in CONTRACTS.items():
        source = PACKAGE / "test" / f"{name}.xl"
        run_command([xl, "check", source], out, package_env, "ok")
        run_command([xl, "run", source], out, package_env, expected)
        deploy = out / name
        deploy.mkdir()
        binary = deploy / ("check.exe" if windows else "check")
        inputs = out / f"{name}-input.json"
        run_command([xl, "build", source, "-o", binary, "--input-report", inputs], out, package_env)
        linked = json.loads(inputs.read_bytes())
        files = {Path(item["path"]).resolve() for item in linked["files"]}
        if (not linked["complete"] or not expected_sources.issubset(files)
                or (default_package and linked.get("XLANG_PACKAGE_PATH"))):
            raise ValueError(f"{name} did not build with the pinned xcron package")
        imports = binary_imports(binary, deploy, default_env, run_command)
        if set(runtime_names).intersection(imports):
            raise ValueError(f"{name} uses the xlang engine dynamically")
        run_command([binary], deploy, default_env, expected)
        result["cases"][name] = {"passed": ["check", "JIT", "standalone AOT"],
                                 "aotSha256": sha256(binary), "inputReportSha256": sha256(inputs),
                                 "nativeImports": imports}
        print(f"{name}: check, JIT and standalone AOT passed", flush=True)

    examples = {stem + ".xl": value for stem, value in EXAMPLES.items()}
    for name, expected in examples.items():
        run_command([xl, "run", package / "examples" / name], out, package_env, expected)
    result["examples"] = examples
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--sdk", type=Path, help="include directory matched to the compiler")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--default-package", action="store_true", help="load extlibs/xcron next to the compiler")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    xl = args.xl.resolve()
    sdk = (args.sdk or xl.parent / "include").resolve()
    out = args.out.resolve()
    try:
        result = verify(xl, sdk, out, args.default_package, args.timeout)
        report = out / "checks.json"
        report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(report)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xcron verification failed: {error}\n")


if __name__ == "__main__":
    main()
