"""Join full-kit ABI, language paths and measured example calls by native identity."""

import argparse
from collections import Counter
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from check_xrt_calls import collect_hits, example_groups, example_key, summarize
from check_xrt_kit_abi import identities
from check_xrt_package_inputs import ROOT, digest, member, read
from check_xrt_surfaces import totals
from eco_packages import XRT_BINDINGS, digest as tree_hash
from inventory_xrt_extlibs import DEFAULT_OUT


def require(condition, message):
    if not condition:
        raise ValueError(message)


def package_inputs(root, product):
    """Compare consumer inputs while allowing separately built provider binaries."""
    require(tree_hash(root) == product["sha256"], f"package changed under {root}")
    files = {p.relative_to(root).as_posix(): digest(p) for p in root.rglob("*") if p.is_file()}
    # The distribution builder adds installation instructions to this page.
    files.pop("README.md", None)
    if "native" in product:
        for variant, manifest in (("shared", "xlang.package.json"), ("static", "native/static/xlang.package.json")):
            entry = product["native"][variant]
            data = read(member(root, manifest))
            require(files.pop(entry["file"]) == data["native"].pop("sha256") == entry["sha256"]
                    and files[manifest] == entry["manifestSha256"], f"{root}: wrong {variant} provider")
            files[manifest] = data
    return files


def check_kit_inputs(kit, release, stage, providers):
    """Check the same consumer files before a long run and when joining its results."""
    names = set(XRT_BINDINGS)
    require(release["revision"] == providers["revision"]
            and release["packages"].keys() == providers["packages"].keys() == names,
            "incompatible package set or upstream revision")
    platform = providers["platform"]
    require(platform in ("win_x64", "linux_x64"), "unsupported coverage platform")
    runtime = kit / "runtime"
    instrumented = stage / platform / "extlibs"
    require(tree_hash(runtime) == release["runtimeSha256"] and tree_hash(instrumented) == providers["extlibsSha256"],
            "distribution or instrumented package tree changed")
    for name in sorted(names):
        left = package_inputs(runtime / "extlibs" / name, release["packages"][name])
        right = package_inputs(instrumented / name, providers["packages"][name])
        if left != right:
            different = sorted(k for k in left.keys() | right.keys() if left.get(k) != right.get(k))
            raise ValueError(f"{name}: language or provider inputs differ ({', '.join(different)})")


def preflight(kit, stage):
    from check_xrt_calls import checked_stage

    kit_report, stage_report = kit / "report.json", stage / "providers.json"
    inputs = dict(kit=digest(kit_report), providers=digest(stage_report))
    release = read(kit_report)
    providers, _, _, validate = checked_stage(stage)
    check_kit_inputs(kit, release, stage, providers)
    validate()
    require(inputs == dict(kit=digest(kit_report), providers=digest(stage_report)), "input receipt changed")
    return dict(schema=1, revision=release["revision"], platform=providers["platform"], inputsSha256=inputs,
                summary=dict(matchingPackages=len(release["packages"]), coverageProviders=len(providers["notes"])),
                scope="Consumer inputs and coverage installation only. No ABI, language path or call observations.")


def routes(name, symbols, surface, products):
    """Keep native ownership independent from the package exposing the language entry."""
    paths = {}
    for kind in ("paths", "shared", "equivalent", "resident"):
        for key, value in surface.get(kind, {}).items():
            require(key in symbols and key not in paths, f"{name}/{key}: unexpected or duplicate route")
            package = value["package"] if kind == "shared" else name
            require(package in products and (kind != "shared" or package != name),
                    f"{name}/{key}: invalid language package")
            path = value["path"] if kind == "shared" else [value] if kind == "resident" else value
            require(isinstance(path, list) and path and all(isinstance(s, str) and s for s in path),
                    f"{name}/{key}: empty route")
            if kind != "resident":
                require(path[-1] in symbols and path[-1] != key if kind == "equivalent" else path[-1] == key,
                        f"{name}/{key}: wrong native target")
            require((kind == "resident") == (name == "xacme"), f"{name}/{key}: unexpected resident mapping")
            paths[key] = dict(kind=kind, package=package, path=path)
    require(not surface["untraced"] and surface["declared"] == len(symbols) and paths.keys() == symbols.keys(),
            f"{name}: incomplete language mapping")
    return paths


def example_observation(package, calls, missing_counter):
    if missing_counter:
        return "noCounter"
    if package in calls:
        return "ownExamples"
    return "otherExamplesOnly" if calls else "zero"


def product_rows(name, table, abi, surface, counts, packages):
    verified = identities(table)
    require(not abi["excluded"] and verified == abi["checked"], f"{name}: ABI identities differ")
    constants = abi["languageConstants"]
    expected = set(verified["enumerators"] + verified["macros"])
    matched, helpers = constants["matched"], set(constants["functionMacros"])
    require(not constants["missing"] and expected == matched.keys() | helpers and not helpers.intersection(matched),
            f"{name}: constants differ")
    runs = abi["constantRuns"]
    require(runs["assertions"] == len(matched) and runs["jit"] == runs["standalone"] == f"{name} {len(matched)}",
            f"{name}: missing constant run")

    symbols = table["functions"]
    language = routes(name, symbols, surface, packages)
    providers = abi.get("providers")
    if name == "xacme":
        require(not providers and "native" not in packages[name], "unexpected external XACME provider")
        owners = {}
    else:
        owners = providers["dependencies"]
        require(owners.keys() <= symbols.keys() and set(owners.values()) <= packages.keys() - {name}
                and providers["local"] + len(owners) == len(symbols),
                f"{name}: provider count differs")
        for variant in ("static", "shared"):
            require(providers[variant + "Sha256"] == packages[name]["native"][variant]["sha256"],
                    f"{name}: {variant} provider mismatch")

    functions = {}
    numbers = Counter()
    missing = set(counts["noCounter"])
    for key, declarations in symbols.items():
        owner = owners.get(key, name if providers else None)
        calls = counts["hits"].get(key, {})
        state = example_observation(name, calls, key in missing)
        numbers[state] += 1
        functions[key] = dict(declarations=declarations, language=language[key], provider=owner,
                              observation=state, callsByExamplePackage=calls)
    return dict(header=table["header"], packageSha256=abi["packageSha256"], abi=verified,
                languageConstants=constants, observations=dict(numbers), functions=functions)


def checked_groups(folder, providers, stage, timeout):
    """Re-read original profiles with gcov without writing into the evidence tree."""
    packages = stage / providers["platform"] / "extlibs"
    names = sorted(set(XRT_BINDINGS) - {"xacme"})
    examples = example_groups(packages, providers["packages"], names)
    notes = providers["notes"]
    require(sorted(row["package"] for row in notes.values()) == names, "unexpected instrumented providers")
    result = {}
    for name in names:
        root = folder / name
        group = read(root / "counts.json")
        keys = [example_key(packages / name / "examples", path) for path, _ in examples[name]]
        # Older runs stored basenames. Only replay them when each name resolves to one source.
        if group["cases"].keys() != set(keys):
            keys = [path.stem for path, _ in examples[name]]
        require(len(keys) == len(set(keys)) and group["cases"].keys() == set(keys)
                and name in group["providers"], f"{name}: incomplete or ambiguous example group")
        for key, (path, expected) in zip(keys, examples[name]):
            output = root / key / "stdout"
            row = group["cases"][key]
            require(row["sourceSha256"] == digest(path) and row["outputSha256"] == digest(output)
                    and output.read_text("utf8").strip() == expected, f"{name}/{key}: example changed")
        with TemporaryDirectory(prefix="xrt-counters-") as temp:
            for data in (root / "counters").glob("*.gcda"):
                shutil.copyfile(data, Path(temp) / data.name)
            measured = collect_hits(notes, stage, Path(temp), timeout)
        require(group["providers"] == measured, f"{name}: counters differ")
        result[name] = group
    return result

def join(kit, abi, surfaces, stage, calls, timeout):
    receipts = dict(kit=kit / "report.json", abi=abi, surfaces=surfaces, providers=stage / "providers.json",
                    calls=calls / "report.json", inventory=DEFAULT_OUT)
    hashes = {key: digest(path) for key, path in receipts.items()}
    release, checks, graph, providers, hits, inventory = (read(p) for p in receipts.values())
    revision = inventory["revision"]
    names = set(XRT_BINDINGS)
    for document in (release, checks, graph, providers, hits):
        require(document["revision"] == revision and document["packages"].keys() == names,
                "incompatible package set or upstream revision")
    platform = providers["platform"]
    require(platform in ("win_x64", "linux_x64") and checks["platform"] == hits["platform"] == platform,
            "different target platforms")
    require(checks["kitSha256"] == graph["kitSha256"] == hashes["kit"]
            and checks["inventorySha256"] == hits["inventorySha256"] == hashes["inventory"]
            and hits["providersSha256"] == hashes["providers"], "input receipt mismatch")
    require(checks["schema"] == 2 and graph["schema"] == 1 and checks["compiler"] == graph["compiler"]
            and graph["summary"] == totals(graph["packages"]), "incompatible ABI or language audit")
    tools = providers["toolchain"]
    require(checks["toolchain"] == tools and checks["sdkSha256"] == graph["sdkSha256"] == tools["include/xrt.h"],
            "toolchain or SDK mismatch")
    for key, expected in tools.items():
        require(digest(member(stage / platform, key)) == expected, f"changed toolchain input {key}")
    check_kit_inputs(kit, release, stage, providers)
    declarations = {}
    for name in sorted(names):
        product = release["packages"][name]
        require(product["sha256"] == checks["packages"][name]["packageSha256"]
                == graph["packages"][name]["packageSha256"], f"{name}: mixed kit audits")
        path = calls / "declarations" / (name + ".json")
        require(digest(path) == inventory["products"][name]["inventorySha256"], f"{name}: inventory changed")
        declarations[name] = read(path)
        require(declarations[name]["revision"] == revision and declarations[name]["product"] == name,
                f"{name}: wrong declaration source")

    groups = checked_groups(calls, providers, stage, timeout)
    require(hits["groupSha256"] == {k: digest(calls / k / "counts.json") for k in groups}, "group digest mismatch")
    observed = summarize({k: v["functions"] for k, v in declarations.items()}, groups)
    require(observed == hits["packages"], "function totals disagree with raw measurements")
    products, summary = {}, Counter()
    abi_counts, constant_counts = Counter(), Counter()
    local = 0
    for name, table in declarations.items():
        row = product_rows(name, table, checks["packages"][name], graph["packages"][name],
                           observed[name], release["packages"])
        abi_counts.update({k: len(v) for k, v in row["abi"].items()})
        constant_counts.update({k: len(v) for k, v in row["languageConstants"].items()})
        for key, item in row["functions"].items():
            owner = item["provider"]
            local += int(owner == name)
            if owner and owner != name:
                require(owner in declarations and key in declarations[owner]["functions"]
                        and key not in checks["packages"][owner]["providers"]["dependencies"],
                        f"{name}/{key}: invalid dependency provider")
        products[name] = row
        summary.update(row["observations"])
    require(checks["summary"] == dict(checked=dict(abi_counts), excluded={})
            and checks["languageConstants"] == dict(constant_counts) and checks["providerFunctions"] == local,
            "ABI report totals differ")
    summary["declared"] = sum(summary.values())
    summary["programs"] = sum(len(g["cases"]) for g in groups.values())
    require(hits["totals"] == dict(programs=summary["programs"], declared=summary["declared"],
                                    observed=summary["ownExamples"] + summary["otherExamplesOnly"],
                                    zero=summary["zero"], noCounter=summary["noCounter"]), "call totals differ")
    return dict(schema=1, revision=revision, platform=platform, inputsSha256=hashes,
                sdkSha256=checks["sdkSha256"], summary=dict(summary), packages=products,
                scope="Compiled ABI identities, constant checks, static paths and dynamic example observations. "
                      "Observations include internal calls. No inference of full behavior, cost or delivery.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preflight", action="store_true",
                        help="compare the kit and coverage stage before running instrumented programs")
    for name in ("kit", "stage", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    for name in ("abi", "surfaces", "calls"):
        parser.add_argument("--" + name, type=Path)
    parser.add_argument("--timeout", type=int, default=120, help="per gcov process in seconds")
    args = parser.parse_args()
    measurements = (args.abi, args.surfaces, args.calls)
    if args.preflight and any(measurements):
        parser.error("--preflight does not accept --abi, --surfaces or --calls")
    if not args.preflight and not all(measurements):
        parser.error("joining evidence requires --abi, --surfaces and --calls")
    try:
        out = args.out.resolve()
        if out.exists() or any(out.is_relative_to(p.resolve()) for p in
                               (ROOT / "release", args.kit, args.stage, args.calls) if p is not None):
            raise ValueError("choose a fresh report outside runtime and measurement directories")
        if args.timeout <= 0:
            raise ValueError("expected a positive timeout")
        if args.preflight:
            result = preflight(args.kit, args.stage)
        else:
            result = join(args.kit, args.abi, args.surfaces, args.stage, args.calls, args.timeout)
        out.parent.mkdir(parents=True, exist_ok=True)
        with out.open("x", encoding="utf8", newline="\n") as stream:
            json.dump(result, stream, ensure_ascii=False, sort_keys=True, indent=2)
            stream.write("\n")
        print(json.dumps(result["summary"], sort_keys=True))
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as error:
        parser.exit(1, f"XRT evidence check failed: {error}\n")


if __name__ == "__main__":
    main()
