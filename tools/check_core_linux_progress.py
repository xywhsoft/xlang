"""Audit source and test coverage of the Linux x64 AOT receipts, without rebuilding executables."""
import argparse
from collections import defaultdict
import hashlib
import json
import re
import tempfile
from pathlib import Path

from check_core_linux_aot import cases, stage
from check_gpio_extlib import linux_cases as gpio_cases
from check_core_progress import inventory, require
from check_ml_extlibs import ROOT, XL, sha, tree


def digest(value):
    return hashlib.sha256(value).hexdigest()


def sdk_snapshots(packages, sdk):
    """Follow declared SDK dependencies, including dependencies of the ZIP implementation."""
    sdk = sdk.resolve()
    found = {}
    pending = list(packages.iterdir())
    while pending:
        package = pending.pop()
        manifest = json.loads((package / "xlang.package.json").read_text(encoding="utf-8-sig"))
        for dep in manifest.get("dependencies", []):
            name = dep["name"]
            if (packages / name).is_dir() or name in found:
                continue
            folder = (sdk / name).resolve()
            require(folder.parent == sdk and folder.is_dir(), f"Missing SDK source package {name}")
            found[name] = digest(json.dumps(tree(folder), sort_keys=True).encode())
            pending.append(folder)
    return found


def inputs(name, work):
    package, snapshots = stage(work, name)
    tests = {}
    select_cases = gpio_cases if name == "gpio" else cases
    for source, output, _ in select_cases(package, work):
        base = work if source.is_relative_to(work) else ROOT
        key = source.relative_to(base).as_posix()
        require(key not in tests, f"{name}: duplicate fixture {key}")
        tests[key] = sha(source), digest(output.encode())
    return snapshots.pop(name), snapshots, sdk_snapshots(package.parent, XL.parent / "extlibs"), tests


def matches(report, current):
    sources, deps, sdk, tests = current
    if report["sources"] != sources or report["dependencies"] != deps:
        return False
    # Older reports list each SDK source. Newer ZIP reports store a digest of that same tree.
    runtime = {k: digest(json.dumps(v, sort_keys=True).encode())
               for k, v in report.get("runtimeDependencies", {}).items()}
    compact = report.get("runtimeDependencySha256", {})
    if runtime.keys() & compact.keys() or {**runtime, **compact} != sdk:
        return False
    modes = {"check", "AOT", "Linux ELF x86-64", "guest exit status and byte-exact output"}
    if report["installed"] is not False or not modes.issubset(report["checks"]):
        return False
    if not re.fullmatch("[0-9a-f]{64}", report["serialSha256"]):
        return False
    recorded = {}
    for item in report["tests"]:
        source = item["source"]
        if source in recorded or not re.fullmatch("[0-9a-f]{64}", item["elfSha256"]):
            return False
        recorded[source] = item["sha256"], item["stdoutSha256"]
    return bool(tests) and recorded == tests


def linux_evidence(report):
    """Accept a standalone Linux receipt or the linked guest run of the GPIO builder."""
    if report.get("platform") == "linux_x64" and "serialSha256" in report:
        return report
    if report.get("name") != "gpio" or "linuxGuest" not in report:
        return None
    guest = report["linuxGuest"]
    reference = report["reference"]
    require(report["platform"] == guest["host"] == "win_x64" and guest["platform"] == "linux_x64"
            and guest["name"] == report["name"] and guest["sources"] == report["sources"]
            and guest["serialSha256"] == reference["serialSha256"] and reference["chip"] == "gpio-sim"
            and reference["lines"] == 64 and "GPIO-GROUPS-OK" in reference["observed"],
            "GPIO guest receipt does not match the package or gpio-sim session")
    return guest


def audit():
    text = (ROOT / "docs/extlib-core-progress.md").read_text(encoding="utf-8-sig")
    names, _ = inventory(text)
    linked = defaultdict(list)
    for filename in sorted(set(re.findall(r"\]\(\.\./dev/release-materials/provenance/([\w.-]+\.json)\)", text))):
        path = ROOT / "dev/release-materials/provenance" / filename
        report = json.loads(path.read_text(encoding="utf-8-sig"))
        report = linux_evidence(report)
        if report is not None:
            name = report["name"]
            require(name in names, f"Unlisted package {name}")
            linked[name].append((filename, report))

    checked, stale = {}, []
    for name, history in sorted(linked.items()):
        with tempfile.TemporaryDirectory(prefix="xl-linux-evidence-") as tmp:
            current = inputs(name, Path(tmp).resolve())
        files = [key for key, report in history if matches(report, current)]
        if files:
            checked[name] = {"entries": len(current[-1]), "reports": files}
        else:
            stale.append(name)
    return {"matched": checked, "entries": sum(r["entries"] for r in checked.values()),
            "stale": stale, "unreported": sorted(set(names) - set(linked))}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true", help="Show matched filenames and all unreported packages")
    args = parser.parse_args()
    result = audit()
    if args.json:
        print(json.dumps(result, indent=2))
    else:
        for name, record in result["matched"].items():
            print(name, record["entries"])
        print(f"Matched {len(result['matched'])} Linux x64 AOT packages, {result['entries']} test entries")
        print(f"No guest receipt for {len(result['unreported'])} packages")
        if result["stale"]:
            print("No matching receipt for", ", ".join(result["stale"]))
    return int(bool(result["stale"]))


if __name__ == "__main__":
    raise SystemExit(main())
