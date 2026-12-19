"""Derive XSSH binding counts from ABI audits and cross-check local candidate receipts."""

import argparse
import hashlib
import json
import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
REPORTS = ROOT / "dev/release-materials/provenance"
CORRECTIONS = REPORTS / "xrt-ssh-binding-corrections-20261219.json"


def binding_summary(audit):
    mapping = audit["mapping"]
    missing = set(audit["unmapped"])
    exports = set(audit["codec"]["exports"])
    if (len(exports) != audit["counts"]["functions"] or len(exports) != len(audit["codec"]["exports"])
            or len(missing) != len(audit["unmapped"]) or missing.intersection(mapping)
            or missing.union(mapping) != exports):
        raise ValueError("mapped and unmapped XSSH functions must partition the native exports")
    signatures = [row["overloads"] for row in mapping.values()]
    if any(not lines or len(set(lines)) != len(lines) for lines in signatures):
        raise ValueError("missing or duplicate XSSH language declaration")
    return dict(functions=len(mapping), unmapped=len(missing), constants=len(audit["constants"]),
                overloads=sum(map(len, signatures)), records=audit["mappedRecords"])


def read_verified(path, digest):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"changed XSSH evidence: {path}")
    return json.loads(data)


def verify(receipt, corrections, root=ROOT):
    correction = corrections.get(receipt.name)
    if correction:
        data = read_verified(receipt, correction["receiptSha256"])
        claimed = {**data["bindings"], **correction["replace"]}
    else:
        data = json.loads(receipt.read_bytes())
        claimed = data["bindings"]
    files = {name: digest for name, digest in data["evidenceSha256"].items() if name.endswith("/audit/report.json")}
    if len(files) != 3 or not all(any(name.endswith(suffix) for name in files)
                                  for suffix in ("stage/audit/report.json", "native/audit/report.json",
                                                 "source/audit/report.json")):
        raise ValueError(f"expected stage, native and source audits for {receipt.name}")
    if correction and correction["audits"] != files:
        raise ValueError(f"incorrect XSSH correction inputs for {receipt.name}")
    baseline = None
    for name, digest in files.items():
        audit = read_verified(root / data["root"] / name, digest)
        if audit["revision"] != data["revision"] or binding_summary(audit) != claimed:
            raise ValueError(f"XSSH binding summary differs from {name} in {receipt.name}")
        identity = [audit[k] for k in ("mapping", "constants", "inventorySha256", "implementationSha256")]
        if baseline is not None and identity != baseline:
            raise ValueError(f"XSSH audits disagree in {receipt.name}")
        baseline = identity
    return claimed


def check_linux(log, summary):
    """One successful boot must account for every case, report and unload."""
    lines = log.splitlines()
    if (lines.count("RESULT=0") != 1 or any(line.startswith(("FAIL ", "Traceback")) for line in lines)
            or [line for line in lines if line.startswith("RESULT=")] != ["RESULT=0"]):
        raise ValueError("expected one successful XSSH Linux boot")
    cases = {}
    for line in lines:
        if not line.startswith("PASS "):
            continue
        _, mode, name, jit, aot, digest = line.split()
        key = f"{mode}/{name}"
        if key in cases or mode not in ("source", "native") or not re.fullmatch("[0-9a-f]{64}", digest):
            raise ValueError(f"unexpected XSSH Linux case {key}")
        cases[key] = dict(jit=int(jit), standalone=int(aot), reportSha256=digest)
    total = {key: sum(case[key] for case in cases.values()) for key in ("jit", "standalone")}
    if (not cases or cases != summary["cases"] or total != summary["qualified"]
            or [line for line in lines if line.startswith("QUALIFIED ")] != [f"QUALIFIED {len(cases)} {len(cases)}"]
            or "BUILT xssh " + summary["providerManifestSha256"] not in lines
            or "XL " + " ".join(summary["tools"]) not in lines):
        raise ValueError("inconsistent XSSH Linux results")
    shared = summary["shared"]
    reports = shared["reportSha256"]
    expected = ([f"SHARED {reports}"] if isinstance(reports, str)
                else [f"SHARED {case} {digest}" for case, digest in reports.items()])
    if (not expected or sorted(line for line in lines if line.startswith("SHARED ")) != sorted(expected)
            or shared["callsPerVariant"] != 2 or shared["physicalUnloads"] != 2 * len(expected)
            or any(lines.count(f"xssh {mode} called twice and unloaded") != len(expected)
                   for mode in ("static", "dynamic"))):
        raise ValueError("inconsistent XSSH Linux shared reports")


def check_repeats(log, repeats, images):
    names, variants = repeats["cases"], repeats["variants"]
    expected = {(name, variant) for name in names for variant in variants}
    if (not expected or len(expected) != len(names) * len(variants)
            or set(variants) != {"static", "dynamic", "source", "auto"}):
        raise ValueError("unexpected XSSH repeat matrix")
    count = 0
    for line in log.splitlines():
        name, variant, runs, digest = line.split()
        if ((name, variant) not in expected or digest != images.get((name, variant))
                or int(runs) <= 0 or int(runs) != repeats["runsPerVariant"]):
            raise ValueError(f"unexpected XSSH repeat {name}/{variant}")
        expected.remove((name, variant))
        count += int(runs)
    if expected or count != repeats["passed"]:
        raise ValueError("inconsistent XSSH repeat total")


def check_windows(reports, summary):
    images = {}
    for kind in ("source", "native"):
        if (f"all-{kind}/runs/report.json" in reports) != ("full" + kind.title() in summary):
            raise ValueError(f"missing XSSH full {kind} summary or report")
    for mode in ("source", "native", "fullSource", "fullNative"):
        if mode not in summary:
            if mode in ("source", "native"):
                raise ValueError(f"missing XSSH {mode} run counts")
            continue
        if mode.startswith("full"):
            path = "all-" + mode[4:].lower() + "/runs/report.json"
        else:
            path = f"{mode}/report.json"
            if path not in reports:  # The first delivery kept its focused cases in runs/.
                path = f"{mode}/runs/report.json"
        data = json.loads(reports[path])
        cases = data["cases"]
        counts = {key: sum(len(item[key]) for item in cases.values()) for key in ("jit", "standalone")}
        if (not cases or dict(cases=len(cases), **counts) != summary[mode]
                or data["compilerSha256"] != summary["toolchain"]["xl.exe"]):
            raise ValueError(f"inconsistent XSSH {mode} counts or compiler")
        if mode in ("source", "native"):
            for name, case in cases.items():
                for variant, row in case["standalone"].items():
                    images[name, variant] = row["imageSha256"]
    check_repeats(reports["repeat.log"].decode("utf8"), summary["repeats"], images)
    shared = summary["shared"]
    names = shared["cases"]
    if (not names or len(set(names)) != len(names) or shared["callsPerVariant"] != 2
            or shared["physicalUnloads"] != 2 * len(names)):
        raise ValueError("inconsistent XSSH Windows shared totals")
    for name in names:
        path = f"shared/{name}/report.json"
        if len(names) == 1 and path not in reports:
            path = "shared/report.json"
        results = json.loads(reports[path])["variants"]
        if set(results) != {"static", "dynamic"}:
            raise ValueError(f"missing XSSH Windows shared variant for {name}")
        for row in results.values():
            lines = row["output"]
            if (len(lines) != 3 or lines[0] != lines[1]
                    or lines[-1] != "shared consumer and selected providers physically unloaded"):
                raise ValueError(f"missing XSSH Windows unload for {name}")
    if any((f"{prefix}/report.json" in reports) != ("suite" in summary)
           for prefix in ("final-packages", "final-samples")):
        raise ValueError("missing XSSH suite summary or report")
    if "suite" in summary:
        lessons = json.loads(reports["final-packages/report.json"])
        samples = json.loads(reports["final-samples/report.json"])
        if (lessons["total"] != lessons["passed"] or lessons["total"] != summary["suite"]["checkedExamples"]
                or samples["total"] != samples["passed"] or samples["total"] != summary["suite"]["sampleJitAndStandalone"]
                or samples["total"] != len(samples["cases"]) or set(lessons["packages"]) != set(samples["cases"])
                or samples["stagingSha256"] != hashlib.sha256(reports["final-packages/report.json"]).hexdigest()):
            raise ValueError("inconsistent XSSH package suite")


def verify_runs(data, root=ROOT):
    """Hash the original files, including failed trials. Count only the qualifying run."""
    base = (root / data["root"]).resolve()
    base.relative_to(root.resolve())
    records = data["evidenceSha256"]
    stages = [key.removesuffix("stage/audit/report.json") for key in records if key.endswith("/stage/audit/report.json")]
    if len(stages) != 1:
        raise ValueError("expected a single XSSH Windows stage")
    reports, successes = {}, []
    for name, digest in records.items():
        path = (base / name).resolve()
        path.relative_to(base)
        content = path.read_bytes()
        if hashlib.sha256(content).hexdigest() != digest:
            raise ValueError(f"changed XSSH evidence: {path}")
        if name.endswith("/linux/vm.log"):
            log = content.decode("utf8", errors="replace")
            if "RESULT=0" in log.splitlines():
                successes.append(log)
        if name.startswith(stages[0]) and name.endswith(("/report.json", "/repeat.log")):
            reports[name[len(stages[0]):]] = content
    if len(successes) != 1:
        raise ValueError("expected exactly one qualifying XSSH Linux run")
    check_linux(successes[0], data["linux"])
    check_windows(reports, data["windows"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runs", action="store_true", help="verify original local evidence and replay run counts")
    parser.add_argument("--audit", type=Path, help="print the bindings object for a new receipt")
    parser.add_argument("receipts", type=Path, nargs="*", help="defaults to all local XSSH candidate receipts")
    args = parser.parse_args()
    if args.audit:
        if args.receipts or args.runs:
            parser.error("use --audit alone or pass receipts")
        print(json.dumps(binding_summary(json.loads(args.audit.read_bytes())), indent=2))
        return
    corrections = json.loads(CORRECTIONS.read_bytes())["corrections"]
    receipts = args.receipts or sorted(REPORTS.glob("xrt-ssh-*-candidate-*.json"))
    if not args.receipts and not corrections.keys() <= {path.name for path in receipts}:
        parser.error("missing historical XSSH receipts")
    for path in receipts:
        counts = verify(path, corrections)
        if args.runs:
            verify_runs(json.loads(path.read_bytes()))
        note = " (corrected)" if path.name in corrections else ""
        if args.runs:
            note += " (runs verified)"
        print(f"{path.name}: {counts['functions']} functions, {counts['overloads']} signatures{note}")


if __name__ == "__main__":
    main()
