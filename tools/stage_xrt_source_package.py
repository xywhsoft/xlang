"""Stage a pinned source-based XRT extension into a fresh package slot."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[1]
BASELINE = ROOT / "dev/extlibs/xrt-integration/upstream.json"


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def tls_server_role_header(sdk, guard):
    """Extract the SDK declarations without the runtime implementation includes."""
    declarations = []
    inputs = {}
    layouts = {
        "xl6_tls_selector_owner.h": ("XL6_TlsSelectorOpsV1", "XL6_TlsSelectorV1"),
        "xl6_tls_resume_lookup_owner.h": ("XL6_TlsResumeLookupOpsV1", "XL6_TlsResumeLookupV1"),
        "xl6_tls_role_context_internal.h": ("XL6_TlsProtocolsV1", "XL6_TlsServerContextV1"),
    }
    for filename, types in layouts.items():
        source = sdk / "__xl_runtime" / filename
        body = source.read_text(encoding="utf-8")
        if body != (ROOT / "src/runtime" / filename).read_text(encoding="utf-8"):
            raise ValueError(f"the SDK TLS server role layout differs from this checkout: {filename}")
        inputs[filename] = sha256(source)
        for name in types:
            match = re.search(r"^typedef struct " + name + r"\s*\{[^}]*\}\s*" + name + r";", body, re.M)
            if not match:
                raise ValueError(f"missing TLS server role declaration {name}")
            declarations.append(match.group())
    return (f"#ifndef {guard}\n#define {guard}\n"
            "/* Exact data declarations from the matched host SDK. */\n"
            + "\n\n".join(declarations) + "\n#endif\n", inputs)


def stage(name, root):
    baseline = json.loads(BASELINE.read_text(encoding="utf-8"))
    if name not in baseline["products"]:
        raise ValueError(f"{name} is outside the XRT integration catalog")
    product = baseline["products"][name]
    source = ROOT / "lib/bindings" / name
    manifest_file = source / "xlang.package.json"
    manifest = json.loads(manifest_file.read_text(encoding="utf-8"))
    if manifest["name"] != name or manifest["artifact"]["kind"] != "source":
        raise ValueError(f"{manifest_file} is not the source package for {name}")
    if manifest.get("links") or manifest.get("loadlibs") or manifest.get("native", {}).get("linkage"):
        raise ValueError(f"{name} needs its matched native artifact staging workflow")

    inputs = "upstream" if name == "xacme" else "vendor"
    implementation = source / inputs / Path(product["implementationHeader"]["path"]).name
    if sha256(implementation) != product["implementationHeader"]["sha256"]:
        raise ValueError(f"{implementation} differs from the pinned XRT implementation")
    licenses = [baseline["rootLicense"], *product["licenses"]]
    # A product and the root may carry byte-identical LICENSE files. Keep
    # both source records in upstream.json and verify each against the copy.
    for license_entry in licenses:
        file = source / inputs / Path(license_entry["path"]).name
        if sha256(file) != license_entry["sha256"]:
            raise ValueError(f"{file} differs from the pinned XRT license")

    root.mkdir(parents=True, exist_ok=True)
    target = root / name
    if target.exists() or target.is_symlink():
        raise ValueError(f"use a fresh package slot: {target} already exists")
    with TemporaryDirectory(prefix=f".{name}-", dir=root) as scratch:
        # Match the resolved inputs even for relative roots and Windows short paths.
        staging = Path(scratch).resolve() / name
        staging.mkdir()
        shutil.copy2(manifest_file, staging)
        shutil.copy2(source / "README.md", staging)
        # XACME ships a compiler-resident provider. Its manifest names
        # language sources and a text-view adapter. The XRT headers live in upstream/.
        parts = ["src", "native", inputs, "examples"]
        if name == "xacme":
            declaration = product["declarationHeader"]
            if sha256(source / inputs / Path(declaration["path"]).name) != declaration["sha256"]:
                raise ValueError("XACME declarations differ from the pinned XRT baseline")
            shutil.copy2(source / "api-map.json", staging)
        if name != "xacme" or "include" in manifest["artifact"].get("includeDirs", []):
            parts.append("include")
        for part in parts:
            shutil.copytree(source / part, staging / part, ignore=shutil.ignore_patterns(".gitattributes"))
        (staging / "upstream.json").write_text(
            json.dumps({
                "repository": baseline["repository"],
                "revision": baseline["revision"],
                "implementationHeader": product["implementationHeader"],
                "licenses": licenses,
            }, indent=2) + "\n",
            encoding="utf-8", newline="\n",
        )
        artifact = manifest["artifact"]
        sources = [*artifact.get("cSources", []), *artifact.get("xlSources", [])]
        sources.extend(group["source"] for group in artifact.get("cSourceGroups", []))
        for entries, check in ((sources, Path.is_file), (artifact.get("includeDirs", []), Path.is_dir)):
            for entry in entries:
                path = (staging / entry).resolve()
                if not path.is_relative_to(staging) or not check(path):
                    raise ValueError(f"{name} declares an unavailable package input: {entry}")
        staging.rename(target)
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name")
    parser.add_argument("--package-root", type=Path, required=True)
    args = parser.parse_args()
    try:
        print(stage(args.name, args.package_root.resolve()))
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"XRT package staging failed: {error}\n")


if __name__ == "__main__":
    main()
