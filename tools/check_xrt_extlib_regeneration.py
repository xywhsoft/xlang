"""Compare the 50 checked-in extension headers with a clean regeneration from the same XRT revision."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tarfile

from inventory_xrt_extlibs import BASELINE, inventory, render
from snapshot_xrt_extlibs import collect, read_blobs


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def compare_declarations(before, after):
    result = {}
    for kind in before:
        left = before[kind]
        right = after[kind]

        def contracts(rows):
            # An insertion shifts line numbers without affecting signatures.
            return [{k: v for k, v in row.items() if k != "line"} for row in rows]

        changes = {"added": sorted(right.keys() - left.keys()), "removed": sorted(left.keys() - right.keys()),
                   "changed": sorted(k for k in left.keys() & right.keys() if contracts(left[k]) != contracts(right[k]))}
        if any(changes.values()):
            result[kind] = changes
    return result


def compare_baseline(xrt, baseline, snapshot, declarations):
    """Compare two committed snapshots independently of generator drift."""
    old, new = baseline["products"], snapshot["products"]
    if old.keys() != new.keys():
        raise ValueError(f"review extension set changes: {sorted(old.keys() ^ new.keys())}")
    changed = {}
    for name, current in new.items():
        previous = old[name]
        keys = sorted(k for k in previous.keys() | current.keys() if previous.get(k) != current.get(k))
        if not keys:
            continue
        row = {"changedInputs": keys}
        if "declarationHeader" in keys:
            header = previous["declarationHeader"]
            path = header["path"]
            before = read_blobs(xrt, baseline["revision"], [path])[path]
            if hashlib.sha256(before).hexdigest() != header["sha256"]:
                raise ValueError(f"stale declaration hash for {name} at {baseline['revision']}")
            row["declarations"] = compare_declarations(inventory(before.decode("utf8")),
                                                       inventory(declarations[name]))
        changed[name] = row
    return {"products": changed, "coreManifestChanged": baseline["coreManifest"] != snapshot["coreManifest"],
            "rootLicenseChanged": baseline["rootLicense"] != snapshot["rootLicense"]}


def check(xrt, ref, out):
    out.mkdir(parents=True)
    source = out / "source"
    archive = out / "source.tar"
    snapshot = collect(xrt, ref)
    revision = snapshot["revision"]
    baseline_bytes = BASELINE.read_bytes()
    baseline = json.loads(baseline_bytes)
    subprocess.run(["git", "-c", "core.autocrlf=false", "-c", "core.eol=lf", "archive", "--format=tar",
                    "--output=" + str(archive), revision], cwd=xrt, check=True)
    with tarfile.open(archive) as tar:
        tar.extractall(source, filter="data")
    inputs = {}
    for name, product in snapshot["products"].items():
        for key in ("implementationHeader", "declarationHeader"):
            item = product[key]
            if sha(source / item["path"]) != item["sha256"]:
                raise ValueError(f"archive header differs from its Git blob: {item['path']}")
        inputs[name] = (source / product["declarationHeader"]["path"]).read_text(encoding="utf8")

    changes = compare_baseline(xrt, baseline, snapshot, inputs)
    cmd = [sys.executable, "tools/amalgamate.py", "--all"]
    with (out / "generate.log").open("wb") as log:
        for extra in ([], ["--check"]):
            subprocess.run(cmd + extra, cwd=source, check=True, timeout=600, env=dict(os.environ, PYTHONUTF8="1"),
                           stdout=log, stderr=subprocess.STDOUT)
    differences = {}
    regenerated = {}
    for name, product in snapshot["products"].items():
        details = {}
        for key in ("implementationHeader", "declarationHeader"):
            item = product[key]
            path = source / item["path"]
            digest = sha(path)
            details[key] = digest
            if item["sha256"] == digest:
                continue
            delta = {"originalSha256": item["sha256"], "regeneratedSha256": digest}
            if key == "declarationHeader":
                current = inventory(path.read_text(encoding="utf8"))
                delta["names"] = compare_declarations(inventory(inputs[name]), current)
                payload = render(dict(product=name, revision=revision,
                                      header={"path": item["path"], "sha256": digest}, **current))
                generated = out / (name + "-regenerated.json")
                generated.write_bytes(payload)
                delta["regeneratedInventorySha256"] = sha(generated)
            differences[item["path"]] = delta
        regenerated[name] = details
    locked = out / "committed.json"
    locked.write_bytes(render(snapshot))
    result = {"format": "xrt-extension-header-regeneration-3", "revision": revision,
              "sourceBaseline": baseline["revision"], "sourceBaselineSha256": hashlib.sha256(baseline_bytes).hexdigest(),
              "baselineChanges": changes,
              "changedProductTrees": sorted(k for k, p in snapshot["products"].items()
                                            if baseline["products"][k]["tree"] != p["tree"]),
              "recipeSha256": sha(Path(__file__)), "evidenceRoot": out.as_posix(),
              "archiveSha256": sha(archive), "amalgamateSha256": sha(source / "tools/amalgamate.py"),
              "logSha256": sha(out / "generate.log"), "snapshotSha256": sha(locked),
              "inputHeaderCount": 2 * len(inputs), "differences": differences, "regenerated": regenerated}
    (out / "report.json").write_bytes(render(result))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xrt", type=Path, required=True)
    parser.add_argument("--ref", default="HEAD")
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        report = check(args.xrt.resolve(), args.ref, args.out.resolve())
    except (ValueError, KeyError, OSError, subprocess.SubprocessError, tarfile.TarError) as error:
        parser.exit(1, f"header regeneration failed: {error}\n")
    print(report["revision"], report["inputHeaderCount"], "headers checked")
    if report["differences"]:
        parser.exit(2, "regenerated headers differ: " + ", ".join(report["differences"]) + "\n")


if __name__ == "__main__":
    main()
