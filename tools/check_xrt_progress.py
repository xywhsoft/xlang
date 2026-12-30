"""Check the current lesson catalog and the measured XRT package table separately."""

import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path, PurePosixPath
import re
import subprocess

from check_xrt_bench import selection, workload_catalog
from check_xrt_package_inputs import BINDINGS, ROOT, read
from xrt_example_outputs import catalog


DOCUMENT = ROOT / "docs/xrt-extension-integration.md"
INVENTORY = ROOT / "dev/extlibs/xrt-integration/declarations.json"
HEADER = "| 批次 | 产品文档 | 上游扩展依赖 | 函数声明 | 独立范例 | 分配一致 | 接入与验收记录 |"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def stage_hash(report):
    evidence = report["evidenceSha256"]
    # Rebuilt kits can keep their installation check in a separate numbered
    # stage directory. Never guess which run to use if more than one is pinned.
    values = [h for k, h in evidence.items() if re.search(r"/stage(?:[1-9][0-9]*)?/report\.json\Z", k)]
    require(len(values) <= 1, "missing or ambiguous stage receipt")
    # Some trials kept the original report beside the archive instead of a second staged copy.
    if "archive" in report and "evidenceRoot" in report:
        archive = PurePosixPath(report["archive"].replace("\\", "/"))
        root = PurePosixPath(report["evidenceRoot"].replace("\\", "/"))
        if archive.is_relative_to(root) and ".." not in archive.parts:
            key = archive.relative_to(root).with_name("report.json").as_posix()
            if key in evidence:
                values.append(evidence[key])
    require(values and all(h == values[0] for h in values) and re.fullmatch("[0-9a-f]{64}", values[0]),
            "missing or ambiguous stage receipt")
    return values[0]


def check_pair_counts(bench, proof, workloads):
    total = bench["scenarios"]
    require(all(type(bench[k]) is int and bench[k] > 0 and type(proof[k]) is int
                and proof[k] == bench[k] for k in ("scenarios", "pairs", "warm")), "pair metadata mismatch")
    cold, warm, both = (proof[k] for k in ("allColdMatch", "allWarmMatch", "allMatch"))
    require(all(type(n) is int and 0 <= n <= total for n in (cold, warm, both))
            and cold + warm - total <= both <= min(cold, warm), "invalid pair totals")
    if "differences" not in proof:  # Early receipts stored only aggregate counts.
        require(bench.get("workloadVersion", 1) < 12, "missing pair differences")
        return
    differences = proof["differences"]
    require(isinstance(differences, dict) and differences.keys() <= workloads,
            "unknown pair workload")
    blocks = Counter()
    for key, phases in differences.items():
        require(isinstance(phases, dict) and phases and phases.keys() <= {"cold", "warm"},
                f"invalid pair phases for {key}")
        for phase, records in phases.items():
            blocks[phase] += 1
            require(isinstance(records, list) and records, f"missing pair records for {key}")
            seen = set()
            for record in records:
                index = record["pair"]
                require(type(index) is int and 1 <= index <= proof["pairs"] and index not in seen,
                        f"invalid pair index for {key}")
                seen.add(index)
                c, xl = record["c"], record["xlang"]
                require(c != xl and all(isinstance(v, list) and len(v) == 2
                                        and all(type(n) is int and n >= 0 for n in v) for v in (c, xl)),
                        f"invalid pair difference for {key}")
    require((cold, warm, both) == (total - blocks["cold"], total - blocks["warm"], total - len(differences)),
            "pair totals differ")


def check_pairs(bench):
    proof = bench["allocationPairs"]
    check_pair_counts(bench, proof, bench.get("warmResults", {}).keys())
    if "differences" not in proof:
        return
    differences = proof["differences"]
    for key, (c, xl) in bench["warmResults"].items():
        require(c[1:] == xl[1:] or "warm" in differences.get(key, {}), f"missing warm difference for {key}")


def refresh_summary(text, bench):
    prefix = "按热调用中位数统计为 "
    middle = "，要求每对首次和热调用均一致时为 "
    pattern = re.escape(prefix) + r"[0-9]+/[0-9]+" + re.escape(middle) + r"[0-9]+/[0-9]+。"
    total = bench["scenarios"]
    summary = (f"{prefix}{bench['allocationMedians'].get('same', 0)}/{total}"
               f"{middle}{bench['allocationPairs']['allMatch']}/{total}。")
    updated, count = re.subn(pattern, summary, text)
    require(text.count(prefix) == count == 1, "expected one allocation summary")
    return updated


def table_rows(inventory, trial, bench, workloads):
    require(inventory["revision"] == trial["revision"] == bench["revision"]
            and stage_hash(trial) == stage_hash(bench), "mixed XRT revisions or installations")
    if "toolchain" in bench and "toolchain" in trial:
        require(isinstance(bench["toolchain"], dict) and isinstance(trial["toolchain"], dict)
                and bench["toolchain"] and bench["toolchain"].items() <= trial["toolchain"].items(),
                "mixed toolchain inputs")
    packages = inventory["products"]
    examples = trial["installedExamples"]
    require(packages.keys() == examples.keys() == bench["perPackage"].keys()
            == {k.split("/")[0] for k in workloads}, "package list mismatch")
    guide = trial["tree"]["guide"]
    for key in ("programs", "support"):
        require(guide[key] == sum(v[key] for v in examples.values()), f"wrong {key} count")
    require(guide["programs"] + guide["support"] == trial["checkedFiles"], "wrong file count")
    raw = bench["warmResults"]
    require(raw.keys() == workloads and len(raw) == bench["scenarios"], "missing or unexpected workload")
    summary = {name: Counter() for name in packages}
    for key, pair in raw.items():
        require(len(pair) == 2 and all(len(row) == 3 and all(type(v) in (int, float) and math.isfinite(v)
                                                            and v >= 0 for v in row) for row in pair),
                f"bad measurements for {key}")
        reference, language = pair
        deltas = [round(language[i] - reference[i], 6) for i in (1, 2)]
        tally = summary[key.split("/")[0]]
        tally["all"] += 1
        tally["same" if not any(deltas) else "extra" if min(deltas) >= 0 else "other"] += 1
    require(all(dict(counts) == bench["perPackage"][k] for k, counts in summary.items())
            and dict(sum(summary.values(), Counter())) == bench["allocationMedians"], "allocation totals differ")
    if bench.get("workloadVersion", 1) >= 12:
        require("allocationPairs" in bench, "missing pair proof")
    if "allocationPairs" in bench:
        check_pairs(bench)
    return {name: (packages[name]["uniqueNames"]["functions"], examples[name]["programs"],
                   f"{counts['same']}/{counts['all']}") for name, counts in summary.items()}


def refresh(text, rows):
    lines = text.splitlines(keepends=True)
    headers = [i for i, line in enumerate(lines) if line.rstrip() == HEADER]
    require(len(headers) == 1, "expected one package table")
    seen = set()
    start = headers[0] + 2
    for i in range(start, len(lines)):
        if not lines[i].startswith("|"):
            break
        columns = lines[i].split("|", 7)
        require(len(columns) == 8 and re.fullmatch(r" \d+ ", columns[4])
                and re.fullmatch(r" \d+ ", columns[5]) and re.fullmatch(r" \d+/\d+ ", columns[6]),
                "invalid numeric columns in package table")
        link = re.fullmatch(r" \[([\w-]+)\]\(\.\./lib/bindings/\1/README\.md\) ", columns[2])
        require(link and link[1] in rows and link[1] not in seen, f"unexpected package link {columns[2]}")
        name = link[1]
        seen.add(name)
        columns[4:7] = [f" {value} " for value in rows[name]]
        lines[i] = "|".join(columns)
    require(seen == rows.keys(), "incomplete package table")
    return "".join(lines)


def benchmark_workloads(bench):
    catalog = workload_catalog(bench.get("workloadVersion", 1))
    return {f"{name}/{mode}/{case}" for name, mode in selection(None, "both")
            for program in catalog[name].programs() for case in program.scenarios}


def linked_benchmark(text):
    label = "[总表性能记录]"
    matches = re.findall(r"\[总表性能记录\]\(\.\./dev/release-materials/provenance/(xrt-bench-[\w-]+\.json)\)", text)
    require(text.count(label) == len(matches) == 1, "expected one XRT benchmark receipt link")
    return ROOT / "dev/release-materials/provenance" / matches[0]


def catalog_size(bindings, products, lessons):
    """Count only reviewed program entries, including the hosted MQTT examples."""
    require(lessons.keys() == products.keys(), "catalog package list mismatch")
    for name, entries in lessons.items():
        roots = [bindings / name / "examples"]
        if name == "xmqtt":
            roots.append(bindings / name / "hosted/examples")
        require(entries, f"empty example catalog for {name}")
        for stem in entries:
            require(sum((root / f"{stem}.xl").is_file() for root in roots) == 1,
                    f"missing or ambiguous example source for {name}/{stem}")
    return sum(map(len, lessons.values()))


def refresh_catalog(text, programs):
    label = "主线范例清单共有 "
    pattern = re.escape(label) + r"[0-9]+ 个独立程序"
    updated, count = re.subn(pattern, f"{label}{programs} 个独立程序", text)
    require(text.count(label) == count == 1, "expected one source catalog count")
    return updated


def trial_inventory(trial):
    """Read the measured declarations without switching the working tree."""
    revision = trial.get("bindingsRevision")
    digest = trial.get("declarationsSha256")
    require(isinstance(revision, str) and re.fullmatch("[0-9a-f]{40}", revision)
            and isinstance(digest, str) and re.fullmatch("[0-9a-f]{64}", digest),
            "trial needs a full bindings revision and declaration digest")
    source = f"{revision}:{INVENTORY.relative_to(ROOT).as_posix()}"
    result = subprocess.run(["git", "cat-file", "blob", source], cwd=ROOT, capture_output=True)
    require(result.returncode == 0, f"cannot read trial declarations at {revision}")
    require(hashlib.sha256(result.stdout).hexdigest() == digest, "trial declaration digest mismatch")
    return json.loads(result.stdout)


def check(benchmark, document, write, *, use_trial_inventory=False):
    original = document.read_bytes()
    text = original.decode("utf8")
    if benchmark is None:
        benchmark = linked_benchmark(text)
    bench = read(benchmark)
    trial = bench["trial"]
    require(re.fullmatch(r"xrt-[\w-]+\.json", trial), "invalid trial file name")
    workloads = benchmark_workloads(bench)
    receipt = read(benchmark.parent / trial)
    inventory = trial_inventory(receipt) if use_trial_inventory else read(INVENTORY)
    rows = table_rows(inventory, receipt, bench, workloads)
    programs = catalog_size(BINDINGS, inventory["products"], catalog(hosted_mqtt=True))
    updated = refresh_catalog(refresh(text, rows), programs)
    if "allocationPairs" in bench:
        updated = refresh_summary(updated, bench)
    updated = updated.encode("utf8")
    if original != updated:
        require(write, f"stale package progress in {document}")
        require(document.read_bytes() == original, "document changed while checking")
        document.write_bytes(updated)
    return len(rows), sum(row[1] for row in rows.values()), len(workloads)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--benchmark", type=Path,
                        help="override the paired benchmark receipt linked from the progress table")
    parser.add_argument("--document", type=Path, default=DOCUMENT)
    parser.add_argument("--trial-inventory", action="store_true",
                        help="verify the table using the trial's Git snapshot and SHA-256, keeping the live lesson catalog")
    parser.add_argument("--write", action="store_true", help="refresh source count, allocation summary and table")
    args = parser.parse_args()
    try:
        count, programs, scenarios = check(args.benchmark, args.document, args.write,
                                           use_trial_inventory=args.trial_inventory)
    except (OSError, ValueError, TypeError, KeyError) as exc:
        parser.exit(1, f"XRT progress check failed: {exc}\n")
    print(f"{count} packages, {programs} installed programs, {scenarios} scenarios")
