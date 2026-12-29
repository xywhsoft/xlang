"""Run the starter for each native package under explicit dynamic and static linkage."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import partial
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from check_xjwt import binary_imports, run
from check_xrt_package_inputs import dependencies, digest, member, read
from check_xrt_sample_runs import CASES
from check_xrt_shared_consumer import exercise_module, shared_entry
from eco_packages import digest as tree_hash
from stage_xrt_providers import provider_image


RESIDENT = "xacme"
SHARED_HELPERS = {"xws-client": ("loopback_peer.xl",)}
ENGINES = {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"}


def closure(graph, name):
    result = set()
    pending = [name]
    while pending:
        current = pending.pop()
        if current not in result:
            result.add(current)
            pending.extend(graph[current])
    return result


def providers(root, checks):
    manifests = {}
    variants = {}
    for name, row in checks["packages"].items():
        package = root / name
        path = member(package, "xlang.package.json")
        data = read(path)
        if data["name"] != name or digest(path) != row["manifestSha256"]:
            raise ValueError(f"stale manifest for {name}")
        manifests[name] = data
        if name == RESIDENT:
            if data.get("native"):
                raise ValueError("expected the compiler's resident XACME")
            continue
        if not row.get("static") or not data.get("native"):
            raise ValueError(f"expected a full native kit, missing {name} providers")
        shared = data["native"]
        image = provider_image(package, data, "win_x64" if os.name == "nt" else "linux_x64")
        alternate = member(package, shared["variants"]["static"])
        static = read(alternate)
        archive = member(package, row["static"]["file"])
        if (image.name != shared["loadName"] or shared["linkage"] != "dynamic"
                or static["native"]["linkage"] != "static"
                or any(data[k] != static[k] for k in ("name", "version", "abiVersion", "dependencies"))
                or len(static["links"]) != 1
                or archive != member(alternate.parent, static["links"][0].removeprefix("./"))
                or digest(image) != shared["sha256"]
                or digest(alternate) != row["static"]["manifestSha256"]
                or digest(archive) != static["native"]["sha256"] or digest(archive) != row["static"]["sha256"]):
            raise ValueError(f"inconsistent native package {name}")
        variants[name] = dict(dynamic=image, static=archive, manifest=alternate)
    return dependencies(manifests), variants


def check_inputs(root, source, required, variants, mode, report, *, helpers=()):
    if not report["complete"] or report.get("XLANG_PACKAGE_PATH"):
        raise ValueError("expected complete compiler inputs without a package override")
    actual = {Path(f["path"]).resolve(): f["sha256"].lower() for f in report["files"]}
    manifests = {root / name / "xlang.package.json" for name in required}
    native = required - {RESIDENT}
    if mode == "static":
        manifests.update(variants[name]["manifest"] for name in native)
    if manifests != {p for p in actual if p.name == "xlang.package.json"}:
        raise ValueError(f"unexpected {mode} package selection")
    selected = {variants[name][mode] for name in native}
    known = {pair[k] for pair in variants.values() for k in ("dynamic", "static")}
    if selected != known.intersection(actual):
        raise ValueError(f"unexpected {mode} provider selection")
    for path in selected | manifests | {source, *helpers}:
        if actual.get(path) != digest(path):
            raise ValueError(f"input mismatch for {path}")
    return {k: actual[variants[k][mode]] for k in sorted(native)}


def starter_module(name, text):
    """Adapt only the reviewed starter scripts, retaining imports and helpers."""
    if "func main(" in text:
        return shared_entry(text)
    statements = {
        "xcron": "auto scheduler = ",
        "xhttp": "auto unit, set = ",
        "xhttp-policy": "auto item, offset, spec = ",
        "xjwt": "string secret = ",
        "xmqtt": "auto partial, unused = ",
        "xoauth2": "auto client = ",
    }
    start = statements.get(name)
    if not start or text.count("\n" + start) != 1:
        raise ValueError(f"review the shared entry point for {name}")
    header, body = text.split("\n" + start, 1)
    lines = (start + body).splitlines()
    if any(line.startswith(("func ", "import ", "export ")) for line in lines):
        raise ValueError(f"unexpected declaration in the {name} starter body")
    main = "\n".join("    " + line if line else "" for line in lines)
    return shared_entry(header + "\nfunc main(...) as int\n" + main + "\n    return 0\nend\n")


def verify(stage, out, jobs, timeout, names, *, shared=False):
    checks = read(stage / "report.json")
    if (checks["passed"] != checks["total"] or checks["packages"].keys() != CASES.keys()
            or not checks.get("extlibsSha256")):
        raise ValueError("check a complete native kit with check_xrt_examples.py --kit first")
    windows = os.name == "nt"
    runtime = stage / ("win_x64" if windows else "linux_x64")
    root = runtime / "extlibs"
    xl = runtime / ("xl.exe" if windows else "xl")
    if tree_hash(root) != checks["extlibsSha256"] or any(
            digest(runtime / k) != v for k, v in checks["toolchain"].items()):
        raise ValueError("installed packages or compiler changed after xl check")
    graph, variants = providers(root, checks)
    known = {pair["dynamic"].name.lower() for pair in variants.values()}
    base_env = dict(os.environ)
    base_env.pop("XLANG_PACKAGE_PATH", None)
    base_env.pop("XLANG_SDK_ROOT", None)
    out.mkdir(parents=True)
    execute = partial(run, timeout=timeout)

    def test(name):
        # Keep both linkage variants until the consumer has exited and
        # unloaded its modules. Persist only their verification records.
        with TemporaryDirectory(dir=out.resolve(), prefix=f"{name}-") as scratch:
            work = Path(scratch)
            temp = work / "tmp"
            temp.mkdir()
            env = dict(base_env, TEMP=str(temp), TMP=str(temp), TMPDIR=str(temp))
            return exercise(name, work, env)

    def exercise(name, work, env):
        row = {}
        stem, expected = CASES[name]
        src = root / name / "examples" / (stem + ".xl")
        required = closure(graph, name)
        try:
            flags = []
            helpers = []
            if shared:
                row["starterSha256"] = digest(src)
                adapted = starter_module(name, src.read_text(encoding="utf8"))
                for filename in SHARED_HELPERS.get(name, ()):
                    original = member(src.parent, filename)
                    helper = work / filename
                    shutil.copyfile(original, helper)
                    if digest(helper) != digest(original):
                        raise ValueError(f"helper copy changed for {name}")
                    helpers.append(helper)
                if helpers:
                    row["helpers"] = {f.name: digest(f) for f in helpers}
                src = work / "consumer.xl"
                src.write_text(adapted, encoding="utf8", newline="\n")
                row["consumerSha256"] = digest(src)
                flags.append("--shared")
            else:
                row["jit"] = execute([xl, "run", src, "--native-linkage", "dynamic"], work, env, expected)
            for mode in ("dynamic", "static"):
                target = work / mode
                target.mkdir()
                if shared:
                    image = target / ("consumer.dll" if windows else "consumer.so")
                else:
                    image = target / ("example.exe" if windows else "example")
                inputs = target / "inputs.json"
                execute([xl, "build", src, *flags, "--native-linkage", mode,
                         "--input-report", inputs, "-o", image], target, env)
                used = check_inputs(root, src, required, variants, mode, read(inputs), helpers=helpers)
                imports = {lib.lower() for lib in binary_imports(image, target, env, execute)}
                copies = [variants[k]["dynamic"] for k in used] if mode == "dynamic" else []
                if not imports or ENGINES & imports or known & imports != {p.name.lower() for p in copies}:
                    raise ValueError(f"unexpected {mode} imports {sorted(imports)}")
                active = dict(env)
                for path in copies:
                    shutil.copy2(path, target / path.name)
                if not windows:
                    active["LD_LIBRARY_PATH"] = str(target)
                if shared:
                    deps = [target / path.name for path in copies]
                    output = exercise_module(image, deps, active, expected, timeout=timeout)
                else:
                    output = execute([image], target, active, expected)
                row[mode] = dict(output=output, providers=used, imports=sorted(imports),
                                 inputs=digest(inputs), image=digest(image))
        except (KeyError, OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
            row["error"] = str(error)[-1600:]
        passed = "both modules called twice and unloaded" if shared else "dynamic JIT and both AOT variants passed"
        print(name, row.get("error", passed), flush=True)
        return name, row

    with ThreadPoolExecutor(jobs) as pool:
        result = dict(pool.map(test, names))
    passed = sum("error" not in row for row in result.values())
    if tree_hash(root) != checks["extlibsSha256"]:
        raise ValueError("installed packages changed during the run")
    data = dict(stagingSha256=digest(stage / "report.json"), cases=result, passed=passed,
                total=len(names), allPackages=set(names) == CASES.keys(), timeoutSeconds=timeout)
    if shared:
        data["shared"] = True
    (out / "report.json").write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf8")
    print(f"{passed}/{len(names)} packages passed")
    return passed == len(names)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--shared", action="store_true",
                        help="test standalone shared consumers with both linkage modes and check physical unload")
    parser.add_argument("--stage", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True,
                        help="new report directory, each package build is deleted after its checks")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--timeout", type=int, default=240)
    parser.add_argument("--package", choices=sorted(CASES), action="append")
    args = parser.parse_args()
    names = args.package or list(CASES)
    if args.jobs < 1 or args.timeout < 1 or len(names) != len(set(names)):
        parser.error("use positive --jobs and --timeout and distinct packages")
    try:
        passed = verify(args.stage.resolve(), args.out.resolve(), args.jobs, args.timeout, names, shared=args.shared)
    except (KeyError, OSError, ValueError, RuntimeError) as error:
        parser.exit(1, f"native run failed: {error}\n")
    raise SystemExit(0 if passed else 1)
