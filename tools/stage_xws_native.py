"""Stage pinned WebSocket extensions as matched static and dynamic providers."""

import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory

from check_xhttp_policy import artifacts
from check_xjwt import ROOT, run, sha256
from xrt_native_archive import native_archive
from stage_xhttp_client_native import dependency as http_dependency
from stage_xjwt_dynamic import exports_from_binary, write_text, xrt_imports
from xrt_gcov import add_gcov_option, compile_flags, link_flags
from stage_xrt_source_package import BASELINE, stage


BINDINGS = ROOT / "lib/bindings"
MANIFEST = "xlang.package.json"
NATIVE_NAMES = {"xws": "Xws", "xws-client": "XwsClient", "xws-group": "XwsGroup", "xws-server": "XwsServer"}
DEPENDENCIES = {"xws": set(), "xws-client": {"xws", "xhttp-client"}, "xws-group": {"xws"},
                "xws-server": {"xws", "xhttp-server"}}


def dependencies(root, manifest, platform, sdk_sha):
    product = manifest["name"]
    indexed = {}
    requirements = {item["name"]: item for item in manifest["dependencies"]}
    if set(requirements) != DEPENDENCIES[product] or len(requirements) != len(manifest["dependencies"]):
        raise ValueError(f"{product} declares an unexpected dependency set")
    for name, stamp, sdk_define, source_define, inherited_defines in (
        ("xws", "xws_host_sha.h", "XL6_XWS_XRT_SHA256", "XL6_XWS_SOURCE_SHA256", {}),
        ("xhttp-client", "xhttp_client_host_sha.h", "XHTTP_CLIENT_HOST_XRT_SHA256", "XHTTP_CLIENT_HOST_SHA256",
         {"xhttp": "XHTTP_CLIENT_HOST_XHTTP_SHA256", "xhttp-policy": "XHTTP_CLIENT_HOST_POLICY_SHA256"}),
        ("xhttp-server", "xhttp_service_host_sha.h", "XL6_XHTTP_SERVICE_XRT_SHA256", "XL6_XHTTP_SERVICE_SHA256",
         {"xhttp": "XL6_XHTTP_SERVICE_HTTP_SHA256"}),
    ):
        if name not in requirements:
            continue
        package = root / name
        peer = json.loads((package / MANIFEST).read_bytes())
        if any(peer[key] != value for key, value in requirements[name].items()):
            raise ValueError(f"{product} requires a matching {name} package")
        native = peer["native"]
        entry = package / native["variants"]["static"]
        static = json.loads(entry.read_bytes())["native"]
        if any(row["platform"] != platform or row["version"] != peer["version"] for row in (native, static)) or (
            native["linkage"], static["linkage"]) != ("dynamic", "static"):
            raise ValueError(f"{product} requires both matched variants of {name}")
        source_sha = sha256(package / "vendor" / f"{name}.h")
        known = json.loads(BASELINE.read_bytes())["products"][name]["implementationHeader"]["sha256"]
        headers = package / "include"
        host_sha = (headers / stamp).read_text(encoding="utf-8")
        if source_sha != known or f'{sdk_define} "{sdk_sha}"' not in host_sha or (
                f'{source_define} "{source_sha}"' not in host_sha):
            raise ValueError(f"{name} was built with different public headers or XRT SDK")
        images = artifacts(package)
        if images["dynamic"].name != native["loadName"]:
            raise ValueError(f"{name} load name differs from its dynamic provider")
        indexed[name] = {"include": headers, "modules": peer["artifact"]["xrtModules"], "sourceSha256": source_sha,
                         "hashes": {mode: sha256(path) for mode, path in images.items()}, "artifacts": images}
        if {item["name"] for item in peer["dependencies"]} != set(inherited_defines):
            raise ValueError(f"{name} declares an unexpected inherited dependency set")
        for requirement in peer["dependencies"]:
            inherited = requirement["name"]
            row = http_dependency(root, requirement, platform, sdk_sha, consumer=product)
            if f'{inherited_defines[inherited]} "{row["sourceSha256"]}"' not in host_sha:
                raise ValueError(f"{name} was built with different {inherited} headers")
            indexed[inherited] = row
    return indexed


def build(package, sdk, out, root, *, gcov=False):
    out.mkdir(parents=True)
    windows = os.name == "nt"
    platform = "win_x64" if windows else "linux_x64"
    env = dict(os.environ)
    manifest_path = package / MANIFEST
    manifest = json.loads(manifest_path.read_bytes())
    artifact = manifest["artifact"]
    name = manifest["name"]
    stem = name.replace("-", "_")
    prefix = stem.upper()
    hosted_files = BINDINGS / name / "hosted"
    xrt = sdk / "xrt.h"
    vendor = package / "vendor" / f"{name}.h"
    declarations = package / "vendor" / f"{name}_decl.h"
    sdk_sha, source_sha, declarations_sha = map(sha256, (xrt, vendor, declarations))
    upstream = json.loads(BASELINE.read_bytes())["products"][name]
    if declarations_sha != upstream["declarationHeader"]["sha256"]:
        raise ValueError("the xws declaration header differs from upstream")
    peers = dependencies(root, manifest, platform, sdk_sha)
    signatures = re.findall(rf"^{prefix}_API\s+([^;]+);", declarations.read_text(encoding="utf-8"), re.M)
    surface = {re.search(r"\b(xrtWs\w+)\(", signature)[1]: " ".join(signature.split())
               for signature in signatures}
    if len(surface) != len(signatures):
        raise ValueError("the xws upstream public signatures are ambiguous")

    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections"]
    if not windows:
        flags.append("-fPIC")
    modules = dict.fromkeys([*artifact["xrtModules"], *(module for peer in peers.values() for module in peer["modules"])])
    includes = [sdk, package / "include", package / "native", BINDINGS / "xws/hosted", out,
                *(peer["include"] for peer in peers.values())]
    flags += [*(f"-D{module}" for module in modules), *(arg for include in includes for arg in ("-I", include))]
    entry = package / "native" / f"{stem}.c"
    direct = out / f"{stem}-direct.o"
    run(["gcc", *flags, "-c", entry, "-o", direct], out, env)
    defined = run(["nm", "-g", "--defined-only", direct], out, env)
    exports = set(re.findall(r"^\w+\s+T\s+(xrtWs\w+)$", defined, re.M))
    if exports != set(surface):
        raise ValueError(f"unexpected native xws exports: {sorted(exports ^ set(surface))}")
    imports = set(xrt_imports(direct, out, env))
    allowed = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$",
        (ROOT / "src/runtime/xl6_host_xrt_symbols.h").read_text(encoding="utf-8"), re.M))
    dependency_imports = {}
    seen = set()
    for peer, row in peers.items():
        used = imports.intersection(exports_from_binary(row["artifacts"]["dynamic"], out, env))
        if seen & used:
            raise ValueError(f"ambiguous {name} dependency symbols: {sorted(seen & used)}")
        seen.update(used)
        dependency_imports[peer] = sorted(used)
    resident = imports - seen
    if resident - allowed:
        raise ValueError(f"unavailable resident XRT functions: {sorted(resident - allowed)}")

    write_text(out / f"{stem}_slots.inc", "".join(f"XWS_HOST_SLOT({name})\n" for name in sorted(imports)))
    write_text(out / f"{stem}_redirects.h",
               "".join(f"#undef {name}\n#define {name} (*host_{name})\n" for name in sorted(imports)))
    if peers:
        write_text(package / "include" / f"{stem}_dependency_slots.inc",
                   "".join(f"{prefix}_DEPENDENCY({symbol})\n" for symbol in sorted(seen)))
    hashes = {"XRT": sdk_sha, "SOURCE": source_sha, **{
        peer.replace("-", "_").upper(): row["sourceSha256"] for peer, row in peers.items()}}
    write_text(package / "include" / f"{stem}_host_sha.h",
               "".join(f'#define XL6_{prefix}_{key}_SHA256 "{value}"\n' for key, value in hashes.items()))
    shutil.copy2(hosted_files / "contract.h", package / "include" / f"{stem}_host.h")
    # nm checks symbol names only. Check signatures, callbacks and fields
    # against the package headers without shipping the test or running target code.
    abi_checks = {}
    if name == "xws-server":
        probe = BINDINGS / name / "test/abi_contract.c"
        abi_checks["abiContractSha256"] = sha256(probe)
        run(["gcc", *flags, "-fsyntax-only", probe], out, env)
        if sha256(probe) != abi_checks["abiContractSha256"]:
            raise ValueError("the xws-server ABI contract changed during staging")
    hosted = out / f"{stem}-hosted.o"
    run(["gcc", *flags, *compile_flags(gcov), "-c", hosted_files / "provider.c", "-o", hosted], out, env)
    if remaining := xrt_imports(hosted, out, env):
        raise ValueError(f"hosted object still imports XRT: {remaining}")
    image = package / "native" / (f"{stem}_native.dll" if windows else f"lib{stem}_native.so")
    exports = sorted(exports | {f"xl6{NATIVE_NAMES[name]}NativeBindV1"})
    if windows:
        table = out / f"{stem}.def"
        write_text(table, f"LIBRARY {image.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in exports))
        link = [table, "-Wl,--exclude-all-symbols"]
    else:
        table = out / f"{stem}.map"
        write_text(table, "{\n    global:\n" + "".join(f"        {name};\n" for name in exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{image.name}", f"-Wl,--version-script={table}", "-Wl,-z,defs"]
        if name == "xws-group":
            link.append("-lm")
    run(["gcc", *link_flags(gcov), "-shared", hosted, *link, "-o", image], out, env)
    if exports_from_binary(image, out, env) != exports:
        raise ValueError("xws dynamic provider exposes an unexpected surface")

    artifact["cSources"].remove(f"native/{stem}.c")
    artifact["xlSources"].append("src/host_bootstrap.xl")
    shutil.copy2(hosted_files / "bootstrap.xl", package / "src/host_bootstrap.xl")
    static = deepcopy(manifest)
    archive = package / "native" / "static" / f"lib{stem}_native.a"
    archive.parent.mkdir()
    native_archive(out, env, archive, direct)
    shutil.copy2(hosted_files / "static_bootstrap.c", archive.parent / "bootstrap.c")
    static["artifact"]["cSources"] = [f"../../{source}" for source in artifact["cSources"]] + ["bootstrap.c"]
    static["artifact"]["includeDirs"] = ["../../include"]
    static["artifact"]["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    static["links"] = [f"./{archive.name}"]
    static["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"], "sha256": sha256(archive)}
    variant = archive.parent / MANIFEST
    write_text(variant, json.dumps(static, indent=2) + "\n")
    artifact["cSources"].append("native/host_bootstrap.c")
    artifact.setdefault("runtimeSymbols", []).append("xl6HostXrtResolveV1")
    shutil.copy2(hosted_files / "bootstrap.c", package / "native/host_bootstrap.c")
    manifest["links"] = manifest["loadlibs"] = [image.relative_to(package).as_posix()]
    manifest["native"] = {"linkage": "dynamic", "singleton": True, "platform": platform,
                          "version": manifest["version"], "loadName": image.name, "sha256": sha256(image),
                          "variants": {"static": variant.relative_to(package).as_posix()}}
    entry.unlink()
    write_text(manifest_path, json.dumps(manifest, indent=2) + "\n")
    if tuple(map(sha256, (xrt, vendor, declarations))) != (sdk_sha, source_sha, declarations_sha) or (
        dependencies(root, manifest, platform, sdk_sha) != peers
    ):
        raise ValueError("a pinned input changed during xws staging")
    return {"platform": platform, "compiler": run(["gcc", "--version"], out, env).splitlines()[0],
            "sdkSha256": sdk_sha, "sourceSha256": source_sha, "declarationSha256": declarations_sha,
            "api": dict(sorted(surface.items())), "exports": exports, "residentImports": sorted(resident), **abi_checks,
            "dependencyImports": dependency_imports,
            "dependencySha256": {peer: {"source": row["sourceSha256"], **row["hashes"]} for peer, row in peers.items()},
            "imageSha256": sha256(image), "archiveSha256": sha256(archive),
            "manifestSha256": sha256(manifest_path), "variantManifestSha256": sha256(variant)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--product", choices=NATIVE_NAMES, default="xws")
    parser.add_argument("--sdk", required=True, type=Path)
    parser.add_argument("--package-root", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    add_gcov_option(parser)
    args = parser.parse_args()
    root, out = args.package_root.resolve(), args.out.resolve()
    target = root / args.product
    if not root.is_dir() or out.exists() or target.exists() or target.is_symlink() or out.is_relative_to(target):
        parser.error("use a fresh xws package slot and native build directory")
    try:
        with TemporaryDirectory(prefix=f".{args.product}-native-", dir=root) as scratch:
            candidate = stage(args.product, Path(scratch))
            report = build(candidate, args.sdk.resolve(), out, root, gcov=args.gcov)
            if args.gcov:
                report["gcov"] = True
            if target.exists() or target.is_symlink():
                raise FileExistsError(target)
            candidate.rename(target)
        write_text(out / "build.json", json.dumps(report, indent=2) + "\n")
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        parser.exit(1, f"xws staging failed: {error}\n")
    print(out / "build.json")


if __name__ == "__main__":
    main()
