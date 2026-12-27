"""Stage xhttp-server with its matched xhttp provider and resident XRT."""

import argparse
from copy import deepcopy
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory

from check_xhttp_server_surface import constant_probe
from check_xjwt import ROOT, binary_imports, run, sha256
from xrt_native_archive import native_archive
from stage_xhttp_client_native import dependency
from stage_xjwt_dynamic import exports_from_binary, write_text, xrt_imports
from xrt_gcov import add_gcov_option, compile_flags, link_flags
from stage_xrt_source_package import stage, tls_server_role_header


NAME = "xhttp-server"
MANIFEST = "xlang.package.json"
HOSTED = ROOT / "lib/bindings/xhttp-server/hosted"
BASELINE = ROOT / "dev/release-materials/provenance/xrt-xhttp-server-native-preflight-20261206.json"


def server_baseline():
    """Read the same interface list at bundle preflight and in the native builder."""
    try:
        raw = BASELINE.read_bytes()
        data = json.loads(raw)
    except (OSError, ValueError) as error:
        raise ValueError(f"cannot read xhttp-server native preflight {BASELINE}: {error}") from error
    if (not isinstance(data, dict) or data.get("product") != NAME
            or data.get("format") != "xrt-xlang-extension-native-preflight-1"
            or data.get("status") != "native-object-qualified"):
        raise ValueError(f"unexpected xhttp-server native preflight {BASELINE}")
    api, imports = data.get("api"), data.get("matchedXhttpImports")
    if (not isinstance(api, dict) or not api or not isinstance(imports, list) or not imports
            or not all(isinstance(key, str) and re.fullmatch(r"xrt\w+", key) for key in (*api, *imports))
            or len(imports) != len(set(imports))):
        raise ValueError(f"invalid xhttp-server native symbol lists in {BASELINE}")
    return data, hashlib.sha256(raw).hexdigest()


def build(package, sdk, root, out, *, gcov=False):
    out.mkdir(parents=True)
    manifest_path = package / MANIFEST
    manifest = json.loads(manifest_path.read_bytes())
    artifact = manifest["artifact"]
    requirements, = manifest["dependencies"]
    windows = os.name == "nt"
    platform = "win_x64" if windows else "linux_x64"
    env = dict(os.environ)
    baseline, baseline_sha = server_baseline()
    xrt = sdk / "xrt.h"
    vendor = package / "vendor/xhttp-server.h"
    sdk_sha, server_sha = sha256(xrt), sha256(vendor)
    role_header = package / "include/xhttp_service_tls_role.h"
    role_declarations, role_inputs = tls_server_role_header(sdk, "XL6_XHTTP_SERVICE_TLS_ROLE_H")
    if role_header.read_text(encoding="utf-8") != role_declarations:
        raise ValueError("xhttp-server TLS role declarations differ from the matched SDK")
    peer = dependency(root, requirements, platform, sdk_sha, consumer=NAME)
    modules = dict.fromkeys([*peer["modules"], *artifact["xrtModules"]])
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections"]
    if not windows:
        flags.append("-fPIC")
    includes = [sdk, peer["include"], package / "include", package / "native", out]
    flags += [*(f"-D{module}" for module in modules), *(arg for include in includes for arg in ("-I", include))]
    language = "\n".join((package / file).read_text(encoding="utf-8") for file in artifact["xlSources"])
    constants = out / "server_constants.c"
    write_text(constants, constant_probe(language))
    probes = {"constantsAbiSha256": constants,
              "routerTlsAbiSha256": HOSTED.parent / "test/router_tls_abi.c",
              "routeEventsAbiSha256": HOSTED.parent / "test/route_events_abi.c"}
    checksums = {name: sha256(path) for name, path in probes.items()}
    run(["gcc", *flags, "-fsyntax-only", *probes.values()], out, env)
    if any(sha256(path) != checksums[name] for name, path in probes.items()):
        raise ValueError("xhttp-server router ABI contract changed during staging")
    entry = package / "native/xhttp_server.c"
    direct = out / "service-direct.o"
    run(["gcc", *flags, "-c", entry, "-o", direct], out, env)
    symbols = run(["nm", "-g", "--defined-only", direct], out, env)
    native = set(re.findall(r"^\w+\s+T\s+(xrt\w+)$", symbols, re.M))
    if native != set(baseline["api"]):
        raise ValueError(f"unexpected native surface: {sorted(native ^ set(baseline['api']))}")
    imports = set(xrt_imports(direct, out, env))
    peer_imports = imports.intersection(exports_from_binary(peer["artifacts"]["dynamic"], out, env))
    resident = imports - peer_imports
    allowed = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$",
        (ROOT / "src/runtime/xl6_host_xrt_symbols.h").read_text(encoding="utf-8"), re.M))
    if resident - allowed:
        raise ValueError(f"unavailable resident functions: {sorted(resident - allowed)}")
    if peer_imports != set(baseline["matchedXhttpImports"]):
        raise ValueError("xhttp-server requires its matched xhttp dependency surface")

    write_text(out / "xhttp_service_slots.inc", "".join(f"XHTTP_SERVICE_HOST_SLOT({name})\n" for name in sorted(imports)))
    write_text(out / "xhttp_service_redirects.h",
               "".join(f"#undef {name}\n#define {name} (*host_{name})\n" for name in sorted(imports)))
    write_text(package / "include/xhttp_service_dependency_slots.inc",
               "".join(f"XHTTP_SERVICE_DEPENDENCY({name})\n" for name in sorted(peer_imports)))
    write_text(package / "include/xhttp_service_host_sha.h",
               f'#define XL6_XHTTP_SERVICE_XRT_SHA256 "{sdk_sha}"\n'
               f'#define XL6_XHTTP_SERVICE_HTTP_SHA256 "{peer["sourceSha256"]}"\n'
               f'#define XL6_XHTTP_SERVICE_SHA256 "{server_sha}"\n')
    shutil.copy2(HOSTED / "contract.h", package / "include/xhttp_service_host.h")
    hosted = out / "service-hosted.o"
    run(["gcc", *flags, *compile_flags(gcov), "-c", HOSTED / "provider.c", "-o", hosted], out, env)
    if remaining := xrt_imports(hosted, out, env):
        raise ValueError(f"hosted object still imports XRT: {remaining}")
    image = package / "native" / ("xhttp_server_native.dll" if windows else "libxhttp_server_native.so")
    exports = sorted(native | {"xl6XhttpServiceNativeBindV1"})
    if windows:
        table = out / "xhttp-server.def"
        write_text(table, f"LIBRARY {image.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in exports))
        link = [table, "-Wl,--exclude-all-symbols", "-lm"]
    else:
        table = out / "xhttp-server.map"
        write_text(table, "{\n    global:\n" + "".join(f"        {name};\n" for name in exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{image.name}", f"-Wl,--version-script={table}", "-Wl,-z,defs", "-lm"]
    run(["gcc", *link_flags(gcov), "-shared", hosted, *link, "-o", image], out, env)
    if exports_from_binary(image, out, env) != exports or peer["artifacts"]["dynamic"].name in binary_imports(image, out, env, run):
        raise ValueError("xhttp-server shared provider has unexpected exports or imports")

    artifact["cSources"].remove("native/xhttp_server.c")
    artifact["xlSources"].append("src/host_bootstrap.xl")
    shutil.copy2(HOSTED / "bootstrap.xl", package / "src/host_bootstrap.xl")
    static = deepcopy(manifest)
    archive = package / "native/static/libxhttp_server_native.a"
    archive.parent.mkdir()
    native_archive(out, env, archive, direct)
    shutil.copy2(HOSTED / "static_bootstrap.c", archive.parent / "bootstrap.c")
    static["artifact"]["cSources"] = [f"../../{source}" for source in artifact["cSources"]] + ["bootstrap.c"]
    static["artifact"]["includeDirs"] = ["../../include"]
    static["artifact"]["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    static["links"] = [f"./{archive.name}"]
    static["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"], "sha256": sha256(archive)}
    variant = archive.parent / MANIFEST
    write_text(variant, json.dumps(static, indent=2) + "\n")
    artifact["cSources"].append("native/host_bootstrap.c")
    artifact["runtimeSymbols"].append("xl6HostXrtResolveV1")
    shutil.copy2(HOSTED / "bootstrap.c", package / "native/host_bootstrap.c")
    manifest["links"] = manifest["loadlibs"] = [image.relative_to(package).as_posix()]
    manifest["native"] = {"linkage": "dynamic", "singleton": True, "platform": platform,
                          "version": manifest["version"], "loadName": image.name, "sha256": sha256(image),
                          "variants": {"static": variant.relative_to(package).as_posix()}}
    entry.unlink()
    write_text(manifest_path, json.dumps(manifest, indent=2) + "\n")
    if sha256(BASELINE) != baseline_sha:
        raise ValueError("xhttp-server native preflight changed during staging")
    if (sha256(xrt), sha256(vendor)) != (sdk_sha, server_sha) or dependency(
            root, requirements, platform, sdk_sha, consumer=NAME) != peer:
        raise ValueError("a pinned input changed during xhttp-server staging")
    return {"platform": platform, "compiler": run(["gcc", "--version"], out, env).splitlines()[0],
            "preflightSha256": baseline_sha,
            "sdkSha256": sdk_sha, "sourceSha256": server_sha, "exports": exports, **checksums,
            "residentImports": sorted(resident), "dependencyImports": {"xhttp": sorted(peer_imports)},
            "dependencySha256": {"xhttp": {"source": peer["sourceSha256"], **peer["hashes"]}},
            "sdkTlsServerRole": {"inputSha256": role_inputs, "headerSha256": sha256(role_header)},
            "imageSha256": sha256(image), "archiveSha256": sha256(archive),
            "manifestSha256": sha256(manifest_path), "variantManifestSha256": sha256(variant)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", required=True, type=Path)
    parser.add_argument("--package-root", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    add_gcov_option(parser)
    args = parser.parse_args()
    root, out = args.package_root.resolve(), args.out.resolve()
    target = root / NAME
    if not root.is_dir() or out.exists() or target.exists() or target.is_symlink() or out.is_relative_to(target):
        parser.error("use a fresh package slot and native build directory with xhttp already staged")
    try:
        with TemporaryDirectory(prefix=".xhttp-server-native-", dir=root) as scratch:
            candidate = stage(NAME, Path(scratch))
            report = build(candidate, args.sdk.resolve(), root, out, gcov=args.gcov)
            if args.gcov:
                report["gcov"] = True
            if target.exists() or target.is_symlink():
                raise FileExistsError(target)
            candidate.rename(target)
        write_text(out / "build.json", json.dumps(report, indent=2) + "\n")
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        parser.exit(1, f"xhttp-server staging failed: {error}\n")
    print(out / "build.json")


if __name__ == "__main__":
    main()
