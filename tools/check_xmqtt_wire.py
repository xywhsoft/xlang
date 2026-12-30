"""Verify the pinned xmqtt wire source package with real xlang and C compilers."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from textwrap import indent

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
COMPAT_CASES = {
    "publish_prefix": "xmqtt publish prefix bounds and binary payload passed",
    "compat_codec": "xmqtt legacy fields, subscriptions and binary copies passed",
    "compat_allocations": "xmqtt legacy allocation recovery passed",
    "compat_stream": "xmqtt legacy handshake, split frames and cancellation passed",
    "compat_abort": "xmqtt partial frames, receive limits and rejected handshakes abort the stream",
}
COMPAT_EXAMPLES = {
    "read_publish_prefix": "first 10 3 1 255\nnext 8 1 42",
    "inspect_publish_payload": "7 2 256",
    "copy_publish_payload": "first 3 0100ff\nnext 2 8000",
    "compat_handshake": "status ready",
    "publish_buffer": "first 00ff01\nnext 8000",
    "compat_publish": "meter/7 0100ff\n4002002a",
    "reuse_publish_frame": "first 32080001740007610062\nnext 780079",
    "compat_subscribe": "room/+/temperature 1\ngranted 1",
}
CODEC_CASES = {"codec_contract": "xmqtt codec contract checks passed",
               "codec_allocation_failures": "xmqtt codec allocation checks passed"}
CODEC_EXAMPLES = {"encode_a_connect311": "100e00044d5154540402001e00026964",
                  "decode_a_publish5": "9 8 1\n1"}
NEGOTIATION_CASES = {"negotiation_contract": "xmqtt negotiation contract checks passed",
                     "negotiation_allocation_failures": "xmqtt negotiation allocation checks passed"}
NEGOTIATION_EXAMPLES = {"check_negotiated_publish": "30 1\n13\nqos restricted",
                        "read_connection_refusal": "156\nother"}
SESSION_CASES = {"session_contract": "xmqtt session contract checks passed",
                 "session_allocation_failures": "xmqtt session allocation checks passed"}
SESSION_EXAMPLES = {"send_a_qos1_publish": "320c0006746f7069637300010078\n1 2",
                    "resume_after_partial_send": "1 2\n32 3a"}
IMAGE_CASES = {"session_image_contract": "xmqtt session image contract checks passed",
               "session_image_allocation_failures": "xmqtt session image allocation checks passed"}
IMAGE_EXAMPLES = {"checkpoint_a_disconnected_session": "73656e736f72 false",
                  "recover_a_persistent_publish": "7 3a"}
JOURNAL_CASES = {"journal_contract": "xmqtt journal contract checks passed",
                 "journal_allocation_failures": "xmqtt journal allocation checks passed"}
JOURNAL_EXAMPLES = {"append_a_journal_record": "1 1",
                    "replay_a_published_journal_prefix": "1 2 true"}


def verify_session_shared(xl, out, env, run_command, expected_paths, engine_names, image, journal):
    shared = out / "shared-consumer"
    shared.mkdir()
    if journal:
        test, entry, cases = "journal_contract", "checkJournal()", JOURNAL_CASES
    elif image:
        test, entry, cases = "session_image_contract", "checkImageProtocol()", IMAGE_CASES
    else:
        test, entry, cases = "session_contract", "checkReplay()", SESSION_CASES
    contract = (PACKAGE / "test" / f"{test}.xl").read_text(encoding="utf-8")
    declarations, separator, calls = contract.rpartition(f"\n{entry}\n")
    if not separator:
        raise ValueError("the session contract no longer has a shared-test entry")
    source = shared / "session_export.xl"
    source.write_text(declarations + '\nexport "xmqtt_session_check" func check() as c_int\n'
                      + indent(entry + "\n" + calls, "    ") + "    return c_int(0)\nend\n",
                      encoding="utf-8", newline="\n")
    library = shared / ("xmqtt_session_consumer.dll" if os.name == "nt" else "libxmqtt_session_consumer.so")
    inputs = shared / "shared-input.json"
    run_command([xl, "build", source, "--shared", "-o", library, "--input-report", inputs], shared, env)
    linked = json.loads(inputs.read_bytes())
    files = {Path(item["path"]).resolve() for item in linked["files"]}
    if not linked["complete"] or not expected_paths.issubset(files):
        raise ValueError("the shared session consumer did not build against the verified source package")
    imports = binary_imports(library, shared, env, run_command)
    if set(engine_names).intersection(imports):
        raise ValueError("the shared session consumer imports the language engine")
    host = shared / "host.py"
    host.write_text("""\
import ctypes
import sys

module = ctypes.CDLL(sys.argv[1])
verify = module.xmqtt_session_check
verify.argtypes = []
verify.restype = ctypes.c_int
assert verify() == 0
retire = module.xl_script_module_unit_checked
retire.argtypes = []
retire.restype = ctypes.c_int
assert retire() == 1
""", encoding="utf-8", newline="\n")
    output = cases[test]
    run_command([sys.executable, "-B", host, library], shared, env, output)
    print("session shared consumer: isolated load, call and checked retirement passed", flush=True)
    return {"passed": ["shared build", "load", "call", "checked retirement"], "stdout": output,
            "librarySha256": sha256(library), "inputReportSha256": sha256(inputs), "nativeImports": imports}


def verify(xl, sdk, out, default_package, timeout, properties=False, codecs=False, negotiation=False, session=False,
           image=False, journal=False):
    image = image or journal
    session = session or image
    negotiation = negotiation or session
    baseline = json.loads(BASELINE.read_bytes())
    expected = json.loads(NATIVE_BASELINE.read_bytes())
    package = xl.parent / "extlibs/xmqtt" if default_package else PACKAGE
    header = package / "vendor/xmqtt.h"
    # Other XRT components may advance while the entire MQTT amalgamation
    # remains byte-identical to the provider used in the native audit.
    if (baseline["products"]["xmqtt"]["implementationHeader"]["sha256"] != expected["nativeSource"]["sha256"]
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
    if session:
        source = (package / "src/session.xl").read_text(encoding="utf-8")
        fields = dict(re.findall(r"^export const c_(?:u?int) (XMQTT_SESSION_\w+) = (-?\d+)$", source, re.M))
        groups = re.findall(r"typedef enum xmqttsession\w+\s*\{([^}]+)\}", native)
        names = {name for body in groups for name in re.findall(r"\bXMQTT_SESSION_\w+\b", body)}
        if set(fields) != names:
            raise ValueError("xmqtt session constants differ from the pinned declarations")
        constants.update(fields)
    if image:
        source = (package / "src/session_image.xl").read_text(encoding="utf-8")
        fields = dict(re.findall(r"^export const c_uint (XMQTT_SESSION_IMAGE_\w+) = (\d+)$", source, re.M))
        names = set(re.findall(r"^#define (XMQTT_SESSION_IMAGE_\w+) \d", native, re.M))
        if set(fields) != names:
            raise ValueError("xmqtt session image constants differ from the pinned declarations")
        constants.update(fields)
    if journal:
        source = (package / "src/journal.xl").read_text(encoding="utf-8")
        fields = dict(re.findall(r"^export const c_(?:u?int) (XMQTT_JOURNAL_\w+) = (-?\d+)$", source, re.M))
        groups = re.findall(r"typedef enum xmqttjournal\w+\s*\{([^}]+)\}", native)
        names = {name for body in groups for name in re.findall(r"\bXMQTT_JOURNAL_\w+\b", body)}
        if set(fields) != names:
            raise ValueError("xmqtt journal constants differ from the pinned declarations")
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
                 "-DXRT_MODULE_UNICODE", "-DXRT_MODULE_ATOMIC", "-DXRT_MODULE_MUTEX", "-DXRT_MODULE_CRC32", "-DXRT_MODULE_FILE",
                 "-I", sdk, "-I", package / "include", "-fsyntax-only", probe], out, env)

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
        expected_paths.update(package / entry for entry in
                              ("src/compat.xl", "include/xlang_xmqtt_compat.h", "native/compat.c"))
        cases.update(COMPAT_CASES)
        examples.update(COMPAT_EXAMPLES)
        cases.update(CODEC_CASES)
        examples.update(CODEC_EXAMPLES)
    if negotiation:
        expected_paths.update(package / entry for entry in
                              ("src/negotiation.xl", "include/xlang_xmqtt_negotiation.h", "native/negotiation.c"))
        cases.update(NEGOTIATION_CASES)
        examples.update(NEGOTIATION_EXAMPLES)
    if session:
        expected_paths.update(package / entry for entry in
                              ("src/session.xl", "include/xlang_xmqtt_session.h", "native/session.c"))
        cases.update(SESSION_CASES)
        examples.update(SESSION_EXAMPLES)
    if image:
        expected_paths.update(package / entry for entry in
                              ("src/session_image.xl", "include/xlang_xmqtt_session_image.h",
                               "native/session_image.c", "native/xmqtt_session_internal.h"))
        cases.update(IMAGE_CASES)
        examples.update(IMAGE_EXAMPLES)
    if journal:
        expected_paths.update(package / entry for entry in
                              ("src/journal.xl", "include/xlang_xmqtt_journal.h", "native/journal.c"))
        cases.update(JOURNAL_CASES)
        examples.update(JOURNAL_EXAMPLES)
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
    if session:
        result["sharedConsumer"] = verify_session_shared(xl, out, compile_env, run_command, expected_paths, engine_names, image, journal)
    return result


def verify_compat(xl, out, timeout):
    from check_xhttp_client import verify as verify_variants
    verify_variants(xl, out, False, timeout, source_root=PACKAGE, peers=("xmqtt",),
                    contracts=COMPAT_CASES, examples=COMPAT_EXAMPLES, check_binding=False,
                    requires_native_tls=os.name == "nt")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--sdk", type=Path, help="include directory matched to the compiler")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--default-package", action="store_true", help="load extlibs/xmqtt next to the compiler")
    parser.add_argument("--properties", action="store_true", help="also verify the MQTT 5 property module")
    parser.add_argument("--codecs", action="store_true", help="verify both packet codecs and their dependencies")
    parser.add_argument("--negotiation", action="store_true", help="verify negotiated connection constraints and their dependencies")
    parser.add_argument("--session", action="store_true", help="verify in-memory protocol session and its dependencies")
    parser.add_argument("--image", action="store_true", help="verify session image checkpoints and their dependencies")
    parser.add_argument("--native-compat", action="store_true",
                        help="only check the migration API with installed archive and shared providers")
    parser.add_argument("--journal", action="store_true", help="verify journals and the preceding xmqtt stages")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    xl = args.xl.resolve()
    sdk = (args.sdk or xl.parent / "include").resolve()
    out = args.out.resolve()
    try:
        if args.native_compat:
            if any((args.journal, args.image, args.session, args.negotiation, args.codecs, args.properties)):
                parser.error("--native-compat runs separately from the source component checks")
            verify_compat(xl, out, args.timeout)
            print(out / "report.json")
            return
        report = verify(xl, sdk, out, args.default_package, args.timeout, properties=args.properties,
                        codecs=args.codecs, negotiation=args.negotiation, session=args.session, image=args.image,
                        journal=args.journal)
        result = out / "checks.json"
        result.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(result)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xmqtt wire verification failed: {error}\n")


if __name__ == "__main__":
    main()
