"""Stage all 25 XRT source packages together and type-check their lessons offline."""

import argparse
import json
import os
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_xrt_package_inputs import BINDINGS, audit, digest
from stage_xrt_source_package import stage


def stage_toolchain(xl, runtime):
    """Keep the compiler and the public C headers used by the packages together."""
    libraries = ("xlc.dll", "xl.dll") if os.name == "nt" else ("libxlc.so", "libxl.so")
    paths = [xl, *(xl.parent / n for n in libraries if (xl.parent / n).is_file())]
    for name in ("xrt.h", "xl_foreign_net.h", "xl_foreign_error.h"):
        header = xl.parent / "include" / name
        if not header.is_file():
            raise ValueError(f"missing public header beside {xl}: {header}")
        paths.append(header)

    hashes = {}
    for path in paths:
        key = path.relative_to(xl.parent)
        staged = runtime / key
        staged.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, staged)
        hashes[key.as_posix()] = digest(staged)
    return hashes


def check(xl, xrt, out, jobs, stamp=None):
    inputs = audit(xrt, stamp)
    out.mkdir(parents=True, exist_ok=False)
    runtime = out / ("win_x64" if os.name == "nt" else "linux_x64")
    runtime.mkdir()
    tools = stage_toolchain(xl, runtime)
    compiler = runtime / xl.name
    packages = {}
    examples = []
    for name, spec in inputs["products"].items():
        package = stage(name, runtime / "extlibs")
        lessons = sorted((package / "examples").rglob("*.xl"))
        if not lessons or digest(package / "xlang.package.json") != spec["manifestSha256"]:
            raise ValueError(f"missing lessons or stale package: {name}")
        for path in lessons:
            if digest(path) != digest(BINDINGS / name / path.relative_to(package)):
                raise ValueError(f"stale lesson: {path}")
        packages[name] = {"count": len(lessons), "manifestSha256": spec["manifestSha256"]}
        examples.extend(lessons)

    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)

    def verify(path):
        key = path.relative_to(runtime).as_posix()
        record = {"sha256": digest(path)}
        try:
            result = subprocess.run([compiler, "check", path], cwd=runtime, env=env,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
            record["passed"] = result.returncode == 0 and result.stdout.strip() == b"ok"
            if not record["passed"]:
                record["diagnostic"] = result.stdout.decode("utf8", "replace")[:1600]
                record["exitCode"] = result.returncode
        except subprocess.TimeoutExpired:
            record.update(passed=False, diagnostic="timeout")
        if not record["passed"]:
            print("failed", key, record["diagnostic"][:300], flush=True)
        return key, record

    with ThreadPoolExecutor(jobs) as pool:
        results = dict(pool.map(verify, examples))
    passed = sum(item["passed"] for item in results.values())
    data = dict(revision=inputs["revision"], scope="xl check only", packages=packages,
                toolchain=tools,
                examples=results, passed=passed, total=len(results))
    (out / "report.json").write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf8")
    print(f"{len(packages)} source packages, {passed}/{len(results)} lessons passed xl check")
    return passed == len(results)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--xrt", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--compiler-stamp", type=Path)
    parser.add_argument("--jobs", type=int, default=3)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    raise SystemExit(0 if check(args.xl.resolve(), args.xrt.resolve(), args.out.resolve(),
                                args.jobs, args.compiler_stamp) else 1)
