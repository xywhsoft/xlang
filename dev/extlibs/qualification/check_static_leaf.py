"""Gate the package-owned static destructor contract with a public source driver."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

if __package__:
    from .check_native_retirement import CONTROL_PACKAGES, STATE_ERROR, TARGETS, sha256
else:
    from check_native_retirement import CONTROL_PACKAGES, STATE_ERROR, TARGETS, sha256


ROOT = Path(__file__).resolve().parents[3]
RUNTIME = ROOT / "release/win_x64"
PROBE = ROOT / "dev/extlib_blockers"
BINDING = "RetirementProbe.retirement_probe_destroy"
TRACE = "create\nbody\ndestroy\n"
FOOTER = "public source run complete\n"
REGISTER = "xl6OwnershipCatalogAddHandleV1(catalog, &xlir_leaf_policy_s"


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def invoke(driver, source, packages, out, mode, expected=0, diagnostic=""):
    command = [driver, source, mode, out / mode] if mode != "standalone" else [out / "exe.exe"]
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(packages), TMPDIR=str(out), TMP=str(out), TEMP=str(out))
    # TCC uses repository-relative Windows headers. Run file-writing examples
    # and finished executables under the per-case directory.
    sample = source.name in ("crc32.xl", "md5.xl")
    cwd = ROOT if mode == "exe" or (mode == "run" and not sample) else out
    run = subprocess.run(command, cwd=cwd, env=env, timeout=240, capture_output=True,
                         encoding="utf-8", errors="replace")
    require(run.returncode == expected and diagnostic in run.stderr and (expected or not run.stderr),
            f"{source} {mode} exit {run.returncode}\n{run.stderr[:1200]}\n{run.stdout[:300]}")
    if mode == "run":
        require(run.stdout.endswith(FOOTER), f"missing run footer for {source}")
        return run.stdout.removesuffix(FOOTER)
    return run.stdout


def compare(driver, source, packages, out, count, expected_text=None, refused=False):
    # Keep the emitted module and executable together only until their output is checked.
    with tempfile.TemporaryDirectory(dir=out.parent, prefix=out.name + "-") as work:
        return compare_in_directory(driver, source, packages, Path(work), count, expected_text, refused)


def compare_in_directory(driver, source, packages, out, count, expected_text, refused):
    jit = invoke(driver, source, packages, out, "run")
    require(jit.strip() if expected_text is None else jit == expected_text, f"{source} JIT {jit!r}")
    invoke(driver, source, packages, out, "exe")
    module = (out / "exe.temps/module.c").read_text(encoding="utf-8")
    require(module.count(REGISTER) == count and module.count("xl6NativeHandleTraceLeaf") == count
            and module.count("static const XL6_OwnershipDomainV1 xlir_entry_leaf_domain") == int(count > 0),
            f"{source} expected {count} distinct registrations, got {module.count(REGISTER)}")
    if refused:
        actual = invoke(driver, source, packages, out, "standalone", 1, STATE_ERROR)
        require(actual == "create\nbody\n", f"{source} unexpected cleanup of unregistered handle")
    else:
        actual = invoke(driver, source, packages, out, "standalone")
        require(actual == jit, f"{source} JIT {jit!r} differs from EXE {actual!r}")
    return {"sourceSha256": sha256(source), "registrations": count,
            "stdoutSha256": hashlib.sha256(actual.encode()).hexdigest()}


def fixtures(driver, work):
    packages = work / "extlibs"
    owner = packages / "leaf_probe"
    owner.mkdir(parents=True)
    template = (PROBE / "native_retirement_trace_global.xl").read_text(encoding="utf-8-sig")
    declaration, body = template.split("auto probe =", 1)
    declaration = "export " + declaration
    (owner / "probe.xl").write_text(declaration, encoding="utf-8")
    (owner / "probe.c").write_bytes((PROBE / "native_retirement_trace.c").read_bytes())
    source = work / "consumer.xl"
    consumer = "import leaf_probe as api\n\nauto probe =" + body.replace("RetirementProbe()", "api.RetirementProbe()")
    source.write_text(consumer, encoding="utf-8")

    def manifest(folder=owner, **changes):
        artifact = {"kind": "source", "cSources": ["probe.c"], "xlSources": ["probe.xl"],
                    "xrtModules": [], **changes}
        package = {"format": "xlang-package-1", "name": folder.name, "version": "1.0.0",
                   "abiVersion": "1", "artifact": artifact}
        (folder / "xlang.package.json").write_text(json.dumps(package), encoding="utf-8")

    manifest(nativeLeafDestructors=[BINDING])
    for mode in ("ir-typed", "ir-lowered", "cgen-default"):
        invoke(driver, source, packages, work, mode)
    host = (work / "cgen-default").read_text(encoding="utf-8")
    require("xlir_native_handle_ops_s" in host and "xlir_leaf_policy_s" not in host
            and "xlir_entry_leaf_domain" not in host, "host emission acquired a static policy")
    compare(driver, source, packages, work / "positive", 1, TRACE)
    # Two reachable construction sites, one physical destructor policy.
    local = "func useLocal()\n    auto item = api.RetirementProbe()\n    item.use()\nend\n\nuseLocal()\n"
    source.write_text(consumer.replace("auto probe =", local + "auto probe ="), encoding="utf-8")
    compare(driver, source, packages, work / "repeat", 1, TRACE * 2)
    # A class sharing the C function cannot inherit another class's approval.
    (owner / "probe.xl").write_text(declaration + declaration.replace("RetirementProbe", "Sibling"),
                                    encoding="utf-8")
    source.write_text(consumer.replace("RetirementProbe", "Sibling"), encoding="utf-8")
    compare(driver, source, packages, work / "sibling", 0, TRACE, refused=True)
    (owner / "probe.xl").write_text(declaration, encoding="utf-8")
    source.write_text(consumer, encoding="utf-8")
    manifest()
    compare(driver, source, packages, work / "unmarked", 0, TRACE, refused=True)

    invalid = [BINDING, [None], [1], [""], [BINDING] * 2, ["name"], [".drop"], ["Class."],
               ["1Class.drop"], ["Class.2drop"], ["Class.drop.other"], [BINDING + "\0hidden"]]
    malformed = [{"nativeLeafDestructors": item} for item in invalid]
    malformed += [{"nativeLeafDestructors": [BINDING], **item}
                  for item in ({"cSources": []}, {"xlSources": []}, {"kind": "binary"})]
    for changes in malformed:
        manifest(**changes)
        invoke(driver, source, packages, work, "ir-typed", 1, "[import] cannot resolve import 'leaf_probe'")
    for key in ("Other.retirement_probe_destroy", "RetirementProbe.retirement_probe_create"):
        manifest(nativeLeafDestructors=[key])
        invoke(driver, source, packages, work, "ir-typed", 1, "native leaf destructor not declared: " + key)
    (owner / "duplicate.xl").write_text(declaration, encoding="utf-8")
    manifest(nativeLeafDestructors=[BINDING], xlSources=["probe.xl", "duplicate.xl"])
    invoke(driver, source, packages, work, "ir-typed", 1, "ambiguous package native leaf destructor")
    dependency = packages / "dependency"
    dependency.mkdir()
    for name in ("probe.xl", "probe.c"):
        (dependency / name).write_bytes((owner / name).read_bytes())
    manifest(dependency)
    (owner / "probe.xl").write_text("import dependency as child\n", encoding="utf-8")
    (owner / "probe.c").write_text("/* no local class */\n", encoding="utf-8")
    manifest(nativeLeafDestructors=[BINDING])
    invoke(driver, source, packages, work, "ir-typed", 1, "native leaf destructor not declared: " + BINDING)
    print(f"PASS static leaf fixtures, {len(malformed) + 4} invalid contracts rejected", flush=True)


def cases(packages):
    for role, targets in (("original", TARGETS), ("control", CONTROL_PACKAGES)):
        for name, tests in targets.items():
            for stem in tests:
                yield name, role, packages / name / "test" / (stem + ".xl")
    for name, example in (("crc32", "algo/crc32.xl"), ("md5", "crypto/md5.xl"),
                          ("sha3", "crypto/sha3.xl")):
        yield name, "example", RUNTIME / "examples/extlibs" / example
    yield "siphash128", "central", ROOT / "test/cases/extlib_siphash128_core.xl"


def package_suite(driver, packages, work, jobs):
    counts = {"csv": 0, "blake2": 4, "blake3": 2, "sha3": 2}
    counts.update(dict.fromkeys(("brotli", "bz2", "gzip", "lz4", "lzma", "miniz", "snappy", "zstd"), 2))
    silent = {"cuckoo/global_valid_only", "rtree/allocations", "sharedmem/global_teardown_repro",
              "sharedmem/local_teardown_control", "siphash128/extlib_siphash128_core", "skiplist/allocations"}

    def check(item):
        name, role, source = item
        key = name + "/" + source.stem
        manifest = packages / name / "xlang.package.json"
        count = counts.get(name, 1)
        artifact = json.loads(manifest.read_bytes())["artifact"]
        require(len(artifact.get("nativeLeafDestructors", [])) == count, f"unexpected binding count in {name}")
        data = compare(driver, source, packages, work / key.replace("/", "-"), count,
                       "" if key in silent else None)
        print("PASS", key, flush=True)
        return {"case": key, "role": role, "manifestSha256": sha256(manifest), **data}

    with ThreadPoolExecutor(jobs) as pool:
        return list(pool.map(check, cases(packages)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-driver", required=True, type=Path)
    parser.add_argument("--packages", type=Path, default=RUNTIME / "extlibs")
    parser.add_argument("--fixtures-only", action="store_true")
    parser.add_argument("--jobs", type=int, choices=(1, 2, 3, 4), default=1)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    driver_path = args.source_driver.resolve()
    fingerprint = sha256(driver_path)
    with tempfile.TemporaryDirectory(prefix="leaf-") as temp:
        fixtures(driver_path, Path(temp))
        results = [] if args.fixtures_only else package_suite(driver_path, args.packages.resolve(),
                                                             Path(temp), args.jobs)
    require(fingerprint == sha256(driver_path), "driver changed during verification")
    if args.report:
        args.report.write_text(json.dumps({"sourceDriverSha256": fingerprint, "results": results},
                                          indent=2) + "\n", encoding="utf-8")
    print(f"PASS static leaf contract and {len(results)} package cases")
