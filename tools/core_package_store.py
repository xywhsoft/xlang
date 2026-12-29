"""Retain verified core packages separately from disposable build and test directories."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from check_core_progress import check_contents, check_zip, current_report, inventory, reports, require, retained_zip, verify
from check_ml_extlibs import ROOT, SOURCES as ML_SOURCES, archive_package, compiler_identity, sha, tree

PROGRESS = ROOT / "docs/extlib-core-progress.md"


def retain(name, data, archive, store):
    """Publish only a complete, byte-matched ZIP. Existing entries must already match."""
    target = retained_zip(store, data)
    native = bool(data.get("native") or data.get("nativeSha256"))
    if not target.exists():
        require(sha(archive) == data["archiveSha256"], f"{name}: unexpected archive bytes")
        check_contents(name, data, native, archive)
        with tempfile.TemporaryDirectory(dir=store, prefix=".publish-") as scratch:
            staged = Path(scratch) / target.name
            shutil.copyfile(archive, staged)
            require(sha(staged) == data["archiveSha256"], f"{name}: copy differs")
            try:
                os.link(staged, target)
            except FileExistsError:
                pass
    require(target.is_file() and sha(target) == data["archiveSha256"], f"{name}: stored ZIP differs")
    return target


def collect(store, preview):
    """Import existing packages. For missing ZIPs require a byte-identical deterministic reconstruction."""
    verify()
    text = PROGRESS.read_text(encoding="utf-8-sig")
    index = reports(ROOT, text)
    rebuilt = []
    for name in inventory(text)[0]:
        _, _, data = current_report(ROOT, name, index[name])
        target = retained_zip(store, data)
        if target.exists():
            retain(name, data, target, store)
            continue
        original = Path(data["archive"])
        if original.is_file():
            retain(name, data, original, store)
            continue
        require(preview is not None, f"{name}: missing {original}, provide a verified --preview")
        package = preview / "extlibs" / name
        record = json.loads((preview / "verification.json").read_text(encoding="utf-8"))
        require(record["packages"][name]["archiveSha256"] == data["archiveSha256"],
                f"{name}: preview is for another version")
        with tempfile.TemporaryDirectory(dir=store, prefix=".repack-") as scratch:
            folder = Path(scratch)
            copy = shutil.copytree(package, folder / "extlibs" / name)
            archive, _ = archive_package(copy, folder)
            retain(name, data, archive, store)
        rebuilt.append(name)
    counts, cases, pending = verify(store=store)
    require(not pending, f"Missing packages: {pending}")
    print(f"Verified {counts[0]} packages, {cases} recorded tests. Repacked from preview: {rebuilt}")


def seed_sdk(work, name, sdk):
    """Only copy the selected installed SDK. Never share a writable build tree."""
    require(sdk.is_dir() and sdk.parent.name == name + "-cache", "Expected a matching package SDK cache")
    require(len(sdk.name) == 24 and all(c in "0123456789abcdef" for c in sdk.name), "Invalid SDK cache key")
    manifest = sdk / "checksums.json"
    expected = json.loads(manifest.read_text(encoding="utf-8"))
    require(expected and isinstance(expected, dict), "Missing SDK checksums")
    for file in sdk.rglob("*"):
        require(not file.is_symlink() and file.resolve().is_relative_to(sdk), "Unexpected SDK link")
    target = work / sdk.parent.name / sdk.name
    shutil.copytree(sdk, target)
    actual = tree(target)
    actual.pop("checksums.json", None)
    require(actual == expected, "Cached SDK contents differ from checksums")


def checker(name):
    """Select the same per-package or shared checker used by the standalone CLI."""
    if name in ML_SOURCES:
        return ROOT / "tools/check_ml_extlibs.py", [name]
    if name in ("zeromq", "nanomsg"):
        return ROOT / "tools/check_message_extlibs.py", [name]
    return ROOT / "tools" / ("check_" + name.replace(".", "_") + "_extlib.py"), []


def seed_inputs(work, inputs, root):
    """Copy only requested downloads. Preserve subdirectories relative to a supplied cache root."""
    if root is not None:
        root = root.resolve()
        require(root.is_dir(), "Expected an input directory")
    for source in inputs:
        if root is None:
            relative = Path(source.name)
        else:
            source = (root / source).resolve()
            require(source.is_relative_to(root), "Input is outside the selected cache")
            relative = source.relative_to(root)
        require(source.is_file(), f"Missing cached file: {source}")
        dest = work / "downloads" / relative
        dest.parent.mkdir(exist_ok=True, parents=True)
        require(not dest.exists(), f"Duplicate input: {relative}")
        shutil.copyfile(source, dest)


def model_options(store, name, transformer):
    require(not transformer or name == "embeddings", "--transformer is only for embeddings")
    if not transformer and name != "clip":
        return []
    from check_clip_extlib import TOKEN_REPORT
    report = json.loads(TOKEN_REPORT.read_text(encoding="utf-8-sig"))
    archive = retained_zip(store, report)
    if not archive.exists():
        archive = Path(report["archive"])
    require(archive.is_file() and sha(archive) == report["archiveSha256"], "Missing or changed tokenizers ZIP")
    return (["--transformer"] if transformer else []) + ["--tokenizers", archive]


def harfbuzz_options(store):
    """Select the source-matched package and keep its historical receipt intact."""
    index = reports(ROOT, PROGRESS.read_text(encoding="utf-8-sig"))
    link, report, data = current_report(ROOT, "harfbuzz", index["harfbuzz"])
    require(report.get("name") == "harfbuzz" and report.get("installed") is False,
            "Need a standalone HarfBuzz candidate receipt")
    archive = retained_zip(store, data)
    require(archive.is_file() and sha(archive) == data["archiveSha256"], "Missing or changed HarfBuzz ZIP")
    return ["--harfbuzz-report", ROOT / "dev/release-materials/provenance" / link, "--harfbuzz-archive", archive]


def run_check(store, name, inputs, fetch=False, sdk=None, input_root=None, transformer=False,
              linux_server=None, harfbuzz=False):
    """Run a single-package Windows checker with isolated scratch space, retaining only ZIP and receipt."""
    names, _ = inventory(PROGRESS.read_text(encoding="utf-8-sig"))
    require(name in names, "Expected a package from the core inventory")
    require(linux_server is None or name in ("etcd", "minio"), "--linux-server needs etcd or minio")
    require(not harfbuzz or name == "icu", "--harfbuzz is only for icu")
    tool, selection = checker(name)
    require(tool.is_file(), f"No checker for {name}")
    tool_hash = sha(tool)
    with tempfile.TemporaryDirectory(dir=store, prefix=f".check-{name}-") as scratch:
        work = Path(scratch).resolve()
        if sdk is not None:
            seed_sdk(work, name, sdk.resolve())
        seed_inputs(work, inputs, input_root)
        tmp = work / "temp"
        tmp.mkdir()
        env = dict(os.environ, TMP=str(tmp), TEMP=str(tmp), TMPDIR=str(tmp))
        cmd = [sys.executable, "-B", "-u", tool, *selection, "--work", work, "--verify-rebuild"]
        cmd.extend(model_options(store, name, transformer))
        if harfbuzz:
            cmd.extend(harfbuzz_options(store))
        if linux_server is not None:
            cmd.extend(["--linux-server", linux_server.resolve()])
        if fetch:
            cmd.append("--fetch")
        subprocess.run(cmd, env=env, cwd=ROOT, check=True)
        receipt, = work.glob("*/verification.json")
        data = json.loads(receipt.read_text(encoding="utf-8-sig"))
        require(data["name"] == name and data["platform"] == "win_x64" and data["installed"] is False,
                f"Unexpected package from {tool}")
        require(data["sources"] == tree(ROOT / "lib/bindings" / name) and data["compiler"] == compiler_identity(),
                "Inputs changed during verification")
        # Some combined ML checker reports only list separate builder scripts.
        if name in ML_SOURCES:
            data.setdefault("builders", {}).setdefault(tool.name, tool_hash)
        require(sha(tool) == tool_hash, "Checker changed during verification")
        require(all(sha(ROOT / "tools" / path) == digest for path, digest in data["builders"].items()),
                "Verification tool changed")
        require(data["tests"] and {"check", "JIT", "AOT"} <= set(data["checks"]), "Missing execution evidence")
        if transformer:
            require(data["reference"].get("transformer"), "Missing transformer comparison")
        if harfbuzz:
            require(data["reference"].get("harfbuzzArchiveSha256"), "Missing HarfBuzz comparison")
        repeat = data["rebuild"]
        require(repeat["archiveSha256"] == data["archiveSha256"], "Rebuild digest mismatch")
        for p in (data["archive"], repeat["archive"]):
            require(Path(p).resolve().is_relative_to(work), "Checker returned a non-local ZIP")
        check_zip(name, data, bool(data.get("native") or data.get("nativeSha256")))
        target = retain(name, data, Path(data["archive"]), store)
        data["retainedArchive"] = target.as_posix()
        data["checks"].append("two ZIPs verified before temporary directory cleanup")
        record = store / f"{name}-{work.name.rsplit('-', 1)[-1]}.json"
        with record.open("x", encoding="utf-8", newline="\n") as f:
            json.dump(data, f, ensure_ascii=False, indent=2)
            f.write("\n")
    require(not work.exists(), "Temporary directory remains")
    print(record, flush=True)
    return record


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--store", type=Path, required=True)
    task = parser.add_mutually_exclusive_group(required=True)
    task.add_argument("--collect", action="store_true", help="Collect matching ZIPs from existing build records")
    task.add_argument("--check", metavar="NAME", help="Run an individual Windows package check")
    parser.add_argument("--preview", type=Path, help="Existing preview root to reconstruct missing ZIPs")
    parser.add_argument("--input", action="append", type=Path, default=[], help="Cached file for the checker's downloads/")
    parser.add_argument("--input-root", type=Path, help="Copy selected --input files relative to this downloads directory")
    parser.add_argument("--harfbuzz", action="store_true", help="Run ICU layout tests with the stored HarfBuzz package")
    parser.add_argument("--transformer", action="store_true", help="Include embeddings MiniLM verification")
    parser.add_argument("--linux-server", type=Path, help="Use the isolated QEMU server for etcd or minio")
    parser.add_argument("--sdk", type=Path, help="Trusted installed package-cache/<key> containing checksums.json")
    parser.add_argument("--fetch", action="store_true")
    args = parser.parse_args()
    if args.harfbuzz and args.check != "icu":
        parser.error("--harfbuzz needs --check icu")
    if args.collect and args.linux_server is not None:
        parser.error("--linux-server needs --check")
    store = args.store.resolve()
    if store.is_relative_to(ROOT):
        parser.error("Choose a package store outside the repository")
    store.mkdir(exist_ok=True, parents=True)
    if args.collect:
        collect(store, args.preview)
    else:
        run_check(store, args.check, args.input, args.fetch, args.sdk, args.input_root, args.transformer,
                  args.linux_server, args.harfbuzz)


if __name__ == "__main__":
    main()
