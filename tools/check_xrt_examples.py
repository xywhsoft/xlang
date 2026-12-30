"""Stage all 25 XRT packages together and type-check their lessons offline."""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory

from check_xrt_package_inputs import BINDINGS, ROOT, audit, digest, member
from stage_xrt_source_package import stage
from xrt_example_guide import example_layout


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


def copy_kit(kit, runtime, inputs, header):
    """Copy the assembled bytes, including native-only lessons and the offline guides."""
    from eco_packages import digest as tree_hash

    data = json.loads((kit / "report.json").read_bytes())
    packages = data["packages"]
    source = kit / "runtime"
    if (data["revision"] != inputs["revision"] or packages.keys() != inputs["products"].keys()
            or {p.name for p in source.iterdir()} != {"examples", "extlibs"}
            or {p.name for p in (source / "extlibs").iterdir()} != packages.keys()
            or tree_hash(source) != data["runtimeSha256"]):
        raise ValueError("kit differs from its report or the audited XRT revision")
    for name, row in packages.items():
        package = source / "extlibs" / name
        if tree_hash(package) != row["sha256"]:
            raise ValueError(f"package digest mismatch for {name}")
        native = row.get("native")
        if native:
            if native["platform"] != runtime.name or native["sdkXrtHeaderSha256"] != digest(header):
                raise ValueError(f"compiler SDK does not match {name}")
            for kind in ("shared", "static"):
                provider = native[kind]
                if digest(member(package, provider["file"])) != provider["sha256"]:
                    raise ValueError(f"{name} {kind} provider changed")
    if packages.get("xllm-session", {}).get("native"):
        from check_xllm_host import check_session_contract
        check_session_contract(source / "extlibs")
    if packages.get("xwork", {}).get("native"):
        from check_xwork import check_work_contract
        check_work_contract(source / "extlibs")
    shutil.copytree(source, runtime)
    if tree_hash(runtime) != data["runtimeSha256"]:
        raise ValueError("kit changed during staging")
    return data


def kit_lesson_sources(name, *, native, bindings, root):
    """Map installed lesson paths to their checkout files, including native MQTT imports."""
    source = bindings / name
    expected = {}
    roots = [source]
    if name == "xmqtt" and native:
        roots.append(source / "hosted")
        fixture = root / "examples/learn/stdlib/21-tls/tls_lesson_identity.xl"
        expected[Path("examples") / fixture.name] = fixture
    for folder in roots:
        for path in (folder / "examples").rglob("*.xl"):
            relative = path.relative_to(folder)
            if relative in expected:
                raise ValueError(f"duplicate example {relative}")
            expected[relative] = path
    return expected


def check_kit_lessons(package, lessons, row):
    """Match every lesson to a source input, allowing normalized line endings."""
    expected = kit_lesson_sources(package.name, native=row.get("native"), bindings=BINDINGS, root=ROOT)
    if len(lessons) != row["examples"] or {p.relative_to(package) for p in lessons} != expected.keys():
        raise ValueError(f"incomplete example set for {package.name}")
    for path in lessons:
        original = expected[path.relative_to(package)].read_bytes()
        installed = path.read_bytes()
        if installed.replace(b"\r\n", b"\n") != original.replace(b"\r\n", b"\n"):
            raise ValueError(f"stale lesson: {path}")


def type_check(compiler, path, env, timeout):
    record = {}
    try:
        result = subprocess.run([compiler, "check", path], cwd=compiler.parent, env=env,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
        record["passed"] = result.returncode == 0 and result.stdout.strip() == b"ok"
        if not record["passed"]:
            record["diagnostic"] = result.stdout.decode("utf8", "replace")[:1600]
            record["exitCode"] = result.returncode
    except subprocess.TimeoutExpired:
        record.update(passed=False, diagnostic="timeout")
    return record


def check_combined_imports(compiler, packages, out, env, timeout):
    """Detect type collisions that require multiple packages in one compilation."""
    names = sorted(packages)
    if not names or any(not re.fullmatch(r"x[a-z0-9]+(?:-[a-z0-9]+)*", name) for name in names):
        raise ValueError("invalid XRT import list")
    probe = out / "combined-imports.xl"
    lines = [f'import "{name}" as xrt_pkg_{i}' for i, name in enumerate(names)]
    lines.extend(("", "func main(...) as int", "    return 0", "end", ""))
    probe.write_bytes("\n".join(lines).encode("ascii"))
    result = type_check(compiler, probe, env, timeout)
    if not result["passed"]:
        code = result.get("exitCode", "timeout")
        raise ValueError(f"combined XRT imports failed ({code}): {result['diagnostic']}")
    return dict(packages=names, sha256=digest(probe), passed=True)


def check(xl, xrt, out, jobs, stamp=None, *, kit=None, timeout=120, report_only=False,
          restore_from=None, progress_every=0):
    if restore_from is not None and kit is None:
        raise ValueError("restoring a check report requires the original kit")
    if progress_every < 0:
        raise ValueError("negative progress interval")
    if kit and out.resolve().is_relative_to(kit.resolve()):
        raise ValueError("stage outside the input kit")
    if out.exists() or out.is_symlink():
        raise FileExistsError(f"output already exists: {out}")
    inputs = audit(xrt, stamp)
    out.parent.mkdir(parents=True, exist_ok=True)
    # A complete SDK is also an input to the example browser and execution checks.
    # Publish it only after validation. Failed or report-only runs never need a copy.
    with TemporaryDirectory(dir=out.parent.resolve(), prefix="lessons-") as scratch:
        work = Path(scratch)
        runtime = work / ("win_x64" if os.name == "nt" else "linux_x64")
        data = check_stage(xl, inputs, kit, runtime, jobs, timeout,
                           restore_from=restore_from, progress_every=progress_every)
        passed = data["passed"] == data["total"]
        report = work / "report.json"
        report.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf8")
        out.mkdir()
        report.rename(out / report.name)
        if passed and not report_only:
            probe = work / "combined-imports.xl"
            probe.rename(out / probe.name)
            runtime.rename(out / runtime.name)
    return passed


def check_stage(xl, inputs, kit, runtime, jobs, timeout, *, restore_from=None, progress_every=0):
    installed = None
    if kit:
        installed = copy_kit(kit, runtime, inputs, xl.parent / "include/xrt.h")
    else:
        runtime.mkdir()
    tools = stage_toolchain(xl, runtime)
    compiler = runtime / xl.name
    packages = {}
    examples = []
    for name, spec in inputs["products"].items():
        package = runtime / "extlibs" / name if installed else stage(name, runtime / "extlibs")
        lessons = sorted((package / "examples").rglob("*.xl"))
        manifest = digest(package / "xlang.package.json")
        if not lessons:
            raise ValueError(f"missing lessons: {name}")
        packages[name] = {"count": len(lessons), "manifestSha256": manifest}
        if installed:
            item = installed["packages"][name]
            check_kit_lessons(package, lessons, item)
            if item.get("native"):
                packages[name]["static"] = item["native"]["static"]
        elif manifest != spec["manifestSha256"] or any(
                digest(path) != digest(BINDINGS / name / path.relative_to(package)) for path in lessons):
            raise ValueError(f"stale package or lesson: {name}")
        examples.extend(lessons)

    products = installed["packages"] if installed else {
        name: {"examples": row["count"]} for name, row in packages.items()
    }
    root = runtime / "extlibs"
    _, _, helpers, counts = example_layout(root, products)
    if installed and "exampleCounts" in installed and installed["exampleCounts"] != counts:
        raise ValueError("program and support file counts differ from the staged guide")

    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    env.pop("XLANG_SDK_ROOT", None)

    with TemporaryDirectory(dir=runtime.parent, prefix="imports-") as tmp:
        active = dict(env, TEMP=tmp, TMP=tmp, TMPDIR=tmp)
        combined = check_combined_imports(compiler, packages, runtime.parent, active, timeout)

    # Only a complete, trusted original report can supply lesson results. The
    # combined-import probe above is always a new compilation, outside the count.
    previous = None
    if restore_from is not None:
        if not installed:
            raise ValueError("restoring a check report requires the original kit")
        raw = restore_from.read_bytes()
        previous = json.loads(raw)
        if not isinstance(previous, dict) or not isinstance(previous.get("examples"), dict):
            raise ValueError("invalid prior lesson report")

    def verify(path):
        key = path.relative_to(runtime).as_posix()
        role = "support" if path.relative_to(root).as_posix() in helpers else "program"
        record = {"sha256": digest(path), "role": role}
        if previous is not None:
            checked = previous["examples"].get(key)
            if (not isinstance(checked, dict) or checked.get("passed") is not True
                    or checked != dict(record, passed=True)):
                raise ValueError(f"missing, failed or changed lesson in prior report: {key}")
            return key, checked
        with TemporaryDirectory(dir=runtime.parent, prefix="check-") as tmp:
            active = dict(env, TEMP=tmp, TMP=tmp, TMPDIR=tmp)
            record.update(type_check(compiler, path, active, timeout))
        if not record["passed"]:
            print("failed", key, record["diagnostic"][:300], flush=True)
        return key, record

    with ThreadPoolExecutor(jobs) as pool:
        results = {}
        for number, (key, record) in enumerate(pool.map(verify, examples), 1):
            results[key] = record
            if progress_every and (number % progress_every == 0 or number == len(examples)):
                action = "Compared" if previous is not None else "Checked"
                print(f"{action} {number}/{len(examples)} lesson files", flush=True)
    passed = sum(item["passed"] for item in results.values())
    data = dict(revision=inputs["revision"], scope="xl check only", packages=packages,
                toolchain=tools, exampleCounts=counts, combinedImports=combined,
                examples=results, passed=passed, total=len(results))
    if installed:
        from eco_packages import digest as tree_hash
        data["kitSha256"] = installed["runtimeSha256"]
        data["extlibsSha256"] = tree_hash(runtime / "extlibs")
        if data["extlibsSha256"] != tree_hash(kit / "runtime/extlibs"):
            raise ValueError("installed package changed during checks")
    if previous is not None:
        # Compare the entire receipt, including static providers, compiler,
        # headers, roles and counts. JSON comparison distinguishes true from 1.
        if json.dumps(data, sort_keys=True) != json.dumps(previous, sort_keys=True):
            raise ValueError("prior report differs from the checked kit, SDK or lesson inventory")
        if any(digest(runtime / key) != value for key, value in tools.items()):
            raise ValueError("staged toolchain changed while restoring checks")
        data["restoredFromSha256"] = hashlib.sha256(raw).hexdigest()
        print(f"Restored {len(results)} prior lesson checks and rechecked combined imports")
        return data
    programs = sum(row["programs"] for row in counts.values())
    print(f"{len(packages)} packages, {passed}/{len(results)} files passed xl check "
          f"(programs {programs}, support files {len(helpers)})")
    return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--xrt", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--compiler-stamp", type=Path)
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--restore-from", type=Path, metavar="REPORT",
                        help="restore a trusted, complete xl check report for the exact same kit and SDK, "
                             "rerunning the combined import check")
    parser.add_argument("--progress-every", type=int, default=0, metavar="N",
                        help="report progress every N lesson files, excluding the combined import probe")
    parser.add_argument("--report-only", action="store_true",
                        help="keep report.json only, without the checked SDK for subsequent tools")
    parser.add_argument("--kit", type=Path, help="verify a stage_xrt_distribution.py output directory")
    parser.add_argument("--timeout", type=int, default=120, help="seconds per xl check")
    args = parser.parse_args()
    if args.restore_from and not args.kit:
        parser.error("--restore-from requires --kit")
    if args.progress_every < 0:
        parser.error("--progress-every must be nonnegative")
    if args.jobs < 1 or args.timeout < 1:
        parser.error("--jobs and --timeout must be positive")
    raise SystemExit(0 if check(args.xl.resolve(), args.xrt.resolve(), args.out.resolve(),
                                args.jobs, args.compiler_stamp, kit=args.kit,
                                timeout=args.timeout, report_only=args.report_only,
                                restore_from=args.restore_from, progress_every=args.progress_every) else 1)
