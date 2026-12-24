"""Check the XRT package and example trees in a ZIP or tarball without extracting it."""

import argparse
import hashlib
import json
from pathlib import Path
import stat
import tarfile
import zipfile

from eco_packages import XRT_BINDINGS


def check_tree(archive, prefix, platform, runtime_sha256):
    """Match the digest of stage_xrt_distribution's runtime, excluding the added CLI."""
    hashes = {}
    manifests = {}
    prefix = prefix.rstrip("/") + "/"

    def record(path, stream):
        key = path.removeprefix(prefix)
        if key == path or not key.startswith(("extlibs/", "examples/")):
            return
        if key in hashes or "\\" in key or any(p in ("", ".", "..") for p in key.split("/")):
            raise ValueError(f"duplicate or noncanonical kit path: {path}")
        if key.endswith("/xlang.package.json"):
            content = stream.read()
            hashes[key] = hashlib.sha256(content).digest()
            manifests[key] = json.loads(content)
        else:
            hashes[key] = hashlib.file_digest(stream, "sha256").digest()

    if zipfile.is_zipfile(archive):
        with zipfile.ZipFile(archive) as handle:
            for entry in handle.infolist():
                if stat.S_ISLNK(entry.external_attr >> 16):
                    raise ValueError(f"symlink in ZIP: {entry.filename}")
                if not entry.is_dir():
                    with handle.open(entry) as stream:
                        record(entry.filename, stream)
    else:
        with tarfile.open(archive, "r:*") as handle:
            for entry in handle:
                if entry.isdir():
                    continue
                if not entry.isfile():
                    raise ValueError(f"non-file in tarball: {entry.name}")
                with handle.extractfile(entry) as stream:
                    record(entry.name, stream)

    # Match eco_packages.digest. A top-level package may also have a complete
    # static manifest. Counting every xlang.package.json counts it twice.
    tree = hashlib.sha256()
    for key in sorted(hashes):
        tree.update(key.encode("utf8") + b"\0" + hashes[key])
    if tree.hexdigest() != runtime_sha256:
        raise ValueError("archive contents differ from the staged runtime")

    names = set(XRT_BINDINGS)
    variants = names - {"xacme"}
    main = {f"extlibs/{n}/xlang.package.json" for n in names}
    static = {f"extlibs/{n}/native/static/xlang.package.json" for n in variants}
    if set(manifests) != main | static:
        raise ValueError("unexpected package or static variant inventory")
    for name in sorted(names):
        base = f"extlibs/{name}/"
        package = manifests[base + "xlang.package.json"]
        if package["name"] != name:
            raise ValueError(f"incorrect package identity: {name}")
        if name not in variants:
            if package.get("native"):
                raise ValueError("expected the resident XACME package")
            continue
        shared = package["native"]
        if shared["variants"]["static"] != "native/static/xlang.package.json":
            raise ValueError(f"unexpected variant path: {name}")
        variant = manifests[base + shared["variants"]["static"]]
        if any(variant[k] != package[k] for k in ("name", "version", "abiVersion", "dependencies")):
            raise ValueError(f"mismatched static variant: {name}")
        # Linux may preload dependencies. The last entry is the local image.
        image = package["loadlibs"][-1]
        if image != "native/" + shared["loadName"] or len(variant["links"]) != 1:
            raise ValueError(f"invalid provider paths: {name}")
        library = "native/static/" + variant["links"][0].removeprefix("./")
        for mode, path, native in [("dynamic", image, shared), ("static", library, variant["native"])]:
            if (native["linkage"] != mode or native["platform"] != platform
                    or native["version"] != package["version"]
                    or base + path not in hashes or hashes[base + path].hex() != native["sha256"]):
                raise ValueError(f"incorrect {mode} provider: {name}")

    return dict(runtimeSha256=runtime_sha256, platform=platform, packages=len(names),
                staticVariants=len(static), files=len(hashes))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--prefix", required=True, help="path containing extlibs/ and examples/ inside the archive")
    parser.add_argument("--platform", choices=("win_x64", "linux_x64"), required=True)
    parser.add_argument("--runtime-sha256", required=True, help="runtimeSha256 from the original kit report")
    args = parser.parse_args()
    try:
        print(json.dumps(check_tree(args.archive, args.prefix, args.platform, args.runtime_sha256)))
    except (OSError, ValueError, KeyError, IndexError, TypeError, tarfile.TarError, zipfile.BadZipFile) as error:
        parser.exit(1, f"XRT archive check failed: {error}\n")
