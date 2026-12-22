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
from stage_xjwt_dynamic import exports_from_binary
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


def check_host(sdk, packages, names, native_sdks):
    """Match both linkage manifests against the runtime that will execute the lessons."""
    platform = "win_x64" if os.name == "nt" else "linux_x64"
    library = member(sdk, "xl.dll" if os.name == "nt" else "libxl.so")
    header = member(sdk, "include/xrt.h")
    before = digest(library)
    header_hash = digest(header)
    exports = set(exports_from_binary(library, sdk, os.environ.copy()))
    if not exports:
        raise ValueError(f"cannot read runtime exports from {library}")
    required = {}
    incompatible = set(native_sdks) - set(names)
    native_count = 0
    for name in sorted(names):
        root = member(packages, name, True)
        main = read(member(root, "xlang.package.json"))
        manifests = [main]
        native = main.get("native")
        if native:
            native_count += 1
            manifests.append(read(member(root, native["variants"]["static"])))
            if native_sdks.get(name) != {"platform": platform, "sdkXrtHeaderSha256": header_hash}:
                incompatible.add(name)
        elif name in native_sdks:
            incompatible.add(name)
        for index_in_package, manifest in enumerate(manifests):
            if manifest["name"] != name:
                raise ValueError(f"unexpected variant for {name}")
            if native:
                if manifest["native"]["linkage"] != ("dynamic", "static")[index_in_package]:
                    raise ValueError(f"unexpected native linkage for {name}")
                if manifest["native"]["platform"] != platform:
                    incompatible.add(name)
            symbols = manifest["artifact"].get("runtimeSymbols", [])
            if not isinstance(symbols, list) or not all(isinstance(key, str) and key for key in symbols):
                raise ValueError(f"invalid runtimeSymbols for {name}")
            for key in symbols:
                required.setdefault(key, set()).add(name)
    issues = [f"{key} ({', '.join(sorted(required[key]))})" for key in sorted(required.keys() - exports)]
    errors = []
    if issues:
        errors.append("missing runtime exports " + ", ".join(issues))
    if incompatible:
        errors.append("native SDK or platform mismatch, restage " + ", ".join(sorted(incompatible)))
    if digest(library) != before or digest(header) != header_hash:
        errors.append("SDK changed during host check")
    if errors:
        raise ValueError(f"{library} " + " / ".join(errors))
    return dict(platform=platform, librarySha256=before, sdkXrtHeaderSha256=header_hash,
                nativePackages=native_count, runtimeSymbols={k: sorted(v) for k, v in sorted(required.items())})


def verify(xl, upgrade, out, jobs, timeout, *, host_only=False):
    if out.is_relative_to(upgrade) or out.is_relative_to(xl.parent):
        raise ValueError("choose an output outside both inputs")
    report = read(upgrade / "report.json")
    source = upgrade / "runtime"
    if tree_hash(source) != report["runtimeSha256"]:
        raise ValueError("staged migration changed")
    host = check_host(xl.parent, source / "extlibs", XRT_BINDINGS, report.get("nativeSdks", {}))
    out.mkdir(parents=True)
    save(out / "host.json", host)
    print(f"{len(host['runtimeSymbols'])} runtime symbols and {host['nativePackages']} native SDKs matched")
    if host_only:
        return True
    platform = host["platform"]
    runtime = out / platform
    shutil.copytree(source, runtime)
    if tree_hash(runtime) != report["runtimeSha256"]:
        raise ValueError("installed package or example changed during copy")
    tools = stage_toolchain(xl, runtime)
    library = "xl.dll" if os.name == "nt" else "libxl.so"
    if tools[library] != host["librarySha256"] or tools["include/xrt.h"] != host["sdkXrtHeaderSha256"]:
        raise ValueError("runtime or SDK changed after host check")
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
    parser.add_argument("--host-only", action="store_true",
                        help="check runtime exports and native SDK compatibility without running programs")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    if args.jobs < 1 or args.timeout < 1:
        parser.error("use positive --jobs and --timeout")
    try:
        ok = verify(args.xl.resolve(), args.upgrade.resolve(), args.out.resolve(), args.jobs, args.timeout,
                    host_only=args.host_only)
    except (OSError, KeyError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, f"XRT migration checks failed: {error}\n")
    raise SystemExit(0 if ok else 1)
