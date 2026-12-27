"""Rebuild the source package in a fresh platform directory, keeping the input intact."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess


HERE = Path(__file__).resolve().parent


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path, help="Original extlibs/rapidocr directory")
    parser.add_argument("output", type=Path, help="New, non-existent platform directory")
    args = parser.parse_args()
    source = args.original.resolve(strict=True)
    out = args.output.resolve()
    if out.is_relative_to(source) or out.exists():
        parser.error("output must be new and outside the original package")
    if json.loads((source / "xlang.package.json").read_bytes())["name"] != "rapidocr":
        parser.error("expected the RapidOCR package")
    manifest = json.loads((HERE / "sources.json").read_bytes())
    patch = HERE / "package.patch"
    if digest(patch) != manifest["patch"]:
        parser.error("package.patch does not match sources.json")
    for name, hashes in manifest["files"].items():
        original = source / name
        if hashes.get("before") is None:
            if original.exists() or digest(HERE / "files" / name) != hashes["after"]:
                parser.error(f"unexpected source or existing file {name}")
        elif digest(original) != hashes["before"]:
            parser.error(f"original input differs for {name}")
    out.mkdir(parents=True, exist_ok=False)
    package = out / "extlibs" / "rapidocr"
    shutil.copytree(source, package)
    env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(out.parent))
    for opt in (["--check"], []):
        subprocess.run(["git", "-c", "core.autocrlf=false", "apply", *opt, patch],
                       cwd=out, env=env, check=True)
    for name, hashes in manifest["files"].items():
        target = package / name
        if "before" not in hashes:
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(HERE / "files" / name, target)
        if digest(target) != hashes["after"]:
            raise ValueError(f"staged file differs for {name}")
    print(f"Verified {len(manifest['files'])} RapidOCR files in {package}")


if __name__ == "__main__":
    main()
