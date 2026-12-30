"""Record native function hits from offline XRT examples using test-only GCC providers."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory
import json
import os
import shutil
import subprocess

from check_xrt_examples import stage_toolchain
from check_xrt_package_inputs import BINDINGS, ROOT, audit, digest, member, read
from eco_packages import DEFAULT, XRT_BINDINGS, digest as tree_hash
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, collect
from stage_xrt_distribution import save, source_package
from stage_xrt_providers import build_all


def prepare(xrt, sdk, xl, out, clang=None):
    """Instrument the shared objects only. The compiler supplies XACME separately."""
    for directory in (ROOT / "release", BINDINGS, ROOT / "examples", xrt, sdk, xl.parent):
        if out.is_relative_to(directory.resolve()):
            raise ValueError("build coverage providers outside the input trees")
    if digest(xl.parent / "include/xrt.h") != digest(sdk / "xrt.h"):
        raise ValueError("compiler and coverage SDK mismatch")
    inputs = audit(xrt)
    if inputs["products"].keys() != set(XRT_BINDINGS):
        raise ValueError("XRT package set changed")
    specs = read(DEFAULT)["packages"]
    platform = "win_x64" if os.name == "nt" else "linux_x64"
    runtime = out / platform
    packages = runtime / "extlibs"
    out.mkdir(parents=True)
    packages.mkdir(parents=True)
    tools = stage_toolchain(xl, runtime)
    products = {"xacme": source_package("xacme", packages, specs["xacme"])}
    work = out / "providers"
    products.update(build_all(inputs["products"], specs, packages, work, xrt, sdk, clang, gcov=True))
    notes = {}
    for name in sorted(set(products) - {"xacme"}):
        paths = list((work / name).rglob("*.gcno"))
        if len(paths) != 1 or paths[0].stem in notes:
            raise ValueError(f"expected one distinct coverage file for {name}")
        path = paths[0]
        notes[path.stem] = dict(package=name, file=path.relative_to(out).as_posix(), sha256=digest(path))
    save(out / "providers.json", dict(revision=inputs["revision"], platform=platform, packages=products,
                                      notes=notes, toolchain=tools, extlibsSha256=tree_hash(packages)))
    print(f"Staged {len(notes)} coverage providers under {runtime}", flush=True)


def gcov_functions(document):
    """Read GCC 12/15 JSON, counting function entries, never branch or line hits."""
    if str(document["format_version"]) not in ("1", "2"):
        raise ValueError("unexpected gcov JSON version")
    hits = {}
    for source in document["files"]:
        for row in source["functions"]:
            key = row["name"]
            count = row["execution_count"]
            if type(count) is not int or count < 0 or not isinstance(key, str) or not key:
                raise ValueError(f"invalid gcov counter for {key}")
            if key in hits:
                raise ValueError(f"ambiguous function in a single provider: {key}")
            hits[key] = count
    return hits


def collect_hits(notes, stage, raw, timeout):
    """Combine only this group's data with the exact notes generated for the DLL or SO."""
    result = {}
    for data in sorted(raw.glob("*.gcda")):
        if data.stem not in notes:
            raise ValueError(f"unexpected provider counters: {data.name}")
        row = notes[data.stem]
        name = row["package"]
        path = member(stage, row["file"])
        if name in result or path.stem != data.stem or digest(path) != row["sha256"]:
            raise ValueError(f"changed or duplicate provider notes: {name}")
        # gcov resolves notes and counters by the same basename. Do not read
        # build-time counters created by provider smoke tests.
        with TemporaryDirectory(dir=raw) as scratch:
            tmp = Path(scratch)
            shutil.copyfile(path, tmp / path.name)
            shutil.copyfile(data, tmp / data.name)
            probe = subprocess.run(["gcov", "--json-format", "--stdout", path.name], cwd=tmp,
                                   timeout=timeout, capture_output=True)
            if probe.returncode or probe.stderr:
                raise ValueError(f"{name}: gcov failed: {probe.stderr[:500]!r}")
            result[name] = dict(dataSha256=digest(data), calls=gcov_functions(json.loads(probe.stdout)))
    return result


def summarize(declarations, groups):
    """Indirect calls inside the provider count, and absent counters are never treated as zero."""
    result = {}
    for package, functions in sorted(declarations.items()):
        blocks = {origin: group["providers"][package]["calls"] for origin, group in groups.items()
                  if package in group["providers"]}
        counters = {}
        for name in sorted(functions):
            values = {key: table[name] for key, table in blocks.items() if name in table}
            if values and len(values) != len(blocks):
                raise ValueError(f"inconsistent function tables for {package}/{name}")
            if not values:
                continue
            counters[name] = {k: n for k, n in values.items() if n}
        hits = {k: v for k, v in counters.items() if v}
        result[package] = dict(declared=len(functions), observed=len(hits), hits=hits,
                               zero=sorted(counters.keys() - hits.keys()),
                               noCounter=sorted(set(functions) - counters.keys()))
    return result


def profile_totals(groups, result):
    return dict(programs=sum(len(group["cases"]) for group in groups.values()),
                declared=sum(row["declared"] for row in result.values()),
                observed=sum(row["observed"] for row in result.values()),
                zero=sum(len(row["zero"]) for row in result.values()),
                noCounter=sum(len(row["noCounter"]) for row in result.values()))


def example_key(examples, path):
    """Use the same relative stem as the JIT and standalone example reports."""
    key = path.relative_to(examples).with_suffix("").as_posix()
    if ".." in Path(key).parts:
        raise ValueError(f"example outside package: {path}")
    return key


def example_groups(packages, products, names):
    from xrt_example_guide import example_layout
    from xrt_example_outputs import reviewed_programs

    files, _, helpers, _ = example_layout(packages, products)
    checks = dict(packages={"xmqtt": {"static": products["xmqtt"].get("native")}},
                  examples={"extlibs/" + path: {"role": "program"} for path in files if path not in helpers})
    groups = {name: [] for name in names}
    for name, stem, expected in reviewed_programs(checks, groups):
        groups[name].append((files[f"{name}/examples/{stem}.xl"], expected))
    return groups


def contract_suites():
    """Share the expected output with the per-package test runners."""
    import check_xcron
    import check_xhttp_client
    import check_xhttp_policy as policy
    import check_xhttp_server
    import check_xhttp_url
    import check_ximap
    import check_xllm
    import check_xmail_content
    import check_xmqtt_wire as mqtt
    import check_xpop3
    import check_xredis
    import check_xrpc
    import check_xrudp
    import check_xsmtp
    import check_xssh
    import check_xtp
    import check_xwork
    import check_xws
    import check_xws_client
    import check_xws_group as group
    import check_xws_server

    def combine(name, *groups):
        cases = {}
        for group in groups:
            if cases.keys() & group.keys():
                raise ValueError(f"duplicate {name} test name")
            cases.update(group)
        return cases

    wire = combine("MQTT", mqtt.CASES, mqtt.PROPERTY_CASES, mqtt.COMPAT_CASES, mqtt.CODEC_CASES,
                   mqtt.NEGOTIATION_CASES, mqtt.SESSION_CASES, mqtt.IMAGE_CASES, mqtt.JOURNAL_CASES)
    policy_tests = {src.stem: expected for src, peers, expected in policy.policy_cases(policy.PACKAGE).values()
                    if not peers and src.parent == policy.PACKAGE / "test"}
    return {
        "xcron": check_xcron.CONTRACTS,
        "xhttp": check_xhttp_url.contract_cases(),
        "xhttp-policy": policy_tests,
        "xhttp-client": check_xhttp_client.CONTRACTS,
        "xhttp-server": check_xhttp_server.CONTRACTS,
        "ximap": check_ximap.CONTRACTS,
        "xllm": check_xllm.CONTRACTS["xllm"],
        "xllm-session": check_xllm.CONTRACTS["xllm-session"],
        "xmail": check_xmail_content.CONTRACTS,
        "xmqtt": wire,
        "xpop3": check_xpop3.CONTRACTS,
        "xredis": check_xredis.CONTRACTS,
        "xrpc": check_xrpc.CONTRACTS,
        "xrudp": check_xrudp.CONTRACTS,
        "xsmtp": check_xsmtp.CONTRACTS,
        "xssh": check_xssh.CONTRACTS,
        "xtp": combine("XTP", check_xtp.CONTRACTS, check_xtp.WS_CONTRACTS),
        "xwork": check_xwork.CONTRACTS,
        "xws": check_xws.FRAME_CONTRACTS,
        "xws-client": check_xws_client.CONTRACTS,
        "xws-group": combine("XWS-Group", group.GROUP_CONTRACTS, group.BROADCAST_CONTRACTS),
        "xws-server": check_xws_server.CONTRACTS,
    }


def contract_groups(names):
    """Select self-contained and local loopback tests without extra C peers."""
    suites = contract_suites()
    groups = {}
    for name in sorted(names or suites):
        if name in groups or not suites.get(name):
            raise ValueError(f"unknown or repeated contract suite: {name}")
        groups[name] = [(member(BINDINGS / name / "test", stem + ".xl"), expected)
                        for stem, expected in suites[name].items()]
    return groups


def workloads(packages, products, names, contracts):
    if contracts:
        return contract_groups(names)
    available = set(XRT_BINDINGS) - {"xacme"}
    chosen = sorted(names or available)
    if len(set(chosen)) != len(chosen) or not set(chosen) <= available:
        raise ValueError("select distinct packages available for the chosen workload")
    return example_groups(packages, products, chosen)


def contract_sources(cases):
    """Pin entry points and quoted .xl imports, including cross-package loopback peers."""
    from xrt_example_guide import IMPORT

    sources = {}
    pending = [path for path, _ in cases]
    while pending:
        path = pending.pop().resolve()
        key = path.relative_to(ROOT).as_posix()
        if key in sources:
            continue
        text = path.read_text(encoding="utf-8-sig")
        sources[key] = digest(path)
        pending.extend(path.parent / ref for ref in IMPORT.findall(text))
    return sources


def run_group(xl, name, lessons, stage, out, notes, timeout, *, contracts=False):
    sources = contract_sources(lessons) if contracts else None
    work = out / name
    raw = work / "counters"
    raw.mkdir(parents=True)
    env = os.environ.copy()
    for key in ("XLANG_PACKAGE_PATH", "XLANG_SDK_ROOT", "GCOV_ERROR_FILE"):
        env.pop(key, None)
    # One process at a time writes this group's counters. Different groups
    # never share an output directory, even if they load the same dependency.
    env.update(GCOV_PREFIX=str(raw), GCOV_PREFIX_STRIP="100", GCOV_EXIT_AT_ERROR="1")
    cases = {}
    for path, expected in lessons:
        key = path.stem if contracts else example_key(Path(xl).parent / "extlibs" / name / "examples", path)
        target = work / key
        target.mkdir(parents=True)
        # Keep counters and captured output for the join, never a compiler workspace per lesson.
        with TemporaryDirectory(dir=target, prefix="task-") as scratch:
            active = dict(env, TMPDIR=scratch, TEMP=scratch, TMP=scratch)
            run = subprocess.run([xl, "run", path, "--native-linkage", "dynamic"], cwd=Path(scratch),
                                 env=active, timeout=timeout, capture_output=True)
        (target / "stdout").write_bytes(run.stdout)
        (target / "stderr").write_bytes(run.stderr)
        if (run.returncode or run.stdout.decode("utf8").replace("\r\n", "\n").strip() != expected
                or b"libgcov" in run.stderr.lower()):
            raise ValueError(f"{name}/{key} failed (exit {run.returncode}), see {target}")
        cases[key] = dict(sourceSha256=digest(path), outputSha256=digest(target / "stdout"))
    observed = collect_hits(notes, stage, raw, timeout)
    if name not in observed:
        raise ValueError(f"no dynamic profile for {name}")
    data = dict(cases=cases, providers=observed)
    if contracts:
        if sources != contract_sources(lessons):
            raise ValueError(f"{name}: contract inputs changed during execution")
        data["sourcesSha256"] = sources
    save(work / "counts.json", data)
    print(f"{name}: {len(cases)} programs, {len(observed)} providers", flush=True)
    return name, data


def checked_stage(stage):
    report = read(stage / "providers.json")
    platform = "win_x64" if os.name == "nt" else "linux_x64"
    if report["platform"] != platform or set(report["packages"]) != set(XRT_BINDINGS):
        raise ValueError("incorrect coverage platform or package set")
    runtime = stage / platform
    packages = runtime / "extlibs"
    xl = runtime / ("xl.exe" if os.name == "nt" else "xl")
    providers = [n["package"] for n in report["notes"].values()]
    if sorted(providers) != sorted(set(XRT_BINDINGS) - {"xacme"}):
        raise ValueError("missing or unexpected coverage provider")

    def validate():
        if report != read(stage / "providers.json"):
            raise ValueError("coverage manifest changed")
        for stem, row in report["notes"].items():
            path = member(stage, row["file"])
            if path.name != stem + ".gcno" or digest(path) != row["sha256"]:
                raise ValueError(f"coverage notes changed: {stem}")
        if tree_hash(packages) != report["extlibsSha256"]:
            raise ValueError("coverage installation changed")
        for key, value in report["toolchain"].items():
            if digest(member(runtime, key)) != value:
                raise ValueError(f"coverage compiler changed: {key}")

    validate()
    return report, packages, xl, validate


def measure(xrt, stage, out, names, jobs, timeout, *, contracts=False):
    if out.is_relative_to(stage) or out.is_relative_to(ROOT / "release"):
        raise ValueError("choose a fresh coverage output outside the installed tree")
    report, packages, xl, validate = checked_stage(stage)
    platform = report["platform"]
    programs = workloads(packages, report["packages"], names, contracts)
    out.mkdir(parents=True)
    baseline = read(BASELINE)
    inventory = collect(xrt, baseline, out / "declarations")
    if report["revision"] != inventory["revision"] or inventory != read(DEFAULT_OUT):
        raise ValueError("declarations changed since provider build")
    declarations = {name: read(out / "declarations" / (name + ".json"))["functions"] for name in XRT_BINDINGS}

    def process(name):
        return run_group(xl, name, programs[name], stage, out, report["notes"], timeout, contracts=contracts)

    with ThreadPoolExecutor(jobs) as pool:
        groups = dict(pool.map(process, programs))
    validate()
    result = summarize(declarations, groups)
    totals = profile_totals(groups, result)
    filename = "contracts.json" if contracts else "report.json"
    workload = "contract tests" if contracts else "examples"
    save(out / filename, dict(revision=report["revision"], platform=platform,
        providersSha256=digest(stage / "providers.json"), inventorySha256=digest(DEFAULT_OUT),
        groupSha256={k: digest(out / k / "counts.json") for k in groups}, packages=result, totals=totals,
        scope=f"Dynamic JIT {workload} only. Counts include calls internal to a provider. No proof of complete "
              "behavior, direct binding, performance, or release status. Resident XACME is not instrumented."))
    print(json.dumps(totals, sort_keys=True))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    build = modes.add_parser("build", help="stage an isolated test compiler and instrumented providers")
    run = modes.add_parser("run", help="exercise installed examples and record public function hits")
    for cmd in (build, run):
        cmd.add_argument("--xrt", required=True, type=Path)
        cmd.add_argument("--out", required=True, type=Path)
    build.add_argument("--sdk", required=True, type=Path)
    build.add_argument("--xl", required=True, type=Path)
    build.add_argument("--static-clang", type=Path)
    run.add_argument("--contracts", action="store_true",
                     help="count supported package tests separately in contracts.json")
    run.add_argument("--stage", required=True, type=Path)
    run.add_argument("--package", dest="names", action="append", choices=sorted(set(XRT_BINDINGS) - {"xacme"}))
    run.add_argument("--jobs", type=int, default=2)
    run.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    try:
        if args.mode == "build":
            prepare(args.xrt.resolve(), args.sdk.resolve(), args.xl.resolve(), args.out.resolve(),
                    args.static_clang.resolve() if args.static_clang else None)
        else:
            if args.jobs < 1 or args.timeout < 1:
                parser.error("--jobs and --timeout must be positive")
            measure(args.xrt.resolve(), args.stage.resolve(), args.out.resolve(), args.names, args.jobs, args.timeout,
                    contracts=args.contracts)
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"XRT call coverage failed: {exc}\n")
