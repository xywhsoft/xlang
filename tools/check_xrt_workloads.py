"""Replay XRT example, contract and specialist counters without combining their denominators."""

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from check_xrt_calls import checked_stage, collect_hits, contract_groups, contract_sources, summarize
from check_xrt_evidence import join, require
from check_xrt_package_inputs import BINDINGS, ROOT, digest, read
from eco_packages import digest as tree_hash
from inventory_xrt_extlibs import DEFAULT_OUT
from stage_xrt_distribution import save


# Each runner owns its assertions and local peer. gcov sees dynamic provider
# calls only, even for suites that also exercise the archive and source code.
SUITES = {
    "mqtt": ("xmqtt", "check_xmqtt_tcp_client.py", "checks.json", ["--server-transactions"]),
    "store": ("xmqtt", "check_xmqtt_store.py", "checks.json", []),
    "jwt": ("xjwt", "check_xjwt.py", "checks.json", ["--default-package", "--dynamic-package"]),
    "oauth": ("xoauth2", "check_xoauth2_native.py", "report.json", []),
    "stdio": ("xwork", "check_xwork_mcp.py", "report.json", []),
    "http": ("xwork", "check_xwork_mcp.py", "report.json", ["--http"]),
}


def suite_inputs(name, stage):
    package, script, _, options = SUITES[name]
    return dict(suite=name, args=options, providersSha256=digest(stage / "providers.json"),
                runnerSha256=digest(ROOT / "tools" / script), testsSha256=tree_hash(BINDINGS / package / "test"))


def suite_report(name, work, xl):
    path = work / "run" / SUITES[name][2]
    data = read(path)
    exe = xl.name
    if name in ("stdio", "http"):
        compiler = data["compiler"]
    elif name == "mqtt":
        compiler = data["host"][exe]
    elif name == "jwt":
        compiler = data["toolchainSha256"][exe]
    else:
        compiler = data["compilerSha256"]
    require(compiler == digest(xl) and data["cases"], f"{name}: different compiler or empty report")
    return digest(path)


def run_suite(name, work, stage, index, xl, timeout):
    package, script, filename, options = SUITES[name]
    before = suite_inputs(name, stage)
    raw = work / "counters"
    raw.mkdir(parents=True)
    env = dict(os.environ, GCOV_PREFIX=str(raw), GCOV_PREFIX_STRIP="100", GCOV_EXIT_AT_ERROR="1")
    for key in ("XLANG_PACKAGE_PATH", "XLANG_SDK_ROOT", "GCOV_ERROR_FILE"):
        env.pop(key, None)
    with TemporaryDirectory(dir=work, prefix="suite-") as scratch:
        root = Path(scratch)
        env.update(TMPDIR=scratch, TEMP=scratch, TMP=scratch)
        command = [sys.executable, "-B", "-u", ROOT / "tools" / script, "--xl", xl, "--out", root / "run", *options]
        if name in ("jwt", "mqtt", "store"):
            command += ["--timeout", str(timeout)]
        with (work / "runner.log").open("xb") as log:
            subprocess.run(command, env=env, stdout=log, stderr=subprocess.STDOUT, check=True, cwd=root)
        require(before == suite_inputs(name, stage), f"{name}: changed during run")
        require(b"libgcov" not in (work / "runner.log").read_bytes().lower(), f"{name}: gcov warning")
        report = suite_report(name, root, xl)
        # Replay needs only the original report.
        (work / "run").mkdir()
        shutil.copyfile(root / "run" / filename, work / "run" / filename)
    require(report == suite_report(name, work, xl), f"{name}: saved report changed")
    hits = collect_hits(index["notes"], stage, raw, timeout)
    require(package in hits, f"{name}: no dynamic profile for {package}")
    save(work / "counts.json", dict(inputs=before, reportSha256=report, providers=hits))
    print(f"{name} complete", flush=True)


def check_suites(stage, out, jobs, timeout):
    index, _, xl, validate = checked_stage(stage)
    out.mkdir(parents=True)
    with ThreadPoolExecutor(jobs) as pool:
        futures = [pool.submit(run_suite, name, out / name, stage, index, xl, timeout) for name in SUITES]
        for future in futures:
            future.result()
    validate()
    save(out / "suites.json", {name: digest(out / name / "counts.json") for name in SUITES})


def checked_profiles(stage, contracts, suites, timeout):
    index, _, xl, validate = checked_stage(stage)
    manifest = read(contracts / "contracts.json")
    hashes = read(suites / "suites.json")
    groups = contract_groups(None)
    require(manifest["providersSha256"] == digest(stage / "providers.json")
            and manifest["inventorySha256"] == digest(DEFAULT_OUT)
            and manifest["revision"] == index["revision"] and manifest["platform"] == index["platform"],
            "different contract inputs")
    require(manifest["groupSha256"].keys() == groups.keys() and hashes.keys() == SUITES.keys(),
            "incomplete set of contract or specialist suites")

    def replay(work, expected, package):
        file = work / "counts.json"
        require(digest(file) == expected, f"{work}: changed profile")
        data = read(file)
        profiles = collect_hits(index["notes"], stage, work / "counters", timeout)
        require(package in profiles and data["providers"] == profiles, f"{work}: invalid counters")
        return data

    tests, extra = {}, {}
    for name, cases in groups.items():
        work = contracts / name
        data = replay(work, manifest["groupSha256"][name], name)
        require(data["cases"].keys() == {p.stem for p, _ in cases}, f"{name}: contract set changed")
        require(data.get("sourcesSha256") == contract_sources(cases), f"{name}: changed contract inputs")
        for source, expected in cases:
            record = data["cases"][source.stem]
            stdout = work / source.stem / "stdout"
            require(digest(source) == record["sourceSha256"] and digest(stdout) == record["outputSha256"]
                    and stdout.read_text("utf8").strip() == expected, f"{source}: changed contract")
        tests[name] = data
    for name, (package, _, _, _) in SUITES.items():
        work = suites / name
        data = replay(work, hashes[name], package)
        require(data["inputs"] == suite_inputs(name, stage)
                and data["reportSha256"] == suite_report(name, work, xl), f"{name}: changed inputs or report")
        extra[name] = data
    validate()
    return tests, extra, manifest


def shared_provider_hits(package, symbol, row, declarations, contracts):
    """Report the consumer's own groups at the owner, without counting a second hit."""
    provider = row["provider"]
    owner = declarations.get(provider, {}).get(symbol)
    mapping = row["language"]
    require(provider != package and provider == mapping["package"] and owner is not None
            and owner["provider"] == provider and owner["language"]["package"] == provider
            and owner["language"]["kind"] == "paths" and owner["language"]["path"] == mapping["path"],
            f"{package}/{symbol}: inconsistent shared provider")
    signatures = {item["declaration"] for item in row["declarations"]}
    require(signatures and signatures == {item["declaration"] for item in owner["declarations"]},
            f"{package}/{symbol}: different shared declarations")
    hits = {}
    for kind, origins in (("examples", owner["callsByExamplePackage"]),
                          ("contracts", contracts[provider]["hits"].get(symbol, {}))):
        if package in origins:
            value = origins[package]
            require(type(value) is int and value > 0, f"{package}/{symbol}: invalid shared count")
            hits[kind] = value
    return hits


def equivalent_target(package, symbol, row, rows, cases, suites):
    """Show observations at the implementation. They cannot identify the calling wrapper."""
    mapping = row["language"]
    path = mapping.get("path")
    require(isinstance(path, list) and path and all(isinstance(step, str) and step for step in path),
            f"{package}/{symbol}: invalid equivalent target route")
    key = path[-1]
    target = rows.get(key)
    direct = target["language"] if target else {}
    require(mapping.get("package") == row["provider"] == package and key != symbol and target is not None
            and target["provider"] == direct.get("package") == package
            and direct["kind"] == "paths" and direct.get("path") and direct["path"][-1] == key,
            f"{package}/{symbol}: inconsistent equivalent target")
    hits = {}
    for source, counts in (("examples", target["callsByExamplePackage"]),
                           ("contracts", cases.get(key, {})), ("suites", suites.get(key, {}))):
        if counts:
            require(all(type(count) is int and count > 0 for count in counts.values()),
                    f"{package}/{symbol}: invalid equivalent target count")
            hits[source] = dict(sorted(counts.items()))
    return dict(symbol=key, path=path, hits=hits)


def observations(evidence, tests, extra, manifest):
    """Classify each package declaration once. Retain all observed origins."""
    declarations = {k: v["functions"] for k, v in evidence["packages"].items()}
    contracts = summarize(declarations, tests)
    require(contracts == manifest["packages"], "contract summary differs from profiles")
    specialist = summarize(declarations, extra)
    products, totals = {}, Counter()
    for name, rows in declarations.items():
        cases = contracts[name]["hits"]
        suites = specialist[name]["hits"]
        counts, functions = Counter(), {}
        for symbol, row in rows.items():
            own = row["callsByExamplePackage"]
            kind = row["language"]["kind"]
            if own:
                state = "examples"
            elif symbol in cases:
                state = "additionalContracts"
            elif symbol in suites:
                state = "additionalSuites"
            elif row["observation"] == "noCounter":
                state = "noCounter"
            elif kind == "equivalent":
                state = "equivalentZero"
            else:
                state = "unobserved"
            counts[state] += 1
            functions[symbol] = dict(state=state, kind=kind, provider=row["provider"], examples=sorted(own),
                                     contracts=sorted(cases.get(symbol, {})), suites=sorted(suites.get(symbol, {})))
            if state == "equivalentZero":
                functions[symbol]["equivalentTarget"] = equivalent_target(name, symbol, row, rows, cases, suites)
            if state == "noCounter" and kind == "shared":
                hits = shared_provider_hits(name, symbol, row, declarations, contracts)
                if hits:
                    functions[symbol]["sharedProviderHits"] = hits
        counts["declared"] = len(rows)
        counts["observed"] = counts["examples"] + counts["additionalContracts"] + counts["additionalSuites"]
        totals.update(counts)
        products[name] = dict(summary=dict(counts), functions=functions)
    totals.setdefault("unobserved", 0)
    return dict(summary=dict(totals), packages=products)


def resident_evidence(evidence, kit, stage, folder, sdk, server, timeout):
    """Replay the resident program counters without counting them as provider hits."""
    from check_xacme_calls import check

    providers = stage / "providers.json"
    inputs = folder / "inputs.json"
    result = folder / "report.json"
    require(digest(providers) == evidence["inputsSha256"]["providers"], "different coverage providers")
    toolchain = read(providers)["toolchain"]
    recorded = read(inputs)
    for key, value in recorded["toolchain"].items():
        require(toolchain.get(key) == value, f"different resident compiler input: {key}")
    require(recorded["headers"]["xrt.h"] == evidence["sdkSha256"], "different resident SDK")
    package = kit / "runtime/extlibs/xacme"
    require(recorded["package"] == {p.relative_to(package).as_posix(): digest(p)
                                    for p in package.rglob("*") if p.is_file()}, "different resident XACME package")
    xl = folder / "runtime" / ("xl.exe" if evidence["platform"] == "win_x64" else "xl")
    before = digest(result)
    if "recordsSha256" in read(result):
        # The instrumented stage also carries provider-specific files. Use the
        # original package from the kit with the verified compiler instead.
        from check_xrt_examples import stage_toolchain

        with TemporaryDirectory(prefix="resident-") as temp:
            runtime = Path(temp)
            stage_toolchain(stage / evidence["platform"] / xl.name, runtime)
            shutil.copytree(package, runtime / "extlibs/xacme")
            summary = check(runtime / xl.name, sdk, folder, timeout, verify_only=True, server=server)
    else:
        summary = check(xl, sdk, folder, timeout, verify_only=True, server=server)
    data = read(result)
    require(before == digest(result) and data["summary"] == summary and recorded == read(inputs)
            and data["inputsSha256"] == digest(inputs), "resident measurements changed during replay")
    require(data["revision"] == evidence["revision"], "different resident XRT revision")
    names = evidence["packages"]["xacme"]["functions"].keys()
    require(set(summary["hits"]) | set(summary["zero"]) == names and summary["declared"] == len(names),
            "different resident declarations")
    return dict(scope=data["scope"], reportSha256=before, inputsSha256=data["inputsSha256"],
                programs=len(data["cases"]), summary=summary)


def audit(args):
    evidence = join(args.kit, args.abi, args.surfaces, args.stage, args.calls, args.timeout)
    tests, extra, manifest = checked_profiles(args.stage, args.contracts, args.suites, args.timeout)
    report = observations(evidence, tests, extra, manifest)
    if args.resident:
        server = args.xrt.resolve() / "tools/acme_mock_server.py" if args.xrt else None
        report["residentXacme"] = resident_evidence(evidence, args.kit, args.stage, args.resident.resolve(),
                                                    args.sdk.resolve(), server, args.timeout)
    inputs = dict(evidence["inputsSha256"], contracts=digest(args.contracts / "contracts.json"),
                  suites=digest(args.suites / "suites.json"))
    return dict(schema=1, revision=evidence["revision"], platform=evidence["platform"], inputsSha256=inputs,
                examplePrograms=evidence["summary"]["programs"], contractPrograms=sum(len(t["cases"]) for t in tests.values()),
                suites=sorted(extra), **report,
                scope="Per-product declaration union. Includes indirect and internal calls, not a branch, "
                      "semantic, performance or delivery check. Hits at an equivalent target do not prove "
                      "that a particular wrapper ran and are never credited to it.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    run = modes.add_parser("run", help="run the local specialist suites with instrumented providers")
    run.add_argument("--jobs", type=int, default=2)
    verify = modes.add_parser("join", help="verify all raw counters and merge separate observations")
    inputs = ("kit", "abi", "surfaces", "calls", "contracts", "suites")
    for name in inputs:
        verify.add_argument("--" + name, type=Path, required=True)
    verify.add_argument("--resident", type=Path, help="also replay a separate check_xacme_calls.py result")
    verify.add_argument("--sdk", type=Path, help="matched include directory used for --resident")
    verify.add_argument("--xrt", type=Path, help="XRT checkout for a resident loopback run")
    for cmd in (run, verify):
        cmd.add_argument("--stage", type=Path, required=True)
        cmd.add_argument("--out", type=Path, required=True)
        cmd.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    try:
        args.stage = args.stage.resolve()
        out = args.out.resolve()
        roots = [args.stage, ROOT / "release", BINDINGS]
        if args.mode == "join":
            roots.extend(getattr(args, key).resolve() for key in inputs)
            require(bool(args.resident) == bool(args.sdk) and (not args.xrt or args.resident),
                    "--resident and --sdk must be used together, with --xrt only for loopback")
            roots.extend(path.resolve() for path in (args.resident, args.sdk, args.xrt) if path)
        require(not out.exists() and not any(out.is_relative_to(p) for p in roots),
                "choose a fresh output outside runtime, measurements and packages")
        require(args.timeout > 0 and getattr(args, "jobs", 1) > 0, "expected positive jobs and timeout")
        if args.mode == "run":
            check_suites(args.stage, out, args.jobs, args.timeout)
        else:
            result = audit(args)
            out.parent.mkdir(parents=True, exist_ok=True)
            with out.open("x", encoding="utf8", newline="\n") as stream:
                json.dump(result, stream, sort_keys=True, indent=2)
                stream.write("\n")
            print(json.dumps(result["summary"], sort_keys=True))
            if "residentXacme" in result:
                counts = result["residentXacme"]["summary"]
                print(f"XACME resident coverage (separate): {counts['observed']}/{counts['declared']}")
    except (OSError, ValueError, TypeError, KeyError, subprocess.SubprocessError) as error:
        parser.exit(1, f"XRT workload verification failed: {error}\n")


if __name__ == "__main__":
    main()
