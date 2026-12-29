"""Audit Windows x64 candidate evidence linked from docs/extlib-core-progress.md."""
import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import re
import zipfile

from check_core_extlibs import require_typed_catches
from check_ml_extlibs import ROOT, sha, tree


def require(condition, message):
    if not condition:
        raise ValueError(message)


def inventory(text):
    table = text.split("## 范围", 1)[1].split("## 进度与验收", 1)[0]
    names = [name for row in table.splitlines() if row.startswith("|")
             for name in re.findall(r"`([a-z0-9.]+)`", row.split("|")[2])]
    require(names and len(set(names)) == len(names), "Missing or duplicate package in scope")
    counts = re.findall(r"已有 (\d+) 个 Windows x64 候选，其中 (\d+) 个为纯源码包，(\d+) 个携带上游原生库。"
                        r"(?:另 (\d+) 个待|清单已全部覆盖。)", text)
    require(len(counts) == 1, "Expected one Windows x64 progress line")
    return names, tuple(int(x or 0) for x in counts[0])


def reports(root, text):
    records = defaultdict(list)
    links = re.findall(r"\]\(\.\./dev/release-materials/provenance/([\w.-]+\.json)\)", text)
    for name in sorted(set(links)):
        path = root / "dev/release-materials/provenance" / name
        report = json.loads(path.read_text(encoding="utf-8-sig"))
        if report.get("platform") != "win_x64":
            continue
        items = report["packages"] if "packages" in report else {report["name"]: report}
        for package, data in items.items():
            # Supplementary build-only reports have no source snapshot or test list.
            if "sources" in data:
                records[package].append((name, report, data))
    return records


def companion_digest(name, report):
    """Return the archive a test imported. A missing optional test has no companion."""
    ref = report.get("reference", {})
    if name == "clip":
        dependency = report.get("dependency", {})
        digest = dependency.get("archiveSha256") if dependency.get("name") == "tokenizers" else None
        return "tokenizers", digest
    if name in ("embeddings", "icu"):
        tests = {Path(item["source"]).name for item in report.get("tests", [])}
        if name == "embeddings" and ("transformer" in ref or "transformer.xl" in tests):
            return "tokenizers", ref.get("transformer", {}).get("tokenizersArchiveSha256")
        if name == "icu" and ("harfbuzzArchiveSha256" in ref or "layout.xl" in tests):
            return "harfbuzz", ref.get("harfbuzzArchiveSha256")
    return None


def current_report(root, name, index):
    """Select a unique receipt matching package, local sources and companion ZIPs."""
    bindings = root / "lib/bindings"
    sources = tree(bindings / name)
    matches = [item for item in index.get(name, ()) if item[2]["sources"] == sources]
    if name == "embeddings":
        # A vector store update changes integration inputs without changing the encoder ZIP.
        vectors = tree(bindings / "vectordb")
        matches = [item for item in matches if vectors and
                   item[1].get("reference", {}).get("vectordbSources") == vectors]

    eligible = []
    for item in matches:
        other = companion_digest(name, item[1])
        if other:
            # Only the two leaf packages above can be selected as companions.
            package, expected = other
            _, _, dep = current_report(root, package, index)
            if not expected or expected != dep["archiveSha256"]:
                continue
        eligible.append(item)
    require(sources and len(eligible) == 1, f"{name}: expected one report matching current sources and test dependencies")
    return eligible[0]


def check_zip(name, data, native):
    archive, repeat = Path(data["archive"]), data["rebuild"]
    second = Path(repeat if isinstance(repeat, str) else repeat["archive"])
    require(archive.resolve() != second.resolve(), f"{name}: the same archive was recorded twice")
    for path in (archive, second):
        require(sha(path) == data["archiveSha256"], f"{name}: bad archive hash for {path}")

    check_contents(name, data, native, archive)


def retained_zip(store, data):
    digest = data["archiveSha256"]
    require(re.fullmatch("[a-f0-9]{64}", digest), "Invalid retained package digest")
    return store / (digest + ".zip")


def check_contents(name, data, native, archive):
    prefix = f"extlibs/{name}/"
    with zipfile.ZipFile(archive) as z:
        files = set(z.namelist())
        require(len(files) == len(z.namelist()), f"{name}: duplicate archive member")
        manifest = json.loads(z.read(prefix + "xlang.package.json"))
        require(manifest["name"] == name, f"{name}: wrong manifest name")
        for relative, digest in data["sources"].items():
            if not native or (relative.endswith(".xl") and relative.startswith(
                    ("src/", "examples/", "test/", "integration/"))):
                require(hashlib.sha256(z.read(prefix + relative)).hexdigest() == digest,
                        f"{name}: stale packaged source {relative}")
        lib = manifest.get("native", {})
        binary = lib.get("loadName")
        require(bool(binary) == native, f"{name}: inconsistent native dependency")
        if binary:
            entry = data.get("native", {})
            expected = data.get("nativeSha256") or entry.get(binary) or entry.get("sha256")
            actual = hashlib.sha256(z.read(prefix + "native/" + binary)).hexdigest()
            require(actual == expected == lib.get("sha256"), f"{name}: native library hash differs")


def package_tests(name, report):
    """Avoid counting superseded siblings when a package leaves a joint retest."""
    packages = report.get("packages", {})
    if len(packages) <= 1:
        return report["tests"]
    # Generated cases in the original three-package report had no path prefix.
    generated = {"reference.xl": "vectordb", "sqlite_joins.xl": "dataframe"}
    tests = []
    for item in report["tests"]:
        path = item["source"]
        owner = generated.get(path)
        if not owner:
            owner = next((package for package in packages if (
                path.startswith((package + "/", "examples/learn/extlibs/" + package + "/"))
                or path == "test/cases/extlib_" + package.replace(".", "_") + ".xl"
            )), None)
        require(owner in packages, f"Unknown owner of joint test {path}")
        if owner == name:
            tests.append(item)
    return tests


def verify(root=ROOT, archives=False, store=None):
    text = (root / "docs/extlib-core-progress.md").read_text(encoding="utf-8-sig")
    names, recorded = inventory(text)
    indexed = reports(root, text)
    require(set(indexed) <= set(names), f"Unlisted packages: {sorted(set(indexed) - set(names))}")
    native_count = 0
    checked = {}
    for name in indexed:
        folder = root / "lib/bindings" / name
        link, report, data = current_report(root, name, indexed)
        require(report["installed"] is False, f"{name}: expected an uninstalled candidate")
        require({"check", "JIT", "AOT"} <= set(report["checks"]), f"{name}: missing execution mode")
        tests = package_tests(name, report)
        tested = {(Path(t["source"]).name, t["sha256"]) for t in tests}
        case = root / "test/cases" / ("extlib_" + name.replace(".", "_") + ".xl")
        require((case.name, sha(case)) in tested, f"{name}: legacy test has changed or is unverified")
        sections = {"test", "examples"}
        if companion_digest(name, report):
            sections.add("integration")
        for path in folder.rglob("*.xl"):
            require_typed_catches(path)
            if path.relative_to(folder).parts[0] in sections:
                require((path.name, sha(path)) in tested, f"{name}: unverified {path.name}")

        digest = data["archiveSha256"]
        require(re.fullmatch("[a-f0-9]{64}", digest), f"{name}: invalid archive hash")
        repeat = data["rebuild"]
        if isinstance(repeat, dict):
            require(repeat["archiveSha256"] == digest, f"{name}: repeat hash differs")
        native = bool(data.get("native") or data.get("nativeSha256"))
        if archives:
            check_zip(name, data, native)
        if store is not None:
            archive = retained_zip(store, data)
            require(archive.is_file() and sha(archive) == digest, f"{name}: missing or changed package in {store}")
            check_contents(name, data, native, archive)
        native_count += int(native)
        checked[name] = len(tests)

    actual = len(indexed), len(indexed) - native_count, native_count, len(names) - len(indexed)
    require(recorded == actual, f"Progress mismatch: recorded {recorded}, verified {actual}")
    return actual, sum(checked.values()), [name for name in names if name not in indexed]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archives", action="store_true", help="Also check original and rebuilt local ZIP files")
    parser.add_argument("--store", type=Path, help="Verify one retained ZIP per package against the recorded digest")
    args = parser.parse_args()
    counts, cases, pending = verify(archives=args.archives, store=args.store)
    count, pure, native, todo = counts
    print(f"Verified {count} Windows x64 candidates ({pure} source, {native} native), {cases} test entries")
    if args.archives:
        print(f"Compared {count} pairs of archives with the reported source and library hashes")
    if args.store:
        print(f"Verified {count} retained packages against their recorded hashes and contents")
    print(f"Pending ({todo}): {', '.join(pending)}" if pending else "All listed packages have candidate reports")


if __name__ == "__main__":
    main()
