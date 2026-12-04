"""Check the xjwt source candidate with an actual xlang compiler."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parents[1]
BINDINGS = ROOT / "lib/bindings"
PACKAGE = BINDINGS / "xjwt"
BASELINE = ROOT / "dev/extlibs/xrt-integration/upstream.json"


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command, cwd, env, expected=None):
    result = subprocess.run(command, cwd=cwd, env=env, capture_output=True, text=True,
                            encoding="utf-8", errors="replace", timeout=120)
    if result.returncode or (expected is not None and result.stdout.strip() != expected):
        raise RuntimeError(f"{' '.join(map(str, command))}\n{result.stdout}{result.stderr}")
    return result.stdout.strip()


def verify(xl, out):
    baseline = json.loads(BASELINE.read_text(encoding="utf-8"))
    product = baseline["products"]["xjwt"]
    header = PACKAGE / "vendor/xjwt.h"
    if sha256(header) != product["implementationHeader"]["sha256"]:
        raise ValueError("xjwt.h differs from the upstream baseline")
    if sha256(PACKAGE / "vendor/LICENSE") != baseline["rootLicense"]["sha256"]:
        raise ValueError("the xjwt license differs from the upstream baseline")
    native_constants = re.findall(
        r"^(?:#define +|[ \t]*)(XJWT_(?:VERSION|ALG|ERROR)_\w+)(?:\s*=\s*| +)(-?\d+)",
        header.read_text(encoding="utf-8"), re.M,
    )
    language_constants = re.findall(
        r"^export const c_int (XJWT_\w+) = (-?\d+)$",
        (PACKAGE / "src/constants.xl").read_text(encoding="utf-8"), re.M,
    )
    if len(native_constants) != 22 or sorted(native_constants) != sorted(language_constants):
        raise ValueError("the xjwt version, algorithm or error constants differ from upstream")

    standalone_env = dict(os.environ)
    standalone_env.pop("XLANG_PACKAGE_PATH", None)
    package_env = dict(standalone_env, XLANG_PACKAGE_PATH=str(BINDINGS))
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
        run([xl, "check", source], out, package_env, "ok")
        run([xl, "run", source, *cli_args], out, package_env, expected)

        # Execute with only the deployed program in its working directory.
        deploy = out / source.stem
        deploy.mkdir()
        binary = deploy / ("check.exe" if os.name == "nt" else "check")
        inputs = out / f"{source.stem}-input.json"
        emitted = out / f"{source.stem}.c"
        run([xl, "cgen", source, "--emit", emitted], out, package_env)
        run([xl, "build", source, "-o", binary, "--input-report", inputs], out, package_env)
        run([binary, *arguments], deploy, standalone_env, expected)
        builds[relative] = {
            "passed": ["check", "JIT", "standalone AOT"],
            "aotSha256": sha256(binary),
            "inputReportSha256": sha256(inputs),
            "generatedCSha256": sha256(emitted),
        }
        print(f"{source.name}: check, JIT and standalone AOT passed")

    examples = {"sign_and_verify.xl": "account-42", "require_issuer_and_audience.xl": "example-service"}
    for filename, expected in examples.items():
        run([xl, "run", PACKAGE / "examples" / filename], out, package_env, expected)
        print(f"{filename}: JIT passed")
    toolchain = [xl, *(xl.parent / name for name in
                       (("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so")))]
    return {
        "upstreamRevision": baseline["revision"],
        "version": run([xl, "--version"], out, standalone_env),
        "toolchainSha256": {path.name: sha256(path) for path in toolchain},
        "fixtureSha256": {Path(path).name: sha256(Path(path)) for path in [*keys, jwks]},
        "cases": builds,
        "examples": list(examples),
        "checkedConstants": len(native_constants),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="new verification directory")
    args = parser.parse_args()
    try:
        out = args.out.resolve()
        evidence = verify(args.xl.resolve(), out)
        (out / "checks.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
        print(out / "checks.json")
    except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xjwt verification failed: {error}\n")


if __name__ == "__main__":
    main()
