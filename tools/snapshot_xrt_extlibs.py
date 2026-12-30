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


def core_manifest_delta(repository, locked, candidate):
    """Explain a changed core manifest without relaxing the byte-for-byte check."""
    def load(record):
        blob = read_blobs(repository, record["revision"], [MANIFEST])[MANIFEST]
        if record["coreManifest"] != dict(path=MANIFEST, sha256=hashlib.sha256(blob).hexdigest()):
            raise ValueError("Core manifest does not match its recorded digest")
        data = json.loads(blob)
        if not isinstance(data, dict) or not isinstance(data.get("modules"), list):
            raise ValueError("Expected an XRT core module list")
        modules = {}
        for entry in data.pop("modules"):
            name = entry.get("name") if isinstance(entry, dict) else None
            if not isinstance(name, str) or not name or name in modules:
                raise ValueError(f"Missing or duplicate core module name: {name!r}")
            paths = entry.get("examples", [])
            if not isinstance(paths, list) or not all(isinstance(p, str) for p in paths):
                raise ValueError(f"Invalid examples in core module {name}")
            modules[name] = entry
        return data, modules

    def fields(left, right):
        return [k for k in sorted(left.keys() | right.keys())
                if k not in left or k not in right
                or json.dumps(left[k], sort_keys=True) != json.dumps(right[k], sort_keys=True)]

    old, before = load(locked)
    new, after = load(candidate)
    top = fields(old, new)
    changed = {}
    examples = {}
    for name in sorted(before.keys() & after.keys()):
        diff = fields(before[name], after[name])
        if diff:
            changed[name] = diff
        if "examples" in diff:
            examples[name] = dict(before=before[name].get("examples"), after=after[name].get("examples"))
    same_order = list(before) == list(after)
    return dict(topLevel=top, added=sorted(after.keys() - before.keys()),
                removed=sorted(before.keys() - after.keys()), sameModuleOrder=same_order,
                changed=changed, examples=examples,
                examplesOnly=bool(changed) and same_order and not top
                and all(keys == ["examples"] for keys in changed.values()))


def compare_inputs(repository, locked, candidate):
    """Compare committed extension inputs separately from changes to the core header."""
    revision = locked["revision"]
    if collect(repository, revision) != locked:
        raise ValueError(f"XRT baseline does not describe its recorded revision {revision}")

    before, after = locked["products"], candidate["products"]
    common = before.keys() & after.keys()
    changed = {}
    for name in sorted(common):
        left, right = before[name], after[name]
        fields = [k for k in sorted(left.keys() | right.keys()) if left.get(k) != right.get(k)]
        if fields:
            changed[name] = fields
    shared = [k for k in sorted(locked.keys() | candidate.keys())
              if k not in {"revision", "products"} and locked.get(k) != candidate.get(k)]
    headers = ("implementationHeader", "declarationHeader")
    matching = sum(before[n][key] == after[n][key] for n in common for key in headers)

    def core(ref):
        path = "single/xrt.h"
        return hashlib.sha256(read_blobs(repository, ref, [path])[path]).hexdigest()

    result = dict(lockedRevision=revision, comparedRevision=candidate["revision"],
                  extensionsMatch=not shared and not changed and before.keys() == after.keys(),
                  matchingProducts=len(common) - len(changed), matchingHeaders=matching,
                  sharedChanges=shared, added=sorted(after.keys() - before.keys()),
                  removed=sorted(before.keys() - after.keys()), changed=changed,
                  coreHeaderSha256=dict(locked=core(revision), compared=core(candidate["revision"])))
    if "coreManifest" in shared:
        result["coreManifestDelta"] = core_manifest_delta(repository, locked, candidate)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xrt", type=Path, required=True, help="path to the XRT Git repository")
    parser.add_argument("--ref", default="HEAD", help="XRT Git ref or commit to record")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="verify the existing baseline")
    mode.add_argument("--compare", action="store_true",
                      help="compare the locked extension inputs to --ref without writing; report core separately")
    args = parser.parse_args()
    try:
        baseline = collect(args.xrt, args.ref)
        if args.compare:
            result = compare_inputs(args.xrt, json.loads(args.out.read_bytes()), baseline)
            print(json.dumps(result, indent=2, ensure_ascii=False))
            if not result["extensionsMatch"]:
                parser.exit(1)
            return
        rendered = json.dumps(baseline, indent=2, ensure_ascii=False) + "\n"
        if args.check:
            if args.out.read_text(encoding="utf-8") != rendered:
                parser.exit(1, f"XRT baseline differs from {baseline['revision']}: {args.out}\n")
        else:
            args.out.parent.mkdir(parents=True, exist_ok=True)
            args.out.write_text(rendered, encoding="utf-8", newline="\n")
    except (KeyError, OSError, TypeError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Could not read the XRT baseline: {error}\n")
    print(f"XRT {baseline['revision']}: {len(baseline['products'])} products")


if __name__ == "__main__":
    main()
