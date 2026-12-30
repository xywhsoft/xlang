"""Exercise the migrated lessons and applications against a staged global package tree."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from check_xrt_companions import check as compare_pairs
from check_xrt_examples import stage_toolchain
from check_xrt_http_apps import selected_packages, verify as verify_http
from check_xrt_http_c import check as check_http_c
from check_xrt_package_inputs import ROOT, digest, member, read
from eco_packages import XRT_BINDINGS, digest as tree_hash
from stage_xjwt_dynamic import exports_from_binary
from stage_xrt_distribution import save
from stage_xrt_upgrade import DEPENDENTS, RETIRED, index


def check_program(xl, source, packages, folder, timeout, *, stdout, required_packages, helpers=()):
    """Run an isolated consumer and prove which installed manifests and archives it used."""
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
            detail = (result.stderr or result.stdout).decode("utf8", "replace").strip()[:500]
            raise ValueError(f"{source.name} {label} failed (exit {result.returncode})\n{detail}")

    binary = folder / ("example.exe" if os.name == "nt" else "example")
    inputs = folder / "inputs.json"
    run([xl, "check", source], "check", "ok\n")
    run([xl, "run", source], "jit", stdout)
    run([xl, "build", source, "--input-report", inputs, "-o", binary], "build", "")
    data = read(inputs)
    files = {Path(row["path"]).resolve(): row["sha256"].lower() for row in data["files"]}
    if not data["complete"] or data.get("XLANG_PACKAGE_PATH"):
        raise ValueError(f"incomplete compiler inputs for {source}")
    required = [source, *(member(source.parent, key) for key in helpers)]
    selected = []
    for manifest in (path for path in files if path.name == "xlang.package.json"):
        if not manifest.is_relative_to(packages):
            raise ValueError(f"unexpected external dependency {manifest}")
        if manifest.parent.parent == packages:
            selected.append(manifest.parent.name)
    _, archives = selected_packages(packages, selected, files)
    missing = sorted(set(required_packages) - set(selected))
    if missing:
        raise ValueError(f"missing installed packages for {source}: {', '.join(missing)}")
    if RETIRED.intersection(selected):
        raise ValueError(f"legacy dependency in {source}")
    for path in required:
        if files.get(path.resolve()) != digest(path):
            raise ValueError(f"expected installed input {path}")
    run([binary], "aot", stdout)
    return dict(sourceSha256=digest(source), packages=sorted(selected), archives=archives,
                binarySha256=digest(binary),
                inputsSha256=digest(inputs), outputSha256=digest(folder / "aot.out"))


def check_lesson(xl, source, packages, lesson, work, timeout):
    name = lesson["extension"]["name"]
    required = {name}
    if name in DEPENDENTS:
        required.update(("xhttp-client", "xhttp-policy", "xhttp"))
    return check_program(xl, source, packages, work / source.stem, timeout,
                         stdout=lesson["stdout"], required_packages=required, helpers=lesson.get("files", ()))


def check_combined(xl, packages, out, timeout, native_sdks):
    """Exercise shared native types in a single program before running the individual lessons."""
    fixture = ROOT / "test/cases/xlir_extlib_xrt25_imports.xl"
    source = out / fixture.name
    shutil.copyfile(fixture, source)
    result = check_program(xl, source, packages, out / "combined", timeout,
                           stdout="xrt import check\n", required_packages=XRT_BINDINGS)
    if set(result["packages"]) != set(XRT_BINDINGS) or set(result["archives"]) != set(native_sdks):
        raise ValueError("unexpected package or archive selection in combined import program")
    return result


def acme_runtime_symbols(root, artifact):
    """Read the installed XACME declarations, including private constructors and drops."""
    sources = artifact.get("xlSources")
    if not isinstance(sources, list) or not sources:
        raise ValueError("missing XACME binding sources")
    # XACME calls the resident runtime directly. It has no native provider manifest.
    declaration = re.compile(
        r'(?m)^[ \t]*(?:(?:export|private|static)[ \t]+)*extern[ \t]+"([A-Za-z_]\w*)"[ \t]+'
        r'(?:@\w+[ \t]+)*(?:func|get|set|create|destroy)\b')
    symbols = set()
    for path in sources:
        text = member(root, path).read_text(encoding="utf-8-sig")
        symbols.update(declaration.findall(text))
        # The inline adapter is compiled into the caller. Only its callee
        # must be exported by the installed runtime.
        if re.search(r'(?m)^\s*static\s+extern\s+"xlAcmeProviderIndex"', text):
            if "include" not in artifact.get("includeDirs", []):
                raise ValueError("missing XACME provider include directory")
            header = member(root, "include/xacme_provider.h").read_text(encoding="utf-8-sig")
            if not re.search(r'(?m)^extern\s+int64_t\s+xl6AcmeProviderIndexV1\s*\(xstrview\);', header):
                raise ValueError("missing XACME provider lookup declaration")
            symbols.add("xl6AcmeProviderIndexV1")
    if not symbols:
        raise ValueError("missing XACME resident declarations")
    return symbols


def compiler_requirements(sdk):
    """Track generated calls separately from package manifest dependencies."""
    name = "xlc.dll" if os.name == "nt" else "libxlc.so"
    if not (sdk / name).is_file():
        return None, [], []
    library = member(sdk, name)
    before = digest(library)
    exports = set(exports_from_binary(library, sdk, os.environ.copy()))
    if not exports:
        raise ValueError(f"cannot read compiler exports from {library}")
    if digest(library) != before:
        raise ValueError("compiler library changed during host check")
    # Keep matched older pairs usable. A compiler without the direct
    # entry still lowers all synchronous functions to closure calls.
    entries = ("xl6SyncCallbackBeginV1", "xl6SyncCallbackBeginDirectV1")
    reads = ("xl6ArrayReadForeignViewV1",)
    return before, [key for key in entries if key in exports], [key for key in reads if key in exports]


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
    compiler_hash, callbacks, reads = compiler_requirements(sdk)
    required = {}
    incompatible = set(native_sdks) - set(names)
    native_count = 0
    for name in sorted(names):
        root = member(packages, name, True)
        main = read(member(root, "xlang.package.json"))
        manifests = [main]
        native = main.get("native")
        if name == "xacme":
            for key in acme_runtime_symbols(root, main["artifact"]):
                required.setdefault(key, set()).add(name)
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
    missing = set(callbacks) - exports
    if missing:
        errors.append("missing compiler callback exports " + ", ".join(sorted(missing)))
    missing = set(reads) - exports
    if missing:
        errors.append("missing compiler array read exports " + ", ".join(sorted(missing)))
    if incompatible:
        errors.append("native SDK or platform mismatch, restage " + ", ".join(sorted(incompatible)))
    if digest(library) != before or digest(header) != header_hash:
        errors.append("SDK changed during host check")
    if errors:
        raise ValueError(f"{library} " + " / ".join(errors))
    return dict(platform=platform, librarySha256=before, sdkXrtHeaderSha256=header_hash,
                compilerLibrarySha256=compiler_hash, synchronousCallbackSymbols=callbacks,
                nativePackages=native_count, runtimeSymbols={k: sorted(v) for k, v in sorted(required.items())},
                **({"arrayReadSymbols": reads} if reads else {}))


def check_kit_host(xl, kit, out):
    """Check a distribution before copying any global packages or launching the compiler."""
    if out.is_relative_to(kit) or out.is_relative_to(xl.parent):
        raise ValueError("choose an output outside both inputs")
    receipt = member(kit, "report.json")
    receipt_hash = digest(receipt)
    compiler_hash = digest(xl)
    report = read(receipt)
    source = member(kit, "runtime", True)
    packages = member(source, "extlibs", True)
    if tree_hash(source) != report["runtimeSha256"]:
        raise ValueError("distribution changed")
    names = set(XRT_BINDINGS)
    if set(report["packages"]) != names or {p.name for p in packages.iterdir() if p.is_dir()} != names:
        raise ValueError("unexpected distribution packages")
    sdks = {}
    for name, row in report["packages"].items():
        root = member(packages, name, True)
        if tree_hash(root) != row["sha256"]:
            raise ValueError(f"changed distribution package {name}")
        if "native" not in row:
            continue
        native = row["native"]
        main = member(root, "xlang.package.json")
        alternate = member(root, read(main)["native"]["variants"]["static"])
        for kind, manifest in (("shared", main), ("static", alternate)):
            entry = native[kind]
            if (digest(manifest) != entry["manifestSha256"]
                    or digest(member(root, entry["file"])) != entry["sha256"]):
                raise ValueError(f"changed {kind} provider or manifest for {name}")
        sdks[name] = {key: native[key] for key in ("platform", "sdkXrtHeaderSha256")}
    host = check_host(xl.parent, packages, names, sdks)
    if digest(receipt) != receipt_hash or tree_hash(source) != report["runtimeSha256"] or digest(xl) != compiler_hash:
        raise ValueError("distribution or compiler changed during host check")
    out.mkdir(parents=True)
    save(out / "host.json", dict(host, kitReportSha256=receipt_hash, runtimeSha256=report["runtimeSha256"],
                                 compilerSha256=compiler_hash))
    print(f"{len(host['runtimeSymbols'])} runtime symbols and {host['nativePackages']} native SDKs matched")
    return True


def check_upgrade_inputs(upgrade, report_hash, runtime_hash, sdk, tools, installed=None):
    """Recheck both the staged tree and what ran, excluding compiler scratch files."""
    if digest(member(upgrade, "report.json")) != report_hash:
        raise ValueError("upgrade report changed during validation")
    source = member(upgrade, "runtime", True)
    if tree_hash(source) != runtime_hash:
        raise ValueError("staged migration changed during validation")
    if installed is not None:
        for name in ("extlibs", "examples"):
            if tree_hash(member(installed, name, True)) != tree_hash(member(source, name, True)):
                raise ValueError(f"installed {name} changed during validation")
    for directory in (sdk,) if installed is None else (sdk, installed):
        for key, expected in tools.items():
            if digest(member(directory, key)) != expected:
                raise ValueError(f"toolchain changed during validation: {directory / key}")


def verify(xl, upgrade, out, jobs, timeout, *, host_only=False):
    if out.is_relative_to(upgrade) or out.is_relative_to(xl.parent):
        raise ValueError("choose an output outside both inputs")
    receipt = member(upgrade, "report.json")
    report_hash = digest(receipt)
    compiler_hash = digest(xl)
    report = read(receipt)
    source = member(upgrade, "runtime", True)
    if tree_hash(source) != report["runtimeSha256"]:
        raise ValueError("staged migration changed")
    host = check_host(xl.parent, source / "extlibs", XRT_BINDINGS, report.get("nativeSdks", {}))
    if host_only:
        check_upgrade_inputs(upgrade, report_hash, report["runtimeSha256"], xl.parent, {xl.name: compiler_hash})
    out.mkdir(parents=True)
    save(out / "host.json", host)
    print(f"{len(host['runtimeSymbols'])} runtime symbols and {host['nativePackages']} native SDKs matched")
    if host_only:
        return True
    with TemporaryDirectory(dir=out, prefix="verify-") as folder:
        receipt = exercise_upgrade(xl, upgrade, out, jobs, timeout, report, report_hash, host, compiler_hash,
                                   Path(folder).resolve())
    if receipt is None:
        return False
    save(out / "verified.json", receipt)
    return True


def check_applications(compiler, examples, out, scratch, timeout):
    """Keep the three small application reports, dropping each suite's build tree at once."""
    for name, runner, args, filename in (
            ("pairs", compare_pairs, (), "results.json"),
            ("http", verify_http, (examples / "http_apps",), "report.json"),
            ("http-c", check_http_c, (), "results.json")):
        with TemporaryDirectory(dir=scratch, prefix=name + "-") as folder:
            work = Path(folder) / name
            try:
                runner(compiler, *args, work, timeout)
            except ValueError as exc:
                # A companion may direct readers to this temporary directory.
                detail = str(exc).removesuffix(f", see {work}")
                raise ValueError(f"{name}: {detail}") from exc
            target = out / name
            target.mkdir()
            shutil.copyfile(member(work, filename), target / filename)


def exercise_upgrade(xl, upgrade, out, jobs, timeout, report, report_hash, host, compiler_hash, scratch):
    source = member(upgrade, "runtime", True)
    platform = host["platform"]
    runtime = scratch / platform
    shutil.copytree(source, runtime)
    if tree_hash(runtime) != report["runtimeSha256"]:
        raise ValueError("installed package or example changed during copy")
    tools = stage_toolchain(xl, runtime)
    if tools[xl.name] != compiler_hash:
        raise ValueError("compiler changed after host check")
    library = "xl.dll" if os.name == "nt" else "libxl.so"
    if tools[library] != host["librarySha256"] or tools["include/xrt.h"] != host["sdkXrtHeaderSha256"]:
        raise ValueError("runtime or SDK changed after host check")
    frontend = "xlc.dll" if os.name == "nt" else "libxlc.so"
    if tools.get(frontend) != host["compilerLibrarySha256"]:
        raise ValueError("compiler library changed after host check")
    compiler = runtime / xl.name
    packages = runtime / "extlibs"
    expected = set(XRT_BINDINGS) | set(DEPENDENTS)
    installed = index(packages)
    if (len(installed) != report["total"] or not expected <= installed.keys()
            or RETIRED.intersection(installed)):
        raise ValueError("incorrect global package set")
    with TemporaryDirectory(dir=scratch, prefix="imports-") as folder:
        combined = check_combined(compiler, packages, Path(folder), timeout, report.get("nativeSdks", {}))
    save(out / "combined.json", dict(toolchain=tools, runtimeSha256=report["runtimeSha256"], **combined))
    print(f"{len(combined['packages'])} packages passed combined JIT and standalone AOT", flush=True)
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
            with TemporaryDirectory(dir=scratch, prefix="lesson-") as folder:
                result = check_lesson(compiler, member(learn, key), packages, row, Path(folder), timeout)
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
    check_applications(compiler, examples, out, scratch, timeout)
    check_upgrade_inputs(upgrade, report_hash, report["runtimeSha256"], xl.parent, tools, runtime)
    if passed != len(results):
        return None
    return dict(upgradeReportSha256=report_hash, runtimeSha256=report["runtimeSha256"],
                toolchain=tools, selected=len(selected), passed=passed, skipped=skipped,
                lessonsSha256=digest(out / "lessons.json"), combinedSha256=digest(out / "combined.json"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    inputs = parser.add_mutually_exclusive_group(required=True)
    inputs.add_argument("--upgrade", type=Path, help="staged global package migration")
    inputs.add_argument("--kit", type=Path, help="only check the distribution against the host before migration")
    parser.add_argument("--out", required=True, type=Path,
                        help="new folder for JSON reports only, temporary SDK and build files are removed")
    parser.add_argument("--host-only", action="store_true",
                        help="check runtime exports and native SDK compatibility without running programs")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    if args.jobs < 1 or args.timeout < 1:
        parser.error("use positive --jobs and --timeout")
    try:
        if args.kit:
            ok = check_kit_host(args.xl.resolve(), args.kit.resolve(), args.out.resolve())
        else:
            ok = verify(args.xl.resolve(), args.upgrade.resolve(), args.out.resolve(), args.jobs, args.timeout,
                        host_only=args.host_only)
    except (OSError, KeyError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, f"XRT migration checks failed: {error}\n")
    raise SystemExit(0 if ok else 1)
