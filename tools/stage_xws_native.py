"""Stage the pinned xws extension as matched static and dynamic providers."""

import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory

from check_xjwt import ROOT, run, sha256
from stage_xjwt_dynamic import exports_from_binary, write_text, xrt_imports
from stage_xrt_source_package import BASELINE, stage


HOSTED = ROOT / "lib/bindings/xws/hosted"
MANIFEST = "xlang.package.json"


def build(package, sdk, out):
    out.mkdir(parents=True)
    windows = os.name == "nt"
    platform = "win_x64" if windows else "linux_x64"
    env = dict(os.environ)
    manifest_path = package / MANIFEST
    manifest = json.loads(manifest_path.read_bytes())
    artifact = manifest["artifact"]
    xrt = sdk / "xrt.h"
    vendor = package / "vendor/xws.h"
    declarations = package / "vendor/xws_decl.h"
    sdk_sha, source_sha, declarations_sha = map(sha256, (xrt, vendor, declarations))
    upstream = json.loads(BASELINE.read_bytes())["products"]["xws"]
    if declarations_sha != upstream["declarationHeader"]["sha256"]:
        raise ValueError("the xws declaration header differs from upstream")
    signatures = re.findall(r"^XWS_API\s+([^;]+);", declarations.read_text(encoding="utf-8"), re.M)
    surface = {re.search(r"\b(xrtWs\w+)\(", signature)[1]: " ".join(signature.split())
               for signature in signatures}
    if len(surface) != len(signatures):
        raise ValueError("the xws upstream public signatures are ambiguous")

    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections"]
    if not windows:
        flags.append("-fPIC")
    flags += [*(f"-D{module}" for module in artifact["xrtModules"]),
              "-I", sdk, "-I", package / "include", "-I", package / "native", "-I", out]
    entry = package / "native/xws.c"
    direct = out / "xws-direct.o"
    run(["gcc", *flags, "-c", entry, "-o", direct], out, env)
    defined = run(["nm", "-g", "--defined-only", direct], out, env)
    exports = set(re.findall(r"^\w+\s+T\s+(xrtWs\w+)$", defined, re.M))
    if exports != set(surface):
        raise ValueError(f"unexpected native xws exports: {sorted(exports ^ set(surface))}")
    imports = set(xrt_imports(direct, out, env))
    allowed = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$",
        (ROOT / "src/runtime/xl6_host_xrt_symbols.h").read_text(encoding="utf-8"), re.M))
    if imports - allowed:
        raise ValueError(f"unavailable resident XRT functions: {sorted(imports - allowed)}")

    write_text(out / "xws_slots.inc", "".join(f"XWS_HOST_SLOT({name})\n" for name in sorted(imports)))
    write_text(out / "xws_redirects.h",
               "".join(f"#undef {name}\n#define {name} (*host_{name})\n" for name in sorted(imports)))
    write_text(package / "include/xws_host_sha.h", f'#define XL6_XWS_XRT_SHA256 "{sdk_sha}"\n'
               f'#define XL6_XWS_SOURCE_SHA256 "{source_sha}"\n')
    shutil.copy2(HOSTED / "contract.h", package / "include/xws_host.h")
    hosted = out / "xws-hosted.o"
    run(["gcc", *flags, "-c", HOSTED / "provider.c", "-o", hosted], out, env)
    if remaining := xrt_imports(hosted, out, env):
        raise ValueError(f"hosted object still imports XRT: {remaining}")
    image = package / "native" / ("xws_native.dll" if windows else "libxws_native.so")
    exports = sorted(exports | {"xl6XwsNativeBindV1"})
    if windows:
        table = out / "xws.def"
        write_text(table, f"LIBRARY {image.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in exports))
        link = [table, "-Wl,--exclude-all-symbols"]
    else:
        table = out / "xws.map"
        write_text(table, "{\n    global:\n" + "".join(f"        {name};\n" for name in exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{image.name}", f"-Wl,--version-script={table}", "-Wl,-z,defs"]
    run(["gcc", "-shared", hosted, *link, "-o", image], out, env)
    if exports_from_binary(image, out, env) != exports:
        raise ValueError("xws dynamic provider exposes an unexpected surface")

    artifact["cSources"].remove("native/xws.c")
    artifact["xlSources"].append("src/host_bootstrap.xl")
    shutil.copy2(HOSTED / "bootstrap.xl", package / "src/host_bootstrap.xl")
    static = deepcopy(manifest)
    archive = package / "native/static/libxws_native.a"
    archive.parent.mkdir()
    run(["ar", "rcs", archive, direct], out, env)
    shutil.copy2(HOSTED / "static_bootstrap.c", archive.parent / "bootstrap.c")
    static["artifact"]["cSources"] = [f"../../{source}" for source in artifact["cSources"]] + ["bootstrap.c"]
    static["artifact"]["includeDirs"] = ["../../include"]
    static["artifact"]["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    static["links"] = [f"./{archive.name}"]
    static["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"], "sha256": sha256(archive)}
    variant = archive.parent / MANIFEST
    write_text(variant, json.dumps(static, indent=2) + "\n")
    artifact["cSources"].append("native/host_bootstrap.c")
    artifact["runtimeSymbols"] = ["xl6HostXrtResolveV1"]
    shutil.copy2(HOSTED / "bootstrap.c", package / "native/host_bootstrap.c")
    manifest["links"] = manifest["loadlibs"] = [image.relative_to(package).as_posix()]
    manifest["native"] = {"linkage": "dynamic", "singleton": True, "platform": platform,
                          "version": manifest["version"], "loadName": image.name, "sha256": sha256(image),
                          "variants": {"static": variant.relative_to(package).as_posix()}}
    entry.unlink()
    write_text(manifest_path, json.dumps(manifest, indent=2) + "\n")
    if tuple(map(sha256, (xrt, vendor, declarations))) != (sdk_sha, source_sha, declarations_sha):
        raise ValueError("a pinned input changed during xws staging")
    return {"platform": platform, "compiler": run(["gcc", "--version"], out, env).splitlines()[0],
            "sdkSha256": sdk_sha, "sourceSha256": source_sha, "declarationSha256": declarations_sha,
            "api": dict(sorted(surface.items())), "exports": exports, "residentImports": sorted(imports),
            "imageSha256": sha256(image), "archiveSha256": sha256(archive),
            "manifestSha256": sha256(manifest_path), "variantManifestSha256": sha256(variant)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", required=True, type=Path)
    parser.add_argument("--package-root", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    root, out = args.package_root.resolve(), args.out.resolve()
    target = root / "xws"
    if not root.is_dir() or out.exists() or target.exists() or target.is_symlink() or out.is_relative_to(target):
        parser.error("use a fresh xws package slot and native build directory")
    try:
        with TemporaryDirectory(prefix=".xws-native-", dir=root) as scratch:
            candidate = stage("xws", Path(scratch))
            report = build(candidate, args.sdk.resolve(), out)
            if target.exists() or target.is_symlink():
                raise FileExistsError(target)
            candidate.rename(target)
        write_text(out / "build.json", json.dumps(report, indent=2) + "\n")
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        parser.exit(1, f"xws staging failed: {error}\n")
    print(out / "build.json")


if __name__ == "__main__":
    main()
