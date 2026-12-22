"""Check the xjwt source candidate with an actual xlang compiler."""

import argparse
from functools import partial
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess


ROOT = Path(__file__).resolve().parents[1]
BINDINGS = ROOT / "lib/bindings"
PACKAGE = BINDINGS / "xjwt"
BASELINE = ROOT / "dev/extlibs/xrt-integration/upstream.json"


EXAMPLES = {
    "sign_and_verify.xl": "account-42",
    "require_issuer_and_audience.xl": "example-service",
    "inspect_verified_header.xl": "HS256 demo-2026",
    "check_time_window.xl": "valid at 1059, expired at 1060",
    "read_claim_into_buffer.xl": "department absent",
    "reuse_claims_template.xl": "sample-01 sample-02",
    "use_config_defaults.xl": "HS256 60",
    "sign_hmac_variants.xl": "HS384 HS512",
    "verify_key_set.xl": "oak pine",
    "reuse_public_key.xl": "maple cedar",
}


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command, cwd, env, expected=None, *, timeout=120):
    result = subprocess.run(command, cwd=cwd, env=env, capture_output=True, text=True,
                            encoding="utf-8", errors="replace", timeout=timeout)
    output = result.stdout.strip()
    if result.returncode or (expected is not None and output != expected):
        reason = f"exit {result.returncode}"
        if os.name == "nt" and result.returncode:
            reason += f" (0x{result.returncode & 0xffffffff:08X})"
        if not result.returncode:
            reason += f", stdout mismatch, expected {expected!r}"
        raise RuntimeError(f"{' '.join(map(str, command))}\n{reason}\n"
                           f"stdout: {result.stdout!r}\nstderr: {result.stderr!r}")
    return output


def dynamic_image(package):
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    native = manifest["native"]
    if native["linkage"] != "dynamic" or len(manifest["links"]) != 1 or manifest["links"] != manifest["loadlibs"]:
        raise ValueError("the staged xjwt package has no matching dynamic provider")
    image = (package / manifest["links"][0]).resolve()
    if not image.is_relative_to(package) or image.name != native["loadName"] or sha256(image) != native["sha256"]:
        raise ValueError("the xjwt image does not match its package manifest")
    if "native/xjwt.c" in manifest["artifact"].get("cSources", []):
        raise ValueError("the dynamic package still compiles the upstream xjwt implementation")
    return image


def static_variant(package):
    base = json.loads((package / "xlang.package.json").read_bytes())
    manifest_path = (package / base["native"]["variants"]["static"]).resolve()
    if not manifest_path.is_relative_to(package):
        raise ValueError("the xjwt static manifest is outside its package")
    variant = json.loads(manifest_path.read_bytes())
    if (variant["native"]["linkage"] != "static"
            or variant["loadlibs"] or len(variant["links"]) != 1 or variant["artifact"]["cSources"]):
        raise ValueError("the staged xjwt package has no matching static archive")
    archive = (manifest_path.parent / variant["links"][0]).resolve()
    if not archive.is_relative_to(package) or sha256(archive) != variant["native"]["sha256"]:
        raise ValueError("the xjwt archive does not match its package manifest")
    return manifest_path, archive


def binary_imports(binary, cwd, env, run_command):
    table = run_command(["objdump", "-p", binary], cwd, env)
    return re.findall(r"^\s*(?:DLL Name:|NEEDED)\s+(\S+)", table, re.M)


def prepare_dynamic_deployment(binary, image, cwd, env, run_command):
    copied = cwd / image.name
    shutil.copy2(image, copied)
    pe = os.name == "nt"
    imports = binary_imports(binary, cwd, env, run_command)
    if copied.name not in imports or any(name in imports for name in ("xl.dll", "xlc.dll", "libxl.so", "libxlc.so")):
        raise ValueError(f"{binary} does not import the expected standalone xjwt image")
    if not pe:
        env = dict(env, LD_LIBRARY_PATH=str(cwd))
        loaded = run_command(["ldd", binary], cwd, env)
        if not any(line.split()[:3] == [copied.name, "=>", str(copied)] for line in loaded.splitlines()):
            raise ValueError(f"{binary} did not resolve xjwt from its deployment directory")
    return env, imports


def verify(xl, out, default_package=False, *, dynamic=False, combined=None, timeout=120):
    if (dynamic or combined) and not default_package:
        raise ValueError("native verification requires the default package")
    if dynamic and combined:
        raise ValueError("choose one native verification mode")
    baseline = json.loads(BASELINE.read_text(encoding="utf-8"))
    product = baseline["products"]["xjwt"]
    package = xl.parent / "extlibs/xjwt" if default_package else PACKAGE
    image = dynamic_image(package) if dynamic or combined else None
    variant_manifest, archive = static_variant(package) if combined else (None, None)
    linkage = "dynamic" if dynamic else "static" if combined == "static" else None
    native_args = ["--native-linkage", linkage] if linkage else []
    header = package / "vendor/xjwt.h"
    if sha256(header) != product["implementationHeader"]["sha256"]:
        raise ValueError("xjwt.h differs from the upstream baseline")
    if sha256(package / "vendor/LICENSE") != baseline["rootLicense"]["sha256"]:
        raise ValueError("the xjwt license differs from the upstream baseline")
    native_constants = re.findall(
        r"^(?:#define +|[ \t]*)(XJWT_(?:VERSION|ALG|ERROR)_\w+)(?:\s*=\s*| +)(-?\d+)",
        header.read_text(encoding="utf-8"), re.M,
    )
    language_constants = re.findall(
        r"^export const c_int (XJWT_\w+) = (-?\d+)$",
        (package / "src/constants.xl").read_text(encoding="utf-8"), re.M,
    )
    if len(native_constants) != 22 or sorted(native_constants) != sorted(language_constants):
        raise ValueError("the xjwt version, algorithm or error constants differ from upstream")

    standalone_env = dict(os.environ)
    standalone_env.pop("XLANG_PACKAGE_PATH", None)
    package_env = standalone_env if default_package else dict(standalone_env, XLANG_PACKAGE_PATH=str(BINDINGS))
    run_command = partial(run, timeout=timeout)
    out.mkdir(parents=True, exist_ok=False)
    fixtures = PACKAGE / "test/fixtures"
    keys = [str(fixtures / f"{kind}-test.pem") for kind in
            ("rsa-private", "rsa-public", "ec-private", "ec-public")]
    jwks = str(fixtures / "jwks-test.json")
    cases = [
        ("test/hmac_and_errors.xl", [], "xjwt HMAC and error checks passed"),
        ("test/replay_key_set.xl", [], "xjwt offline key selection, expiry and retained claims passed"),
        ("test/pem_and_claims.xl", keys, "xjwt PEM and claims checks passed"),
        ("test/key_and_jwks_lifetime.xl", [*keys[:2], jwks],
         "xjwt key and JWKS lifetime checks passed"),
        ("test/config_and_decode.xl", [keys[0], jwks],
         "xjwt configuration and decode checks passed"),
        ("test/allocation_failures.xl", [keys[1], jwks],
         "xjwt binding allocation failure checks passed"),
    ]
    examples = EXAMPLES
    builds = {}
    lessons = {}
    cases.extend((f"examples/{name}", [], expected) for name, expected in examples.items())
    for relative, arguments, expected in cases:
        lesson = relative.startswith("examples/")
        source = (package if lesson else PACKAGE) / relative
        if lesson and sha256(source) != sha256(PACKAGE / relative):
            raise ValueError(f"staged xjwt example differs from the source: {relative}")
        cli_args = ["--", *arguments] if arguments else []
        run_command([xl, "check", source, *native_args], out, package_env, "ok")
        run_command([xl, "run", source, *native_args, *cli_args], out, package_env, expected)

        # Use a fresh deployment directory containing the program and its runtime image, if any.
        deploy = out / source.stem
        deploy.mkdir()
        binary = deploy / ("check.exe" if os.name == "nt" else "check")
        inputs = out / f"{source.stem}-input.json"
        emitted = out / f"{source.stem}.c"
        run_command([xl, "cgen", source, *native_args, "--emit", emitted], out, package_env)
        run_command([xl, "build", source, *native_args, "-o", binary, "--input-report", inputs], out, package_env)
        if default_package:
            build_inputs = json.loads(inputs.read_text(encoding="utf-8"))
            loaded = {Path(item["path"]).resolve() for item in build_inputs["files"]}
            if (not build_inputs["complete"] or build_inputs.get("XLANG_PACKAGE_PATH")
                    or (package / "xlang.package.json").resolve() not in loaded
                    or header.resolve() not in loaded):
                raise ValueError(f"{relative} did not build with the candidate's default package")
        deploy_env = standalone_env
        imports = None
        if dynamic:
            if image not in loaded or (package / "native/xjwt.c").resolve() in loaded:
                raise ValueError(f"{relative} did not build with the staged xjwt shared library")
            deploy_env, imports = prepare_dynamic_deployment(binary, image, deploy, deploy_env, run_command)
        elif combined:
            if ({archive, variant_manifest} - loaded or image in loaded
                    or any((package / source).resolve() in loaded for source in
                           ("native/xjwt.c", "native/resources.c", "native/results.c", "native/host_bootstrap.c"))):
                raise ValueError(f"{relative} did not build exclusively with the selected static archive")
            imports = binary_imports(binary, deploy, deploy_env, run_command)
            if {image.name, "xl.dll", "xlc.dll", "libxl.so", "libxlc.so"}.intersection(imports):
                raise ValueError(f"{binary} imports a dynamic xjwt or engine image")
        run_command([binary, *arguments], deploy, deploy_env, expected)
        evidence = lessons if lesson else builds
        evidence[relative] = {
            "sourceSha256": sha256(source),
            "passed": ["check", "JIT", "standalone AOT"],
            "aotSha256": sha256(binary),
            "inputReportSha256": sha256(inputs),
            "generatedCSha256": sha256(emitted),
        }
        if imports is not None:
            evidence[relative]["nativeImports"] = imports
        print(f"{source.name}: check, JIT and standalone AOT passed")

    toolchain = [xl, *(xl.parent / name for name in
                       (("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so")))]
    return {
        "upstreamRevision": baseline["revision"],
        "version": run_command([xl, "--version"], out, standalone_env),
        "toolchainSha256": {path.name: sha256(path) for path in toolchain},
        "fixtureSha256": {Path(path).name: sha256(Path(path)) for path in [*keys, jwks]},
        "cases": builds,
        "examples": list(examples),
        "exampleBuilds": lessons,
        "checkedConstants": len(native_constants),
        "defaultPackage": str(package) if default_package else None,
        **({"nativeImageSha256": sha256(image)} if dynamic else {}),
        **({"nativeArchiveSha256": sha256(archive), "combinedLinkage": combined} if combined else {}),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="new verification directory")
    parser.add_argument("--default-package", action="store_true", help="use extlibs/xjwt next to xl")
    linkage = parser.add_mutually_exclusive_group()
    linkage.add_argument("--dynamic-package", action="store_true", help="require the staged native xjwt DLL/DSO")
    linkage.add_argument("--combined-linkage", choices=("auto", "static"), help="verify both-artifact package with static AOT")
    parser.add_argument("--timeout", type=int, default=120, help="maximum seconds per compiler or test command")
    args = parser.parse_args()
    if (args.dynamic_package or args.combined_linkage) and not args.default_package:
        parser.error("native package checks require --default-package")
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    try:
        out = args.out.resolve()
        evidence = verify(args.xl.resolve(), out, args.default_package, dynamic=args.dynamic_package,
                          combined=args.combined_linkage, timeout=args.timeout)
        (out / "checks.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
        print(out / "checks.json")
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xjwt verification failed: {error}\n")


if __name__ == "__main__":
    main()
