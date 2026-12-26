"""Restore a complete XRT 25-package source tree with the 4.0 model and agent bindings."""

import argparse
from io import BytesIO
import json
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile


BASE = "62cbb3815c864b22a36fbc939654f56e292362cb"
PREVIEW = "dev/extlibs/xrt-integration/xwork4-20261226"
INTEGRATION = Path(PREVIEW).parent
JOINT = {"xhttp", "xhttp-client", "xhttp-policy", "xllm", "xllm-session", "xwork"}
UPDATED = {"xacme", "xmqtt", "xllm", "xllm-session", "xwork"}


def read(path):
    return json.loads(path.read_bytes())


def save(path, data, *, sort=False):
    text = json.dumps(data, ensure_ascii=False, indent=2, sort_keys=sort) + "\n"
    path.write_bytes(text.encode("utf8"))


def expand(repository, root, names):
    # Keep the six packages, tools and host runtime used in the joint preview.
    paths = ["lib/bindings/" + name for name in sorted(names - JOINT)]
    # The Redis fixture now imports xredis directly. Use its matching verifier
    # and tests instead of the older copies included in the six-package tree.
    migration = ("tools/check_xrt_migration.py", "tools/test_check_xrt_migration.py")
    paths.extend(migration)
    paths.extend(("dev/extlibs/portable.lock.json", "examples/learn", "examples/http_apps",
                  "examples/xrt_c", "tools/xrt_example_browser.html",
                  "test/xrt/http_output.xl", "test/xrt/http_output_peer.h", "test/xrt/paired_sample.xl",
                  "test/cases/xlir_extlib_xrt25_imports.xl", "test/cases/xlir_extlib_redis_current_tcp.xl",
                  "dev/release-materials/provenance/xrt-xhttp-server-native-preflight-20261206.json"))
    data = subprocess.check_output(["git", "-C", repository, "-c", "core.autocrlf=false",
                                    "archive", "--format=zip", BASE, "--", *paths])
    with ZipFile(BytesIO(data)) as archive:
        for item in archive.infolist():
            target = root / item.filename
            if item.is_dir():
                continue
            if target.exists() and item.filename not in migration:
                if target.read_bytes() != archive.read(item):
                    raise ValueError("incompatible preview input " + item.filename)
                continue
            archive.extract(item, root)


def pin_sources(root, names, revision):
    # This script runs in its own process with only the restored staging tools.
    sys.path.insert(0, str(root / "tools"))
    from eco_packages import XRT_BINDINGS, digest

    if set(XRT_BINDINGS) != names or len(names) != 25:
        raise ValueError("portable and upstream XRT package sets differ")
    path = root / "dev/extlibs/portable.lock.json"
    portable = read(path)
    records = portable["packages"]
    bindings = root / "lib/bindings"
    for rel, key in (("xacme/upstream/source.json", "revision"),
                     ("xacme/api-map.json", "upstreamRevision"),
                     ("xmqtt/vendor/checkpoint-examples.json", "revision")):
        metadata = bindings / rel
        data = read(metadata)
        if key not in data:
            raise ValueError("missing upstream revision in " + rel)
        data[key] = revision
        save(metadata, data)
    for name in sorted(names):
        source = bindings / name
        package = read(source / "xlang.package.json")
        notices = sorted(p.relative_to(source).as_posix() for p in source.rglob("*") if p.is_file()
                         and p.name.lower().startswith(("license", "notice", "copying", "vendor")))
        spec = dict(version=package["version"], abi=package["abiVersion"], notices=notices,
                    dependencies=package["dependencies"], sha256=digest(source, binding=True))
        if name not in UPDATED and spec != records[name]:
            raise ValueError("unexpected source change in " + name)
        records[name] = spec
    save(path, portable, sort=True)


def prepare(repository, xrt, root):
    if root.exists() or root.is_symlink():
        raise FileExistsError(root)
    subprocess.run([sys.executable, "-B", repository / PREVIEW / "prepare.py",
                    "--repository", repository, "--xrt", xrt, "--out", root], check=True)
    manifest = read(root / INTEGRATION / "upstream.json")
    names = set(manifest["products"])
    if (len(names) != 25 or not JOINT <= names or "xruntime" in names
            or any(not name.replace("-", "").isalnum() for name in names)):
        raise ValueError("expected 25 XRT packages including all joint preview dependencies")
    expand(repository, root, names)
    pin_sources(root, names, manifest["revision"])
    # Check the original XACME headers and both XMQTT fixtures against the new
    # revision as well as all dependency versions and declaration inventories.
    from check_xrt_package_inputs import audit

    report = audit(xrt)
    if set(report["products"]) != names or report["revision"] != manifest["revision"]:
        raise ValueError("incomplete XRT input audit")
    save(root / INTEGRATION / "preview-inputs.json", report, sort=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repository", type=Path, default=Path(__file__).resolve().parents[4])
    parser.add_argument("--xrt", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    prepare(args.repository.resolve(), args.xrt.resolve(), args.out.resolve())
    print("Restored and audited 25 XRT source packages in", args.out.resolve())


if __name__ == "__main__":
    main()
