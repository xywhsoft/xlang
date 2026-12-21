"""Exercise the migrated lessons and applications against a staged global package tree."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shutil
import subprocess

from check_xrt_companions import check as compare_pairs
from check_xrt_examples import stage_toolchain
from check_xrt_http_apps import selected_packages, verify as verify_http
from check_xrt_http_c import check as check_http_c
from check_xrt_package_inputs import digest, member, read
from eco_packages import XRT_BINDINGS, digest as tree_hash
from stage_xrt_distribution import save
from stage_xrt_upgrade import DEPENDENTS, RETIRED, index


def check_lesson(xl, source, packages, lesson, work, timeout):
    name = lesson["extension"]["name"]
    folder = work / source.stem
    folder.mkdir(parents=True)
    env = dict(os.environ)
    for key in ("XLANG_PACKAGE_PATH", "XLANG_SDK_ROOT"):
        env.pop(key, None)

    def run(command, label, want):
        result = subprocess.run(command, cwd=folder, env=env, timeout=timeout, capture_output=True)
        (folder / (label + ".out")).write_bytes(result.stdout)
        (folder / (label + ".err")).write_bytes(result.stderr)
        if (result.returncode or result.stderr
                or result.stdout.decode("utf8").replace("\r\n", "\n") != want):
            raise ValueError(f"{source.name} {label} failed, see {folder}")

    binary = folder / ("example.exe" if os.name == "nt" else "example")
    inputs = folder / "inputs.json"
    run([xl, "check", source], "check", "ok\n")
    run([xl, "run", source], "jit", lesson["stdout"])
    run([xl, "build", source, "--input-report", inputs, "-o", binary], "build", "")
    data = read(inputs)
    files = {Path(row["path"]).resolve(): row["sha256"].lower() for row in data["files"]}
    if not data["complete"] or data.get("XLANG_PACKAGE_PATH"):
        raise ValueError(f"incomplete compiler inputs for {source}")
    required = [source, packages / name / "xlang.package.json"]
    required.extend(member(source.parent, key) for key in lesson.get("files", ()))
    selected = []
    for manifest in (path for path in files if path.name == "xlang.package.json"):
        if not manifest.is_relative_to(packages):
            raise ValueError(f"unexpected external dependency {manifest}")
        if manifest.parent.parent == packages:
            selected.append(manifest.parent.name)
    _, archives = selected_packages(packages, selected, files)
    if name in DEPENDENTS and not {"xhttp-client", "xhttp-policy", "xhttp"} <= set(selected):
        raise ValueError(f"incomplete HTTP dependency chain for {source}")
    if RETIRED.intersection(selected):
        raise ValueError(f"legacy dependency in {source}")
    for path in required:
        if files.get(path.resolve()) != digest(path):
            raise ValueError(f"expected installed input {path}")
    run([binary], "aot", lesson["stdout"])
    return dict(sourceSha256=digest(source), packages=sorted(selected), archives=archives,
                binarySha256=digest(binary),
                inputsSha256=digest(inputs), outputSha256=digest(folder / "aot.out"))


def verify(xl, upgrade, out, jobs, timeout):
    if out.is_relative_to(upgrade) or out.is_relative_to(xl.parent):
        raise ValueError("choose an output outside both inputs")
    report = read(upgrade / "report.json")
    source = upgrade / "runtime"
    if tree_hash(source) != report["runtimeSha256"]:
        raise ValueError("staged migration changed")
    out.mkdir(parents=True)
    platform = "win_x64" if os.name == "nt" else "linux_x64"
    runtime = out / platform
    shutil.copytree(source, runtime)
    if tree_hash(runtime) != report["runtimeSha256"]:
        raise ValueError("installed package or example changed during copy")
    tools = stage_toolchain(xl, runtime)
    compiler = runtime / xl.name
    packages = runtime / "extlibs"
    expected = set(XRT_BINDINGS) | set(DEPENDENTS)
    installed = index(packages)
    if (len(installed) != report["total"] or not expected <= installed.keys()
            or RETIRED.intersection(installed)):
        raise ValueError("incorrect global package set")
    examples = runtime / "examples"
    learn = examples / "learn"
    lessons = read(learn / "catalog.json")["lessons"]
    selected = [row for row in lessons if row.get("extension", {}).get("name") in expected]
    if not selected or len(lessons) != report["lessons"]:
        raise ValueError("incorrect global lesson catalog")
    skipped = [r["path"] for r in selected if platform not in r.get("platforms", [platform])]

    def exercise(row):
        key = row["path"]
        try:
            result = check_lesson(compiler, member(learn, key), packages, row,
                                  out / "lessons" / Path(key).parent, timeout)
        except (OSError, KeyError, ValueError, subprocess.SubprocessError) as error:
            result = {"error": str(error)}
        print(key, result.get("error", "passed"), flush=True)
        return key, result

    with ThreadPoolExecutor(jobs) as pool:
        results = dict(pool.map(exercise, (r for r in selected if r["path"] not in skipped)))
    passed = sum("error" not in row for row in results.values())
    save(out / "lessons.json", dict(toolchain=tools, runtimeSha256=report["runtimeSha256"],
                                    selected=len(selected), skipped=skipped, passed=passed, results=results))
    print(f"{passed}/{len(results)} lessons passed, skipped {len(skipped)} for this platform")
    compare_pairs(compiler, out / "pairs", timeout)
    verify_http(compiler, examples / "http_apps", out / "http", timeout)
    check_http_c(compiler, out / "http-c", timeout)
    if tree_hash(packages) != tree_hash(source / "extlibs"):
        raise ValueError("packages changed during validation")
    return passed == len(results)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--upgrade", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    if args.jobs < 1 or args.timeout < 1:
        parser.error("use positive --jobs and --timeout")
    try:
        ok = verify(args.xl.resolve(), args.upgrade.resolve(), args.out.resolve(), args.jobs, args.timeout)
    except (OSError, KeyError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, f"XRT migration checks failed: {error}\n")
    raise SystemExit(0 if ok else 1)
