"""Record the XRT product inputs for an xlang extension migration baseline."""

import argparse
import hashlib
import io
import json
from pathlib import Path
import subprocess


DEFAULT_OUT = Path(__file__).resolve().parents[1] / "dev/extlibs/xrt-integration/upstream.json"
MANIFEST = "config/modules.json"


def git(repository, *args):
    return subprocess.check_output(["git", "-C", str(repository), *args])


def read_blobs(repository, revision, paths):
    requests = "".join(f"{revision}:{path}\n" for path in paths)
    result = subprocess.run(
        ["git", "-C", str(repository), "cat-file", "--batch"],
        input=requests.encode(), stdout=subprocess.PIPE, check=True,
    )
    blobs = {}
    stream = io.BytesIO(result.stdout)
    for path in paths:
        header = stream.readline().split()
        if len(header) != 3 or header[1] != b"blob":
            raise ValueError(f"{revision}:{path} is not a Git blob")
        size = int(header[2])
        data = stream.read(size)
        if len(data) != size or stream.read(1) != b"\n":
            raise ValueError(f"Truncated Git blob at {revision}:{path}")
        blobs[path] = data
    return blobs


def product_trees(repository, revision):
    """Only the 25 migration targets. xcp936 is a standalone codec without a product manifest."""
    trees = {}
    for entry in git(repository, "ls-tree", "-z", f"{revision}:extlibs").split(b"\0"):
        if entry:
            metadata, name = entry.decode().split("\t", 1)
            _, kind, oid = metadata.split()
            if kind == "tree" and name not in {"xruntime", "xcp936"}:
                trees[name] = oid
    if len(trees) != 25:
        raise ValueError(f"Expected 25 independent products, found {len(trees)}: {', '.join(trees)}")

    return trees


def collect(repository, ref):
    revision = git(repository, "rev-parse", "--verify", f"{ref}^{{commit}}").decode().strip()
    trees = product_trees(repository, revision)
    manifest_paths = {name: f"extlibs/{name}/{MANIFEST}" for name in trees}
    blobs = read_blobs(repository, revision, list(manifest_paths.values()))
    manifests = {name: json.loads(blobs[path]) for name, path in manifest_paths.items()}
    headers = [
        manifest[key]
        for manifest in manifests.values()
        for key in ("single_header", "declaration_header")
    ]
    paths = git(repository, "ls-tree", "-rz", "--name-only", revision, "--", "extlibs")
    product_licenses = {name: [] for name in trees}
    for path in paths.decode().split("\0"):
        parts = path.split("/")
        if len(parts) == 3 and parts[1] in trees and parts[2].startswith(("LICENSE", "COPYING", "NOTICE")):
            product_licenses[parts[1]].append(path)
    notices = [path for licenses in product_licenses.values() for path in licenses]
    blobs.update(read_blobs(repository, revision, ["LICENSE", "config/modules.json", *headers, *notices]))

    def describe(path):
        return {"path": path, "sha256": hashlib.sha256(blobs[path]).hexdigest()}

    products = {}
    for name, path in manifest_paths.items():
        manifest = manifests[name]
        if manifest["product"] != name.replace("-", "_"):
            raise ValueError(f"{path} names product {manifest['product']} instead of {name}")
        dependencies = manifest.get("dependency_manifests", [])
        unknown = set(dependencies) - {*manifest_paths.values(), "config/modules.json"}
        if unknown:
            raise ValueError(f"{path} uses unknown dependency manifests: {sorted(unknown)}")
        products[name] = {
            "tree": trees[name],
            "manifestProduct": manifest["product"],
            "manifest": describe(path),
            "implementationHeader": describe(manifest["single_header"]),
            "declarationHeader": describe(manifest["declaration_header"]),
            "licenses": [describe(license_path) for license_path in product_licenses[name]],
            "dependencyManifests": dependencies,
            "optionalProductModules": manifest.get("optional_product_modules", []),
            "moduleStates": {
                module["name"]: module["state"]
                for module in manifest["modules"]
                if module["state"] != "implemented"
            },
        }
    return {
        "schema": 1,
        "repository": "xrt",
        "revision": revision,
        "coreManifest": describe("config/modules.json"),
        "rootLicense": describe("LICENSE"),
        "products": products,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xrt", type=Path, required=True, help="path to the XRT Git repository")
    parser.add_argument("--ref", default="HEAD", help="XRT Git ref or commit to record")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--check", action="store_true", help="verify the existing baseline")
    args = parser.parse_args()
    try:
        baseline = collect(args.xrt, args.ref)
        rendered = json.dumps(baseline, indent=2, ensure_ascii=False) + "\n"
        if args.check:
            if args.out.read_text(encoding="utf-8") != rendered:
                parser.exit(1, f"XRT baseline differs from {baseline['revision']}: {args.out}\n")
        else:
            args.out.parent.mkdir(parents=True, exist_ok=True)
            args.out.write_text(rendered, encoding="utf-8", newline="\n")
    except (KeyError, OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Could not read the XRT baseline: {error}\n")
    print(f"XRT {baseline['revision']}: {len(baseline['products'])} products")


if __name__ == "__main__":
    main()
