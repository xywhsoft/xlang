"""Derive XSSH binding counts from ABI audits and cross-check local candidate receipts."""

import argparse
import hashlib
import json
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--audit", type=Path, help="print the bindings object for a new receipt")
    parser.add_argument("receipts", type=Path, nargs="*", help="defaults to all local XSSH candidate receipts")
    args = parser.parse_args()
    if args.audit:
        if args.receipts:
            parser.error("use --audit or pass receipts")
        print(json.dumps(binding_summary(json.loads(args.audit.read_bytes())), indent=2))
        return
    corrections = json.loads(CORRECTIONS.read_bytes())["corrections"]
    receipts = args.receipts or sorted(REPORTS.glob("xrt-ssh-*-candidate-*.json"))
    if not args.receipts and not corrections.keys() <= {path.name for path in receipts}:
        parser.error("missing historical XSSH receipts")
    for path in receipts:
        counts = verify(path, corrections)
        note = " (corrected)" if path.name in corrections else ""
        print(f"{path.name}: {counts['functions']} functions, {counts['overloads']} signatures{note}")


if __name__ == "__main__":
    main()
