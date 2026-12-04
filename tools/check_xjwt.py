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


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command, cwd, env, expected=None, *, timeout=120):
    result = subprocess.run(command, cwd=cwd, env=env, capture_output=True, text=True,
                            encoding="utf-8", errors="replace", timeout=timeout)
    if result.returncode or (expected is not None and result.stdout.strip() != expected):
        raise RuntimeError(f"{' '.join(map(str, command))}\n{result.stdout}{result.stderr}")
    return result.stdout.strip()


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


def prepare_dynamic_deployment(binary, image, cwd, env, run_command):
    copied = cwd / image.name
    shutil.copy2(image, copied)
    pe = os.name == "nt"
    table = run_command(["objdump", "-p", binary], cwd, env)
    imports = re.findall(r"^\s*(?:DLL Name:|NEEDED)\s+(\S+)", table, re.M)
    if copied.name not in imports or any(name in imports for name in ("xl.dll", "xlc.dll", "libxl.so", "libxlc.so")):
        raise ValueError(f"{binary} does not import the expected standalone xjwt image")
    if not pe:
        env = dict(env, LD_LIBRARY_PATH=str(cwd))
        loaded = run_command(["ldd", binary], cwd, env)
        if not any(line.split()[:3] == [copied.name, "=>", str(copied)] for line in loaded.splitlines()):
            raise ValueError(f"{binary} did not resolve xjwt from its deployment directory")
    return env, imports


def verify(xl, out, default_package=False, *, dynamic=False, timeout=120):
    if dynamic and not default_package:
        raise ValueError("dynamic verification requires the default package")
    baseline = json.loads(BASELINE.read_text(encoding="utf-8"))
    product = baseline["products"]["xjwt"]
    package = xl.parent / "extlibs/xjwt" if default_package else PACKAGE
    image = dynamic_image(package) if dynamic else None
    native_args = ["--native-linkage", "dynamic"] if dynamic else []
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
        ("test/pem_and_claims.xl", keys, "xjwt PEM and claims checks passed"),
        ("test/key_and_jwks_lifetime.xl", [*keys[:2], jwks],
         "xjwt key and JWKS lifetime checks passed"),
        ("test/config_and_decode.xl", [keys[0], jwks],
         "xjwt configuration and decode checks passed"),
        ("test/allocation_failures.xl", [keys[1], jwks],
         "xjwt binding allocation failure checks passed"),
    ]
    builds = {}
    for relative, arguments, expected in cases:
        source = PACKAGE / relative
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
        if image is not None:
            if image not in loaded or (package / "native/xjwt.c").resolve() in loaded:
                raise ValueError(f"{relative} did not build with the staged xjwt shared library")
            deploy_env, imports = prepare_dynamic_deployment(binary, image, deploy, deploy_env, run_command)
        run_command([binary, *arguments], deploy, deploy_env, expected)
        builds[relative] = {
            "passed": ["check", "JIT", "standalone AOT"],
            "aotSha256": sha256(binary),
            "inputReportSha256": sha256(inputs),
            "generatedCSha256": sha256(emitted),
        }
        if imports is not None:
            builds[relative]["nativeImports"] = imports
        print(f"{source.name}: check, JIT and standalone AOT passed")

    examples = {"sign_and_verify.xl": "account-42", "require_issuer_and_audience.xl": "example-service"}
    for filename, expected in examples.items():
        run_command([xl, "run", package / "examples" / filename, *native_args], out, package_env, expected)
        print(f"{filename}: JIT passed")
    toolchain = [xl, *(xl.parent / name for name in
                       (("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so")))]
    return {
        "upstreamRevision": baseline["revision"],
        "version": run_command([xl, "--version"], out, standalone_env),
        "toolchainSha256": {path.name: sha256(path) for path in toolchain},
        "fixtureSha256": {Path(path).name: sha256(Path(path)) for path in [*keys, jwks]},
        "cases": builds,
        "examples": list(examples),
        "checkedConstants": len(native_constants),
        "defaultPackage": str(package) if default_package else None,
        **({"nativeImageSha256": sha256(image)} if image is not None else {}),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="new verification directory")
    parser.add_argument("--default-package", action="store_true", help="use extlibs/xjwt next to xl")
    parser.add_argument("--dynamic-package", action="store_true", help="require the staged native xjwt DLL/DSO")
    parser.add_argument("--timeout", type=int, default=120, help="maximum seconds per compiler or test command")
    args = parser.parse_args()
    if args.dynamic_package and not args.default_package:
        parser.error("--dynamic-package requires --default-package")
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    try:
        out = args.out.resolve()
        evidence = verify(args.xl.resolve(), out, args.default_package, dynamic=args.dynamic_package, timeout=args.timeout)
        (out / "checks.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
        print(out / "checks.json")
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xjwt verification failed: {error}\n")


if __name__ == "__main__":
    main()
