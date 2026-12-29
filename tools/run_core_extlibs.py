"""Run one xlang script with selected Windows candidates, then discard the temporary packages."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from check_core_progress import check_contents, inventory, reports, require, retained_zip
from check_ml_extlibs import ROOT, WINDOWS, XL, tree
from stage_core_extlibs import MANIFEST, check_sources, resolve_dependencies, unpack


def prepare(work, store, requested):
    """Select only verified ZIPs whose sources still match the checkout."""
    text = (ROOT / "docs/extlib-core-progress.md").read_text(encoding="utf-8-sig")
    scope = set(inventory(text)[0])
    unknown = requested - scope
    require(requested and not unknown, f"Unknown core package(s): {sorted(unknown)}")
    index = reports(ROOT, text)
    pending = sorted(requested)
    specs = {}
    while pending:
        name = pending.pop()
        if name in specs:
            continue
        sources = tree(ROOT / "lib/bindings" / name)
        current = [(r, d) for _, r, d in index[name] if d["sources"] == sources]
        require(sources and len(current) == 1, f"{name}: expected one report matching current sources")
        report, data = current[0]
        require(report["installed"] is False and {"check", "JIT", "AOT"} <= set(report["checks"]),
                f"{name}: missing candidate verification")
        archive = retained_zip(store, data)
        folder = unpack(archive, data["archiveSha256"], name, work)
        check_contents(name, data, bool(data.get("native") or data.get("nativeSha256")), archive)
        spec = json.loads((folder / MANIFEST).read_text(encoding="utf-8-sig"))
        require(spec["name"] == name, f"{name}: wrong package manifest")
        specs[name] = spec
        pending.extend(d["name"] for d in spec.get("dependencies", []) if d["name"] in scope)
    dependencies = resolve_dependencies(work / "extlibs", specs, XL.parent / "extlibs")
    return specs, dependencies


def run_script(store, requested, script, arguments):
    store, script = store.resolve(), script.resolve()
    require(store.is_dir() and not store.is_relative_to(ROOT), "Use a package store outside the checkout")
    require(script.is_file() and script.suffix.lower() == ".xl", "Expected an existing .xl script")
    cwd = Path.cwd()
    with tempfile.TemporaryDirectory(dir=store, prefix=".try-") as scratch:
        work = Path(scratch).resolve()
        require(work.parent == store, "Unexpected temporary directory")
        specs, dependencies = prepare(work, store, requested)
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(work / "extlibs"), TEMP=scratch, TMP=scratch, TMPDIR=scratch)
        check_sources(script, work, env, requested, specs, dependencies, cwd=cwd)
        cmd = [XL, "run", script]
        if arguments:
            cmd.extend(["--", *arguments])
        return subprocess.run(cmd, cwd=cwd, env=env).returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--store", type=Path, required=True, help="Directory of verified package ZIPs")
    parser.add_argument("--packages", required=True, help="Comma-separated candidate imports")
    parser.add_argument("script", type=Path)
    parser.add_argument("arguments", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if not WINDOWS:
        parser.error("Windows x64 candidate packages require Windows")
    try:
        return run_script(args.store, {name.strip() for name in args.packages.split(",")},
                          args.script, args.arguments)
    except (OSError, RuntimeError, ValueError, subprocess.TimeoutExpired) as error:
        print(error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
