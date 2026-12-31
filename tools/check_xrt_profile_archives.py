"""Replay archived XRT native profiles without rebuilding the instrumented SDK."""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import re
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from check_xrt_calls import collect_hits, profile_totals, summarize
from check_xrt_evidence import example_observation, require
from check_xrt_package_inputs import digest, read
from check_xrt_workloads import SUITES, observations


def checked_bytes(archive, key, expected):
    data = archive.read(key)
    require(sha256(data).hexdigest() == expected, f"changed archive member: {key}")
    return data


def restore_notes(archive, notes, root):
    # Only flat compiler-generated names reach disk. Never extract archive paths.
    require(len(archive.infolist()) == len(notes), "wrong number of note files")
    packages = {}
    for stem, row in notes.items():
        require(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]*", stem), "invalid counter stem")
        name = row["package"]
        require(name not in packages and row["file"] == f"providers/{name}/{stem}.gcno",
                f"{name}: inconsistent provider notes")
        target = root / (stem + ".gcno")
        target.write_bytes(checked_bytes(archive, row["file"], row["sha256"]))
        packages[name] = stem
    return packages


def replay_group(archive, key, expected, owner, packages, root, timeout):
    group = json.loads(checked_bytes(archive, f"{key}/counts.json", expected))
    providers = group["providers"]
    require(owner in providers and providers.keys() <= packages.keys(), f"{key}: missing or unknown provider")
    counters = {name: packages[name] + ".gcda" for name in providers}
    prefix = key + "/counters/"
    require({p for p in archive.namelist() if p.startswith(prefix)} == {prefix + p for p in counters.values()},
            f"{key}: different counter set")
    with TemporaryDirectory(dir=root) as folder:
        raw = Path(folder)
        notes = {}
        for name, filename in counters.items():
            data = checked_bytes(archive, prefix + filename, providers[name]["dataSha256"])
            (raw / filename).write_bytes(data)
            stem = packages[name]
            note = stem + ".gcno"
            notes[stem] = dict(file=note, package=name, sha256=digest(root / note))
        require(collect_hits(notes, root, raw, timeout) == providers, f"{key}: gcov counts differ")
    return group


def check_programs(archive, name, group, sources):
    require(group["cases"].keys() == sources.keys(), f"{name}: different program set")
    for key, row in group["cases"].items():
        require(row["sourceSha256"] == sources[key], f"{name}/{key}: changed source")
        checked_bytes(archive, f"{name}/{key}/stdout", row["outputSha256"])
        require(b"libgcov" not in archive.read(f"{name}/{key}/stderr").lower(),
                f"{name}/{key}: coverage diagnostic")


def check_archive(archive, expected):
    names = archive.namelist()
    require(len(names) == len(set(names)), "duplicate archive member")
    require({p.split("/")[0] for p in names if p.endswith("/counts.json")} == set(expected),
            "different group set")


def replay_programs(folder, filename, manifest, packages, root, timeout, declarations, sources):
    groups = {}
    contracts = filename == "contracts"
    report = "contracts.json" if contracts else "report.json"
    with ZipFile(folder / (filename + ".zip")) as archive:
        check_archive(archive, sources)
        checked_bytes(archive, report, digest(folder / report))
        require(manifest["groupSha256"].keys() == sources.keys(), f"{filename}: incomplete groups")
        for name, symbols in declarations.items():
            table = json.loads(archive.read(f"declarations/{name}.json"))
            require(table["product"] == name and table["revision"] == manifest["revision"]
                    and table["functions"] == {k: v["declarations"] for k, v in symbols.items()},
                    f"{name}: different declarations")
        inputs = {}
        for name, expected in manifest["groupSha256"].items():
            data = replay_group(archive, name, expected, name, packages, root, timeout)
            if contracts:
                require(len(data["cases"]) == sources[name], f"{name}: contract total differs")
                hashes = data["sourcesSha256"]
                for key, value in hashes.items():
                    require(inputs.setdefault(key, value) == value, f"{key}: conflicting contract source")
                cases = {key: hashes[f"lib/bindings/{name}/test/{key}.xl"] for key in data["cases"]}
            else:
                cases = sources[name]
            check_programs(archive, name, data, cases)
            groups[name] = data
    if contracts:
        require(inputs == read(folder / "inputs.json")["sources"], "contract sources changed")
    result = summarize(declarations, groups)
    require(result == manifest["packages"], f"{filename}: function counts differ")
    require(manifest["totals"] == profile_totals(groups, result), f"{filename}: changed totals")
    return groups


def replay_suites(folder, packages, root, timeout):
    groups = {}
    with ZipFile(folder / "specialists.zip") as archive:
        check_archive(archive, SUITES)
        hashes = json.loads(checked_bytes(archive, "suites.json", digest(folder / "suites.json")))
        require(hashes.keys() == SUITES.keys(), "incomplete specialist suites")
        for name, (owner, _, report, options) in SUITES.items():
            data = replay_group(archive, name, hashes[name], owner, packages, root, timeout)
            inputs = data["inputs"]
            require(inputs["suite"] == name and inputs["args"] == options
                    and inputs["providersSha256"] == digest(folder / "providers.json"),
                    f"{name}: inconsistent specialist inputs")
            checked_bytes(archive, f"{name}/run/{report}", data["reportSha256"])
            groups[name] = data
    return groups


def example_sources(stage, providers):
    require(stage["revision"] == providers["revision"], "wrong staging revision")
    sources = {key: {} for key in providers["packages"] if key != "xacme"}
    for path, row in stage["examples"].items():
        if row["role"] == "program" and not path.startswith("extlibs/xacme/"):
            prefix, name, folder, file = path.split("/", 3)
            require(prefix == "extlibs" and folder == "examples" and file.endswith(".xl") and row["passed"],
                    f"bad staged program: {path}")
            sources[name][file[:-3]] = row["sha256"]
    return sources


def check_example_observations(evidence, examples):
    """Check the origin of each hit, including functions with no counter."""
    totals = Counter()
    for name, package in evidence["packages"].items():
        counts = examples["packages"][name]
        missing = set(counts["noCounter"])
        states = Counter()
        for symbol, row in package["functions"].items():
            calls = counts["hits"].get(symbol, {})
            state = example_observation(name, calls, symbol in missing)
            require(row["callsByExamplePackage"] == calls and row["observation"] == state,
                    f"{name}/{symbol}: different origins")
            states[state] += 1
        require(package["observations"] == dict(states), f"{name}: different example totals")
        totals.update(states)
    totals["declared"] = sum(totals.values())
    totals["programs"] = examples["totals"]["programs"]
    require(evidence["summary"] == dict(totals), "different example summary")


def replay(folder, stage, timeout):
    providers = read(folder / "providers.json")
    pins = read(folder / "inputs.json")
    require(digest(stage) == pins["inputSha256"], "changed staging report")
    sources = example_sources(read(stage), providers)
    evidence = read(folder / "joined.json")
    combined = read(folder / "merged.json")
    examples = read(folder / "report.json")
    contracts = read(folder / "contracts.json")
    inputs = evidence["inputsSha256"]
    require(inputs["providers"] == digest(folder / "providers.json")
            and inputs["calls"] == digest(folder / "report.json")
            and combined["inputsSha256"] == dict(inputs, contracts=digest(folder / "contracts.json"),
                                                 suites=digest(folder / "suites.json")), "mixed profile inputs")
    for report in (evidence, combined, examples, contracts):
        require(all(report[k] == providers[k] for k in ("revision", "platform"))
                and report["packages"].keys() == providers["packages"].keys(), "different profile targets")
    for report in (examples, contracts):
        require(report["providersSha256"] == inputs["providers"] and report["inventorySha256"] == inputs["inventory"],
                "changed provider or declarations")
    declarations = {name: row["functions"] for name, row in evidence["packages"].items()}
    with TemporaryDirectory(prefix="xrt-profile-") as temp:
        root = Path(temp).resolve()
        with ZipFile(folder / "notes.zip") as archive:
            packages = restore_notes(archive, providers["notes"], root)
        require(packages.keys() == sources.keys(), "wrong provider set")
        args = packages, root, timeout, declarations
        programs = replay_programs(folder, "examples", examples, *args, sources)
        tests = replay_programs(folder, "contracts", contracts, *args, pins["suites"])
        extra = replay_suites(folder, packages, root, timeout)
    check_example_observations(evidence, examples)
    product = observations(evidence, tests, extra, contracts)
    require(all(combined[key] == value for key, value in product.items())
            and combined["examplePrograms"] == examples["totals"]["programs"]
            and combined["contractPrograms"] == contracts["totals"]["programs"]
            and combined["suites"] == sorted(extra), "different combined observations")
    return dict(summary=product["summary"], examples=combined["examplePrograms"], contracts=combined["contractPrograms"],
                groups=len(programs) + len(tests) + len(extra),
                profiles=sum(len(row["providers"]) for group in (programs, tests, extra) for row in group.values()))


def check_receipt_details(record, merged, folder):
    # Initial receipts only recorded the totals and the replay result.
    details = {"inputsSha256", "programs", "examples", "sharedProviderHits", "equivalentTargets"}
    if record.get("schema", 1) == 1 and details.isdisjoint(record):
        return
    require(record.get("schema") == 2 and details <= record.keys(), "incomplete profile receipt")
    programs = dict(examples=merged["examplePrograms"], contracts=merged["contractPrograms"],
                    contractGroups=len(read(folder / "inputs.json")["suites"]), suites=merged["suites"])
    require(record["inputsSha256"] == merged["inputsSha256"] and record["programs"] == programs
            and record["examples"] == read(folder / "joined.json")["summary"], "different receipt totals or inputs")
    for field, key in (("sharedProviderHits", "sharedProviderHits"), ("equivalentTargets", "equivalentTarget")):
        targets = {f"{name}/{symbol}": row[key] for name, package in merged["packages"].items()
                   for symbol, row in package["functions"].items() if key in row}
        require(record[field] == targets, f"different receipt {field}")


def verify(receipt, root=None, timeout=180):
    record = read(receipt)
    base = Path(root or record["evidenceRoot"]).resolve(strict=True)
    folder = base / record["profiles"]
    stage = base / record["stageReport"]
    files = ["providers.json", "inputs.json", "notes.zip", "specialists.zip", "examples.zip", "contracts.zip",
             "suites.json", "report.json", "contracts.json", "joined.json", "merged.json"]
    for path in [stage, *(folder / filename for filename in files)]:
        key = path.resolve(strict=True).relative_to(base).as_posix()
        require(record["evidenceSha256"].get(key) == digest(path), f"changed observation file: {key}")
    merged = read(folder / "merged.json")
    require(all(record[k] == merged[k] for k in ("platform", "revision", "summary"))
            and record["byPackage"] == {name: row["summary"] for name, row in merged["packages"].items()},
            "different receipt totals or target")
    check_receipt_details(record, merged, folder)
    result = replay(folder, stage, timeout)
    require(result == record["replay"], "different replay results")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--receipt", type=Path, required=True)
    parser.add_argument("--root", type=Path, help="relocated evidence tree with unchanged relative paths")
    parser.add_argument("--timeout", type=int, default=180, help="seconds per gcov process")
    args = parser.parse_args()
    print(json.dumps(verify(args.receipt, args.root, args.timeout), indent=2))
