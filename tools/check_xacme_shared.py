"""Build an XACME consumer module and exercise it in a native shared-library host."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

from check_xjwt import run, sha256
from check_xjwt_artifacts import SHARED_HOST


PACKAGE = Path(__file__).resolve().parents[1] / "lib/bindings/xacme"


def verify(xl, out):
    package = xl.parent / "extlibs/xacme"
    for relative in ("upstream/source.json", "upstream/xacme.h"):
        if sha256(package / relative) != sha256(PACKAGE / relative):
            raise ValueError(f"the staged XACME package differs from the source input: {relative}")
    for relative in ("xlang.package.json", "src/xacme.xl", "include/xacme_provider.h"):
        if (package / relative).read_text(encoding="utf-8") != (PACKAGE / relative).read_text(encoding="utf-8"):
            raise ValueError(f"the staged XACME package differs from the source input: {relative}")

    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    out.mkdir(parents=True, exist_ok=False)
    source = PACKAGE / "test/ffi_export.xl"
    library = out / ("xacme-consumer.dll" if os.name == "nt" else "xacme-consumer.so")
    report = out / "shared-inputs.json"
    run([xl, "build", source, "--shared", "-o", library, "--input-report", report], out, env)
    inputs = json.loads(report.read_bytes())
    files = {Path(row["path"]).resolve(): row["sha256"].lower() for row in inputs["files"]}
    expected = [package / name for name in ("xlang.package.json", "src/xacme.xl", "include/xacme_provider.h")]
    if (not inputs["complete"] or inputs.get("XLANG_PACKAGE_PATH")
            or any(files.get(path) != sha256(path) for path in expected)):
        raise ValueError("the consumer module did not use the staged default XACME package")
    host = SHARED_HOST.replace("xjwt_delivery_check", "xacme_delivery_check")
    run([sys.executable, "-B", "-c", host, library], out, env)

    runtime_names = ("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so")
    return {
        "compilerVersion": run([xl, "--version"], out, env),
        "toolchainSha256": {path.name: sha256(path) for path in [xl, *(xl.parent / name for name in runtime_names)]},
        "upstreamRevision": json.loads((package / "upstream/source.json").read_bytes())["revision"],
        "packageManifestSha256": sha256(package / "xlang.package.json"),
        "inputReportSha256": sha256(report),
        "consumerSha256": sha256(library),
        "driverSourceSha256": sha256(source),
        "passed": ["default import", "native host module init", "two exported calls", "checked unit", "unload"],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        out = args.out.resolve()
        result = verify(args.xl.resolve(), out)
        (out / "checks.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(out / "checks.json")
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xacme shared consumer verification failed: {error}\n")


if __name__ == "__main__":
    main()
