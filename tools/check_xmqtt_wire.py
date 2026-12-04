"""Verify the pinned xmqtt wire source package with real xlang and C compilers."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import re
import subprocess

from check_xjwt import BASELINE, ROOT, binary_imports, run, sha256


PACKAGE = ROOT / "lib/bindings/xmqtt"
NATIVE_BASELINE = ROOT / "dev/release-materials/provenance/xrt-xmqtt-wire-native-baseline-20261204.json"
CASES = {"wire_contract": "xmqtt wire contract checks passed",
         "wire_allocation_failures": "xmqtt wire allocation checks passed"}
EXAMPLES = {"measure_a_split_header": "more\n131", "read_a_coalesced_frame": "2 4 6",
            "write_binary_into_buffer": "0002ff00"}
PROPERTY_CASES = {"properties_contract": "xmqtt property contract checks passed",
                  "properties_allocation_failures": "xmqtt property allocation checks passed"}
PROPERTY_EXAMPLES = {"read_repeated_properties": "5\n1\n1",
                     "write_ordered_properties": "0e2600016e0001612600016e000162"}
CODEC_CASES = {"codec_contract": "xmqtt codec contract checks passed",
               "codec_allocation_failures": "xmqtt codec allocation checks passed"}
CODEC_EXAMPLES = {"encode_a_connect311": "100e00044d5154540402001e00026964",
                  "decode_a_publish5": "9 8 1\n1"}
NEGOTIATION_CASES = {"negotiation_contract": "xmqtt negotiation contract checks passed",
                     "negotiation_allocation_failures": "xmqtt negotiation allocation checks passed"}
NEGOTIATION_EXAMPLES = {"check_negotiated_publish": "30 1\n13\nqos restricted",
                        "read_connection_refusal": "156\nother"}


def verify(xl, sdk, out, default_package, timeout, properties=False, codecs=False, negotiation=False):
    baseline = json.loads(BASELINE.read_bytes())
    expected = json.loads(NATIVE_BASELINE.read_bytes())
    package = xl.parent / "extlibs/xmqtt" if default_package else PACKAGE
    header = package / "vendor/xmqtt.h"
    if (baseline["revision"] != expected["revision"]
            or sha256(header) != baseline["products"]["xmqtt"]["implementationHeader"]["sha256"]
            or sha256(package / "vendor/LICENSE") != baseline["rootLicense"]["sha256"]):
        raise ValueError("xmqtt wire sources differ from the audited upstream baseline")
    source = (package / "src/wire.xl").read_text(encoding="utf-8")
    constants = dict(re.findall(r"^export const c_(?:u?int) (XMQTT_\w+) = (-?\d+)$", source, re.M))
    if set(constants) != set(expected["constants"]):
        raise ValueError("xmqtt wire constants differ from the audited declaration")
    if properties or codecs or negotiation:
        source = (package / "src/properties.xl").read_text(encoding="utf-8")
        fields = dict(re.findall(r"^export const c_(?:u?int) (XMQTT_PROPERT\w+) = (-?\d+)$", source, re.M))
        # Verify every declaration from the pinned amalgamation, including
        # scope enums with explicit gaps and the section byte ceiling.
        native = header.read_text(encoding="utf-8")
        scopes = re.findall(r"typedef enum xmqttproperty\w+\s*\{([^}]+)\}", native)
        names = {name for body in scopes for name in re.findall(r"\bXMQTT_PROPERT\w+\b", body)}
        names.add("XMQTT_PROPERTY_SECTION_MAX")
        if set(fields) != names:
            raise ValueError("xmqtt property constants differ from the pinned declarations")
        constants.update(fields)
    if codecs or negotiation:
        source = (package / "src/packet.xl").read_text(encoding="utf-8")
        fields = dict(re.findall(r"^export const c_(?:u?int) (XMQTT_(?:CODEC|SUBSCRIBE)_\w+) = (-?\d+)$", source, re.M))
        groups = re.findall(r"typedef enum xmqttcodec\w+\s*\{([^}]+)\}", native)
        names = {name for body in groups for name in re.findall(r"\bXMQTT_CODEC_\w+\b", body)}
        names.update(re.findall(r"^#define (XMQTT_SUBSCRIBE_\w+) ", native, re.M))
        if set(fields) != names:
            raise ValueError("xmqtt codec constants differ from the pinned declarations")
        constants.update(fields)
    if negotiation:
        source = (package / "src/negotiation.xl").read_text(encoding="utf-8")
        fields = dict(re.findall(r"^export const c_(?:u?int) (XMQTT_NEGOTIATION_\w+) = (-?\d+)$", source, re.M))
        groups = re.findall(r"typedef enum xmqttnegotiation\w+\s*\{([^}]+)\}", native)
        names = {name for body in groups for name in re.findall(r"\bXMQTT_NEGOTIATION_\w+\b", body)}
        if set(fields) != names:
            raise ValueError("xmqtt negotiation constants differ from the pinned declarations")
        constants.update(fields)

    out.mkdir(parents=True, exist_ok=False)
    probe = out / "constants.c"
    lines = ['#include "xlang_xmqtt.h"']
    lines.extend(f'_Static_assert({name} == {value}, "{name}");' for name, value in constants.items())
    probe.write_text("\n".join(lines) + "\n", encoding="utf-8")
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    compile_env = env if default_package else dict(env, XLANG_PACKAGE_PATH=str(PACKAGE.parent))
    run_command = partial(run, timeout=timeout)
    run_command(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-DXRT_MODULE_CORE",
                 "-DXRT_MODULE_UNICODE", "-I", sdk, "-I", package / "include", "-fsyntax-only", probe], out, env)

    windows = os.name == "nt"
    engine_names = ("xl.dll", "xlc.dll") if windows else ("libxl.so", "libxlc.so")
    toolchain = [xl, *(xl.parent / name for name in engine_names)]
    expected_paths = {package / name for name in ("xlang.package.json", "vendor/xmqtt.h", "src/wire.xl",
                                                   "native/xmqtt.c", "include/xlang_xmqtt.h")}
    cases = dict(CASES)
    examples = dict(EXAMPLES)
    if properties or codecs or negotiation:
        expected_paths.update(package / entry for entry in
                              ("src/properties.xl", "include/xlang_xmqtt_properties.h", "native/properties.c"))
        cases.update(PROPERTY_CASES)
        examples.update(PROPERTY_EXAMPLES)
    if codecs or negotiation:
        expected_paths.update(package / entry for entry in
                              ("src/packet.xl", "include/xlang_xmqtt_packet.h", "native/packet.c"))
        cases.update(CODEC_CASES)
        examples.update(CODEC_EXAMPLES)
    if negotiation:
        expected_paths.update(package / entry for entry in
                              ("src/negotiation.xl", "include/xlang_xmqtt_negotiation.h", "native/negotiation.c"))
        cases.update(NEGOTIATION_CASES)
        examples.update(NEGOTIATION_EXAMPLES)
    result = {"upstreamRevision": baseline["revision"], "compilerVersion": run_command([xl, "--version"], out, env),
              "toolchainSha256": {path.name: sha256(path) for path in toolchain},
              "sdkHeaderSha256": sha256(sdk / "xrt.h"), "nativeImplementationSha256": sha256(header),
              "checkedConstants": {name: int(value) for name, value in constants.items()},
              "constantProbeSha256": sha256(probe), "defaultPackage": str(package) if default_package else None,
              "cases": {}, "examples": {}}
    for folder, programs, evidence in ((PACKAGE / "test", cases, "cases"), (package / "examples", examples, "examples")):
        for name, expected_output in programs.items():
            program = folder / f"{name}.xl"
            deploy = out / name
            deploy.mkdir()
            binary = deploy / ("check.exe" if windows else "check")
            inputs = out / f"{name}-input.json"
            run_command([xl, "check", program], out, compile_env, "ok")
            run_command([xl, "run", program], out, compile_env, expected_output)
            run_command([xl, "build", program, "-o", binary, "--input-report", inputs], out, compile_env)
            linked = json.loads(inputs.read_bytes())
            files = {Path(item["path"]).resolve() for item in linked["files"]}
            if (not linked["complete"] or not expected_paths.issubset(files)
                    or (default_package and linked.get("XLANG_PACKAGE_PATH"))):
                raise ValueError(f"{name} did not build against the pinned xmqtt package")
            imports = binary_imports(binary, deploy, env, run_command)
            if set(engine_names).intersection(imports):
                raise ValueError(f"{name} still imports the language engine")
            run_command([binary], deploy, env, expected_output)
            result[evidence][name] = {"passed": ["check", "JIT", "standalone AOT"], "stdout": expected_output,
                                      "aotSha256": sha256(binary), "inputReportSha256": sha256(inputs),
                                      "nativeImports": imports}
            print(f"{name}: check, JIT and standalone AOT passed", flush=True)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--sdk", type=Path, help="include directory matched to the compiler")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--default-package", action="store_true", help="load extlibs/xmqtt next to the compiler")
    parser.add_argument("--properties", action="store_true", help="also verify the MQTT 5 property module")
    parser.add_argument("--codecs", action="store_true", help="verify both packet codecs and their dependencies")
    parser.add_argument("--negotiation", action="store_true", help="verify negotiated connection constraints and their dependencies")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    xl = args.xl.resolve()
    sdk = (args.sdk or xl.parent / "include").resolve()
    out = args.out.resolve()
    try:
        report = verify(xl, sdk, out, args.default_package, args.timeout, properties=args.properties,
                        codecs=args.codecs, negotiation=args.negotiation)
        result = out / "checks.json"
        result.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(result)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xmqtt wire verification failed: {error}\n")


if __name__ == "__main__":
    main()
