"""Cross-check the XRT source packages against their common Git snapshot."""

import argparse
import hashlib
import json
from pathlib import Path, PureWindowsPath
import subprocess
import sys

from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, collect as inventory, render
from snapshot_xrt_extlibs import collect, read_blobs


ROOT = BASELINE.parents[3]
BINDINGS = ROOT / "lib/bindings"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def read(path):
    return json.loads(path.read_bytes())


def member(base, key, directory=False):
    if (not isinstance(key, str) or not key or PureWindowsPath(key).anchor or "\\" in key
            or any(part in ("", ".", "..") for part in key.split("/"))):
        raise ValueError(f"invalid package path {key!r} under {base}")
    entry = base / key
    if not entry.resolve().is_relative_to(base.resolve()) or not (entry.is_dir() if directory else entry.is_file()):
        raise ValueError(f"missing or external input {entry}")
    return entry


def dependencies(packages):
    graph = {}
    for name, manifest in packages.items():
        peers = set()
        for spec in manifest["dependencies"]:
            dep = spec["name"]
            if dep not in packages or dep in peers:
                raise ValueError(f"{name} has an unknown or repeated dependency {dep}")
            if any(spec[key] != packages[dep][key] for key in ("version", "abiVersion")):
                raise ValueError(f"{name} requires an incompatible {dep} version or ABI")
            peers.add(dep)
        graph[name] = peers

    def visit(name, stack):
        if name in stack:
            raise ValueError("cyclic package dependency " + " -> ".join([*stack, name]))
        if name not in visited:
            for peer in sorted(graph[name]):
                visit(peer, [*stack, name])
            visited.add(name)

    visited = set()
    for name in graph:
        visit(name, [])
    return graph


def checkpoint(root, xrt, revision):
    index = read(member(root, "checkpoint-examples.json"))
    expected = ("journal_slot.h", "store_compact_online.h")
    if index["revision"] != revision or set(index["files"]) != set(expected):
        raise ValueError("stale XMQTT checkpoint snapshot")
    paths = {key: "extlibs/xmqtt/examples/common/" + key for key in expected}
    blobs = read_blobs(xrt, revision, paths.values())
    for key, path in paths.items():
        spec = {"path": path, "sha256": hashlib.sha256(blobs[path]).hexdigest()}
        if index["files"][key] != spec or digest(member(root, key)) != spec["sha256"]:
            raise ValueError(f"XMQTT checkpoint differs from XRT at {path}")
    return index["files"]


def resident(stamp, package):
    prefix = "__xl_compiler/lib/bindings/xacme/"
    objects = "__xl_objects/static-compiler/src/runtime/xl6_xacme.c.o"
    required = {prefix + "upstream/" + k for k in ("xacme.h", "xacme_decl.h", "host-features.h", "host-wait.h")}
    selected = {}
    for row in read(stamp)["resources"]:
        key = row["virtual"]
        if key not in required and key != objects:
            continue
        if key in selected or row["sha256"] != digest(Path(row["source"])):
            raise ValueError(f"invalid resource {key}")
        if key != objects and row["sha256"] != digest(member(package, key[len(prefix):])):
            raise ValueError(f"resident XACME header differs from package {key}")
        selected[key] = row["sha256"]
    if set(selected) != required | {objects}:
        raise ValueError("incomplete XACME compiler resources")
    return selected


def audit(xrt, compiler_stamp=None):
    lock = read(BASELINE)
    revision = lock["revision"]
    if collect(xrt, revision) != lock or len(lock["products"]) != 25:
        raise ValueError("stale XRT package baseline")
    declarations = inventory(xrt, lock)
    if declarations != read(DEFAULT_OUT):
        raise ValueError("stale XRT declaration inventory")
    roots = {name: member(BINDINGS, name, True) for name in lock["products"]}
    packages = {name: read(member(root, "xlang.package.json")) for name, root in roots.items()}
    graph = dependencies(packages)
    report = {"schema": 1, "scope": "source inputs only", "revision": revision, "products": {}}
    for name, product in lock["products"].items():
        root = roots[name]
        manifest = packages[name]
        artifact = manifest["artifact"]
        kind = "demo6-extlib" if name == "xacme" else "xlang-extlib"
        if (manifest["format"] != "xlang-package-1" or manifest["name"] != name or manifest["kind"] != kind
                or artifact["kind"] != "source" or not artifact["xlSources"] or not manifest["version"]
                or not manifest["abiVersion"]):
            raise ValueError(f"invalid XRT package manifest for {name}")
        for category in ("xlSources", "cSources", "includeDirs"):
            paths = artifact.get(category, [])
            if len(set(paths)) != len(paths):
                raise ValueError(f"{name} repeats an input in {category}")
            for key in paths:
                member(root, key, category == "includeDirs")
        vendor = member(root, "upstream" if name == "xacme" else "vendor", True)
        files = [product["implementationHeader"], lock["rootLicense"], *product["licenses"]]
        if name == "xacme" or name in ("xws", "xws-client", "xws-group", "xws-server"):
            files.append(product["declarationHeader"])
        for spec in files:
            path = member(vendor, Path(spec["path"]).name)
            if digest(path) != spec["sha256"]:
                raise ValueError(f"modified XRT input {path}")
        if name == "xacme":
            subprocess.run([sys.executable, "-B", ROOT / "tools/sync_xacme_upstream.py", "--check", "--ref", revision,
                            "--xrt", xrt, "--package", root], check=True)
            subprocess.run([sys.executable, "-B", ROOT / "tools/check_xacme_api.py", "--package", root], check=True)
            if compiler_stamp:
                report["residentResources"] = resident(compiler_stamp, root)
        if name == "xmqtt":
            report["checkpointHeaders"] = checkpoint(vendor, xrt, revision)
        upstream = {p.split("/")[1] for p in product["dependencyManifests"] if p.startswith("extlibs/")}
        member(root, "README.md")
        examples = list(member(root, "examples", True).glob("*.xl"))
        tests = list(member(root, "test", True).rglob("*.xl"))
        if not examples or not tests:
            raise ValueError(f"no language examples or tests for {name}")
        report["products"][name] = {
            "manifestSha256": digest(root / "xlang.package.json"),
            "packageVersion": manifest["version"], "abiVersion": manifest["abiVersion"],
            "dependencies": sorted(graph[name]), "upstreamManifestOnly": sorted(upstream - graph[name]),
            "packageOnly": sorted(graph[name] - upstream), "exampleFiles": len(examples), "testFiles": len(tests),
            "declarationNames": declarations["products"][name]["uniqueNames"],
        }
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xrt", required=True, type=Path)
    parser.add_argument("--compiler-stamp", type=Path, help="compiler TCC resource stamp from a local build")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    try:
        report = audit(args.xrt.resolve(), args.compiler_stamp)
        if args.out:
            with args.out.open("xb") as output:
                output.write(render(report))
    except (KeyError, ValueError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"XRT source audit failed: {error}\n")
    print(f"XRT {report['revision']} verified {len(report['products'])} source packages")


if __name__ == "__main__":
    main()
