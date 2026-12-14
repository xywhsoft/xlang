"""Check installed native package payloads without loading a library."""
import argparse
import hashlib
import json
from pathlib import Path
import struct


def check(root):
    visited = set()
    totals = {"packages": 0, "variants": 0, "libraries": 0, "archives": 0}
    names = {}

    def require(ok, path, reason):
        if not ok:
            raise ValueError(f"{path}: {reason}")

    def inspect(path, owner=None):
        path = path.resolve()
        require(path.is_relative_to(root), path, "outside target SDK")
        meta = json.loads(path.read_bytes())
        key = (meta["name"], meta["version"], meta["abiVersion"])
        require(meta["format"] == "xlang-package-1" and all(key), path, "invalid identity")
        require(owner is None or key == owner, path, "native variant has a different identity")
        if path in visited:
            return
        visited.add(path)
        totals["variants" if owner else "packages"] += 1
        native = meta.get("native", {})
        platform = native.get("platform", "win_x64")
        require(platform == "win_x64", path, f"unexpected target {platform}")
        linked = []
        for name in dict.fromkeys([*meta.get("links", []), *meta.get("loadlibs", [])]):
            suffix = Path(name).suffix.lower()
            if suffix not in (".dll", ".a", ".o", ".def"):
                continue
            item = (path.parent / name).resolve()
            require(item.is_relative_to(root) and item.is_file(), item, "payload missing")
            linked.append(item)
            with item.open("rb") as stream:
                if suffix == ".dll":
                    header = stream.read(64)
                    require(len(header) == 64 and header[:2] == b"MZ", item, "invalid DOS header")
                    stream.seek(struct.unpack_from("<I", header, 60)[0])
                    pe = stream.read(26)
                    require(len(pe) == 26 and pe[:6] == b"PE\0\0\x64\x86"
                            and pe[24:] == b"\x0b\x02"
                            and struct.unpack_from("<H", pe, 22)[0] & 0x2000, item, "expected Win64 DLL")
                    totals["libraries"] += 1
                    stream.seek(0)
                    digest = hashlib.file_digest(stream, "sha256").hexdigest()
                    previous = names.setdefault(item.name.casefold(), (item, digest))
                    require(previous[1] == digest, item, f"name collision with {previous[0]}")
                elif suffix == ".a":
                    require(stream.read(8) == b"!<arch>\n", item, "invalid archive")
                    totals["archives"] += 1
        if native.get("sha256"):
            primary = next((item for item in linked if
                            (native.get("linkage") == "static" and item.suffix == ".a")
                            or item.name.casefold() == native.get("loadName", "").casefold()), None)
            require(primary, path, "missing primary native file")
            with primary.open("rb") as stream:
                require(hashlib.file_digest(stream, "sha256").hexdigest() == native["sha256"].lower(),
                        primary, "SHA-256 mismatch")
        for variant in native.get("variants", {}).values():
            inspect(path.parent / variant, key)

    for manifest in sorted((root / "extlibs").glob("*/xlang.package.json")):
        inspect(manifest)
    require(totals["packages"], root, "no installed extension manifests")
    return totals


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sdk", type=Path)
    print(json.dumps(check(parser.parse_args().sdk.resolve())))
