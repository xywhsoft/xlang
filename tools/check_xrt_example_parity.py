"""Compare reviewed Windows and Linux XRT example reports, including imported example sources."""

import argparse
import hashlib
import json
from pathlib import Path
import re

from check_xrt_package_inputs import digest, member
from eco_packages import digest as tree_hash
from xrt_example_guide import local_imports, walk_sources
from xrt_example_outputs import catalog


def require(ok, message):
    if not ok:
        raise ValueError(message)


def unique(items):
    result = dict(items)
    require(len(result) == len(items), "duplicate key in evidence")
    return result


def report(path):
    data = path.read_bytes()
    return json.loads(data, object_pairs_hook=unique), hashlib.sha256(data).hexdigest()


def checked_sources(packages, entry, examples):
    files = {}
    for path in walk_sources(entry, lambda item: local_imports(item, packages)):
        relative = path.relative_to(packages).as_posix()
        row = examples["extlibs/" + relative]
        value = digest(path)
        require(row["passed"] is True and row["sha256"] == value, f"changed source: {relative}")
        files[relative] = value
    return files


def linux_inputs(checks, packages, distribution, inputs):
    """Bind independently scheduled runs to the checked kit, sources and compiler."""
    kit, kit_hash = report(distribution)
    sources, source_hash = report(member(inputs, "sources.json"))
    require(kit["revision"] == checks["revision"] and kit["runtimeSha256"] == checks["kitSha256"]
            and kit["exampleCounts"] == checks["exampleCounts"]
            and kit["packages"].keys() == checks["packages"].keys(), "incompatible Linux distribution")
    require(sources == {k: v["sha256"] for k, v in checks["examples"].items()},
            "Linux source index differs from checked examples")
    combined = checks["combinedImports"]
    require(combined["passed"] is True and sorted(combined["packages"]) == sorted(kit["packages"]),
            "missing Linux import check")
    tools = checks["toolchain"]
    require({"xl", "libxl.so", "libxlc.so", "include/xrt.h"} <= tools.keys()
            and all(digest(member(inputs, k)) == h for k, h in tools.items()), "changed Linux toolchain")
    for name, item in kit["packages"].items():
        require(tree_hash(member(packages, name, directory=True)) == item["sha256"],
                f"Linux distribution differs for {name}")
        if name != "xacme":
            native = item["native"]
            require(native["platform"] == "linux_x64" and native["sdkXrtHeaderSha256"] == tools["include/xrt.h"]
                    and native["static"] == checks["packages"][name]["static"], f"wrong provider: {name}")
    return dict(distribution=kit_hash, runtime=kit["runtimeSha256"], sourceIndex=source_hash,
                review=digest(member(inputs, "tools/xrt_example_outputs.py")),
                extlibsSha256=checks["extlibsSha256"], toolchain=tools)


def check_linux_run(path, result, reference, groups, checks, expected):
    identity = result["identity"]
    rows = result["cases"]
    require(result["failures"] == [] and result["total"] == len(rows) and rows
            and groups <= expected.keys() and sorted(identity["packages"]) == sorted(groups)
            and all(identity[k] == h for k, h in reference.items()), f"incompatible Linux run: {path}")
    host, tools = identity["host"], reference["toolchain"]
    require(host["platform"] == "linux_x64" and host["librarySha256"] == tools["libxl.so"]
            and host["compilerLibrarySha256"] == tools["libxlc.so"]
            and host["sdkXrtHeaderSha256"] == tools["include/xrt.h"]
            and host["nativePackages"] == len(checks["packages"].keys() - {"xacme"})
            and sorted(host["synchronousCallbackSymbols"]) ==
            ["xl6SyncCallbackBeginDirectV1", "xl6SyncCallbackBeginV1"],
            f"incompatible Linux host: {path}")
    for key, row in rows.items():
        name, stem = key.split("/", 1)
        source = checks["examples"][f"extlibs/{name}/examples/{stem}.xl"]
        require(source["role"] == "program" and row["sourceSha256"] == source["sha256"]
                and row["jit"] == row["aot"] == expected[name][stem], f"changed Linux run: {key}")


def collect(platform, stage, packages, runs, selected, expected, independent=None):
    checks, stage_hash = report(stage)
    packages = packages.resolve()
    tools = checks["toolchain"]
    compiler = "xl.exe" if platform == "windows" else "xl"
    require(set(tools) & {"xl", "xl.exe"} == {compiler}, f"wrong platform for {stage}")
    examples = checks["examples"]
    require(checks["passed"] == checks["total"] == len(examples)
            and set(checks["packages"]) == set(expected)
            and all(row["passed"] is True for row in examples.values()), f"incomplete stage: {stage}")
    require(tree_hash(packages) == checks["extlibsSha256"], f"changed package tree: {packages}")

    # Allow one full report or a set of complete package reports. Never merge partial runs.
    reference = linux_inputs(checks, packages, *independent) if independent else None
    cases = {}
    run_hashes = []
    for path in runs:
        result, checksum = report(path)
        rows = result["cases"]
        groups = {key.partition("/")[0] for key in rows}
        if reference:
            check_linux_run(path, result, reference, groups, checks, expected)
        else:
            require(result["stagingSha256"] == stage_hash and result["revision"] == checks["revision"]
                    and result["reviewed"] is True and result["passed"] == result["total"] == len(rows)
                    and rows and groups <= expected.keys() and result["packageCount"] == len(groups)
                    and result["allPackages"] == (groups == expected.keys()), f"incompatible run: {path}")
        programs = set()
        for name in groups:
            prefix = f"extlibs/{name}/examples/"
            programs.update(name + "/" + key[len(prefix):].removesuffix(".xl")
                            for key, row in examples.items()
                            if key.startswith(prefix) and row["role"] == "program")
        require(programs == rows.keys() and cases.keys().isdisjoint(rows), f"incomplete or repeated run: {path}")
        cases.update(rows)
        run_hashes.append(checksum)

    sources = {}
    for name in selected:
        package = member(packages, name, directory=True)
        item = checks["packages"][name]
        require(digest(member(package, "xlang.package.json")) == item["manifestSha256"],
                f"changed manifest: {name}")
        archive = None
        if name != "xacme":
            static = item["static"]
            archive = digest(member(package, static["file"]))
            manifest, manifest_hash = report(member(package, "native/static/xlang.package.json"))
            target = "win_x64" if platform == "windows" else "linux_x64"
            native = manifest["native"]
            require(manifest["name"] == name and manifest_hash == static["manifestSha256"]
                    and native["platform"] == target and native["linkage"] == "static"
                    and archive == static["sha256"] == native["sha256"], f"wrong static provider: {name}")
        keys = sorted(key for key in cases if key.startswith(name + "/"))
        require(keys and len(keys) == checks["exampleCounts"][name]["programs"], f"missing runs: {name}")
        for key in keys:
            row = cases[key]
            stem = key.split("/", 1)[1]
            require(stem in expected[name] and row["example"] == stem, f"unreviewed example: {key}")
            require(row["jit"] == row["aot"] == expected[name][stem], f"wrong output: {key}")
            require(row.get("archiveSha256") == archive
                    and all(re.fullmatch("[0-9a-f]{64}", row[field]) for field in ("inputSha256", "imageSha256")),
                    f"missing build evidence or incorrect linkage: {key}")
            if key == "xacme/read_account":
                require(row.get("fixture") == "synthetic XACME store", "unverified account fixture")
            entry = member(package, "examples/" + stem + ".xl")
            sources[key] = checked_sources(packages, entry, examples)
    summary = dict(stageSha256=stage_hash, runsSha256=sorted(run_hashes), programs=len(sources),
                   extlibsSha256=checks["extlibsSha256"], revision=checks["revision"])
    if reference:
        summary["independentInputs"] = reference
    return summary, sources


def compare(windows, linux, names=None, *, linux_independent=None):
    expected = catalog(hosted_mqtt=True)
    selected = sorted(expected if names is None else names)
    require(selected and len(selected) == len(set(selected)) and set(selected) <= expected.keys(),
            "select distinct XRT packages")
    win, left = collect("windows", *windows, selected, expected)
    lin, right = collect("linux", *linux, selected, expected, linux_independent)
    require(win["revision"] == lin["revision"], "XRT revisions differ")
    wanted = {f"{n}/{stem}" for n in selected for stem in expected[n]}
    common = left.keys() & right.keys()
    changed = {}
    for key in sorted(common):
        paths = left[key].keys() | right[key].keys()
        differences = sorted(p for p in paths if left[key].get(p) != right[key].get(p))
        if differences:
            changed[key] = differences
    missing = dict(windows=sorted(wanted - left.keys()), linux=sorted(wanted - right.keys()))
    same = len(common) - len(changed)
    return dict(scope="Reviewed JIT and standalone outputs, entry and imported example bytes. "
                      "Validates reports and staged packages, does not execute binaries or compare binding code.",
                packages=selected, windows=win, linux=lin, expected=len(wanted), matchingOutputs=len(common),
                matchingSourcesAndOutputs=same, missing=missing, changedSources=changed, passed=same == len(wanted))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("windows", "linux"):
        parser.add_argument(f"--{name}-stage", type=Path, required=True, help="xl check report JSON")
        parser.add_argument(f"--{name}-packages", type=Path, required=True, help="matching extlibs directory")
        parser.add_argument(f"--{name}-run", type=Path, required=True, action="append",
                            help="reviewed sample report JSON, repeat for disjoint groups")
    parser.add_argument("--linux-distribution", type=Path,
                        help="kit report.json for independent Linux runs, requires --linux-inputs")
    parser.add_argument("--linux-inputs", type=Path,
                        help="matching Linux compiler, source index and review tools for independent runs")
    parser.add_argument("--package", action="append", help="compare only the named packages")
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    if bool(args.linux_distribution) != bool(args.linux_inputs):
        parser.error("--linux-distribution and --linux-inputs must be supplied together")
    independent = (args.linux_distribution, args.linux_inputs) if args.linux_inputs else None
    try:
        result = compare((args.windows_stage, args.windows_packages, args.windows_run),
                         (args.linux_stage, args.linux_packages, args.linux_run), args.package,
                         linux_independent=independent)
        with args.out.open("x", encoding="utf8") as output:
            json.dump(result, output, ensure_ascii=False, indent=2)
            output.write("\n")
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as error:
        parser.exit(2, f"XRT example parity check failed: {error}\n")
    print(f"{result['matchingOutputs']} matching outputs, "
          f"{result['matchingSourcesAndOutputs']}/{result['expected']} matching sources and outputs")
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
