"""Exercise the upstream private allocator in an isolated, source-only xllm test package."""

import argparse
import json
import os
from pathlib import Path
import shutil

from check_xjwt import run, sha256
from check_xllm_host import BINDINGS


def verify(xl, out):
    original = BINDINGS / "xllm"
    package = out / "packages/xllm"
    out.mkdir(parents=True)
    shutil.copytree(original, package)
    path = package / "xlang.package.json"
    manifest = json.loads(path.read_bytes())
    entries = manifest["artifact"]["cSources"]
    if entries.count("native/xllm.c") != 1:
        raise ValueError("expected exactly one xllm implementation")
    entries[entries.index("native/xllm.c")] = "test/allocator/instrumented.c"
    path.write_bytes((json.dumps(manifest, indent=2) + "\n").encode())
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent))
    source = package / "test/allocator/failures.xl"
    args = [source, "--inc-path", source.parent]
    image = out / ("check.exe" if os.name == "nt" else "check")
    inputs = out / "inputs.json"
    expected = "xllm provider allocation rollback and retry passed"
    if run([xl, "run", *args], out, env, timeout=240).strip() != expected:
        raise ValueError("unexpected xllm allocator JIT result")
    run([xl, "build", *args, "--input-report", inputs, "-o", image], out, env, timeout=300)
    trace = json.loads(inputs.read_bytes())
    used = {Path(row["path"]).resolve(): row["sha256"].lower() for row in trace["files"]}
    if not trace["complete"] or any(sha256(p) != h for p, h in used.items()):
        raise ValueError("incomplete or changed test inputs")
    for key in ("test/allocator/instrumented.c", "src/xllm.xl", "native/data.c", "vendor/xllm.h"):
        if used.get(package / key) != sha256(original / key):
            raise ValueError(f"wrong xllm allocator input {key}")
    for relative in ("native/xllm.c", "test/allocator/test_allocator.h", "test/allocator/failures.xl"):
        if sha256(original / relative) != sha256(package / relative):
            raise ValueError(f"wrong test fixture {relative}")
    clean = dict(env)
    clean.pop("XLANG_PACKAGE_PATH")
    for _ in range(6):
        if run([image], out, clean, timeout=90).strip() != expected:
            raise ValueError("unexpected xllm allocator standalone result")
    report = dict(compilerSha256=sha256(xl), imageSha256=sha256(image), inputsSha256=sha256(inputs),
                  testManifestSha256=sha256(path), jit=1, standalone=6, stdout=expected)
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")
    print(expected)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    verify(args.xl.resolve(), args.out.resolve())
