"""Check or refresh only the numeric columns of the XRT package progress table."""

import argparse
from collections import Counter
import math
from pathlib import Path
import re

from check_xrt_bench import selection, workload_catalog
from check_xrt_package_inputs import ROOT, read


DOCUMENT = ROOT / "docs/xrt-extension-integration.md"
INVENTORY = ROOT / "dev/extlibs/xrt-integration/declarations.json"
HEADER = "| 批次 | 产品文档 | 上游扩展依赖 | 函数声明 | 独立范例 | 分配一致 | 接入与验收记录 |"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def stage_hash(report):
    values = [h for k, h in report["evidenceSha256"].items() if k.endswith("/stage/report.json")]
    require(len(values) == 1 and re.fullmatch("[0-9a-f]{64}", values[0]), "missing or ambiguous stage receipt")
    return values[0]


def table_rows(inventory, trial, bench, workloads):
    require(inventory["revision"] == trial["revision"] == bench["revision"]
            and stage_hash(trial) == stage_hash(bench), "mixed XRT revisions or installations")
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


def check(benchmark, document, write):
    original = document.read_bytes()
    text = original.decode("utf8")
    if benchmark is None:
        benchmark = linked_benchmark(text)
    bench = read(benchmark)
    trial = bench["trial"]
    require(re.fullmatch(r"xrt-[\w-]+\.json", trial), "invalid trial file name")
    workloads = benchmark_workloads(bench)
    rows = table_rows(read(INVENTORY), read(benchmark.parent / trial), bench, workloads)
    updated = refresh(text, rows).encode("utf8")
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
    parser.add_argument("--write", action="store_true", help="update the three numeric columns in place")
    args = parser.parse_args()
    try:
        count, programs, scenarios = check(args.benchmark, args.document, args.write)
    except (OSError, ValueError, TypeError, KeyError) as exc:
        parser.exit(1, f"XRT progress check failed: {exc}\n")
    print(f"{count} packages, {programs} programs, {scenarios} scenarios")
