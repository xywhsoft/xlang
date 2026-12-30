"""Check the Windows and Linux allocation receipts and render a per-package table."""

import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import re

from check_xrt_progress import benchmark_workloads, check_pair_counts, check_pairs, require


def compare(windows, linux, detail=None):
    """The two receipts contain independent pair counts. A median cannot replace them."""
    require(linux["schema"] == 1 and linux["platform"] == "linux_x64", "invalid Linux receipt")
    for key in ("revision", "bindingsRevision", "workloadVersion", "pairs", "warm", "scenarios"):
        require(windows[key] == linux[key], f"mixed {key}")
    workloads = benchmark_workloads(windows)
    total = len(workloads)
    require(total == windows["scenarios"] and workloads == windows["warmResults"].keys(),
            "missing or unexpected scenario")
    require(windows["processes"] == linux["processesPerPlatform"] == total * 2 * windows["pairs"]
            and windows["images"] == linux["imagesPerPlatform"], "inconsistent run size")
    check_pairs(windows)
    proof = windows["allocationPairs"]
    # Earlier Windows campaigns retained more than one set of measurements.
    # Match the report that produced the pairs, then bind its archive by directory.
    reports = [k for k, h in windows["evidenceSha256"].items()
               if k.endswith("/report.json") and h == proof["benchmarkSha256"]]
    require(len(reports) == 1, "ambiguous Windows report")
    prefix = reports[0].removesuffix("report.json")
    for file in ("report.json", "records.zip", "measure.json", "pinned.json"):
        key = prefix + file
        require(key in windows["evidenceSha256"]
                and linux["evidenceSha256"].get(key) == windows["evidenceSha256"][key],
                f"different Windows evidence for {file}")

    comparison = linux["comparison"]

    def cases(key):
        names = comparison[key]
        require(names == sorted(set(names)) and set(names) <= workloads, f"invalid {key}")
        return set(names)

    either = cases("either")
    win_only, lin_only, changed = cases("windowsOnly"), cases("linuxOnly"), cases("detailMismatch")
    win, lin = either - lin_only, either - win_only
    require(win_only.isdisjoint(lin_only) and win_only | lin_only <= changed <= either
            and win == proof["differences"].keys(), "inconsistent differences")
    counts = linux["allocationTotals"]
    for key in ("scenarios", "pairs", "warm", "fields", "units"):
        require(counts[key] == proof[key], f"different pair {key}")
    require(comparison["windows"] == proof["allMatch"] == total - len(win)
            and comparison["linux"] == counts["allMatch"] == total - len(lin),
            "inconsistent platform totals")
    cold, warm = counts["allColdMatch"], counts["allWarmMatch"]
    require(all(type(n) is int and 0 <= n <= total for n in (cold, warm))
            and cold + warm - total <= counts["allMatch"] <= min(cold, warm), "invalid Linux phases")
    if detail is not None:
        actual = json.loads(detail)
        require({k: v for k, v in actual.items() if k != "differences"} == counts,
                "different Linux totals")
        check_pair_counts(linux, actual, workloads)
        left, right = proof["differences"], actual["differences"]
        require(lin == right.keys() and changed == {k for k in either if left.get(k) != right.get(k)},
                "different Linux pairs")
        pins = [v for k, v in linux["evidenceSha256"].items() if k.endswith("/linux.json")]
        require(pins == [hashlib.sha256(detail).hexdigest()], "Linux pair digest mismatch")

    groups = defaultdict(set)
    for key in workloads:
        groups[key.split("/")[0]].add(key)
    require(groups.keys() == linux["packages"].keys() == windows["perPackage"].keys(), "package set differs")
    rows = {}
    for name, keys in sorted(groups.items()):
        entry = linux["packages"][name]
        require(entry["groups"] == windows["perPackage"][name]["all"] == len(keys)
                and entry["matched"] == len(keys - lin), f"incorrect counts for {name}")
        rows[name] = (len(keys), len(keys - win), len(keys - lin), len(keys - either),
                      sorted(keys & changed))
    return rows


def render(path, pair_file=None):
    linux = json.loads(path.read_bytes())
    name = linux["windows"]
    require(re.fullmatch(r"xrt-bench-[\w-]+-windows-\d{8}\.json", name), "invalid Windows receipt name")
    windows = json.loads((path.parent / name).read_bytes())
    rows = compare(windows, linux, pair_file.read_bytes() if pair_file else None)
    count, win, lin, both = (sum(row[i] for row in rows.values()) for i in range(4))
    base = "../dev/release-materials/provenance"
    version = name.split('-')[2]
    lines = [
        "# XRT 扩展包在两个平台上的内存分配对照", "",
        f"[Windows 记录]({base}/{name}) · [Linux 记录]({base}/{path.name}) · "
        "[接入进度](xrt-extension-integration.md)", "",
        f"{version} 版的 {len(rows)} 个包共测 {count} 组。Windows 有 {win} 组、Linux 有 {lin} 组与手写 C 一致，"
        f"其中 {both} 组在两个平台都一致。", "",
        f"每组在各自平台交替运行 {linux['pairs']} 对程序，分别记录首次调用和连续 {linux['warm']} 次调用。"
        "每对的 XRT 分配和扩容次数都相同才计为一致。静态和动态链接分开计数。"
        "这些数字不代表调用耗时、其他分配器的成本或整包性能。", "",
        "最后一栏列出两个平台的逐对差异记录不同的场景。"
        "两端通过组数相同，也可能有不同的分配次数或发生在不同轮次。", "",
        "| 包 | 实测 | Windows 一致 | Linux 一致 | 两端都一致 | 两端差异记录不同的场景 |",
        "| --- | ---: | ---: | ---: | ---: | --- |",
    ]
    for package, (n, w, l, b, keys) in rows.items():
        labels = "、".join(f"`{k.split('/', 1)[1]}`" for k in keys) or "—"
        lines.append(f"| [{package}](../lib/bindings/{package}/README.md) | {n} | {w} | {l} | {b} | {labels} |")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("receipt", type=Path, help="Linux paired benchmark receipt")
    parser.add_argument("--linux-pairs", type=Path, help="also check the archived Linux pair data")
    parser.add_argument("--check", type=Path, help="compare against the existing Markdown table")
    args = parser.parse_args()
    try:
        text = render(args.receipt, args.linux_pairs)
        if args.check:
            require(args.check.read_text(encoding="utf8") == text, "stale platform allocation table")
        else:
            print(text, end="")
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as exc:
        parser.exit(1, f"XRT allocation comparison failed: {exc}\n")
