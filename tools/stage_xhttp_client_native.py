"""Stage xhttp-client with matched xhttp, xhttp-policy and resident XRT."""

import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory

from check_xhttp_policy import artifacts
from check_xjwt import ROOT, binary_imports, run, sha256
from xrt_native_archive import native_archive
from stage_xjwt_dynamic import exports_from_binary, write_text, xrt_imports
from xrt_gcov import add_gcov_option, compile_flags, link_flags
from stage_xrt_source_package import stage


HOSTED = ROOT / "lib/bindings/xhttp-client/hosted"
MANIFEST = "xlang.package.json"
EXPORTS = {
    "xrtHttp1CallCancel", "xrtHttp1CallConfigInit", "xrtHttp1CallDestroy", "xrtHttp1CallError",
    "xrtHttp1CallEventsInit", "xrtHttp1CallPause", "xrtHttp1CallPaused", "xrtHttp1CallRef",
    "xrtHttp1CallResume", "xrtHttp1CallState", "xrtHttp1CallTcp", "xrtHttp1CallTls",
    "xrtHttpCallCancel", "xrtHttpCallDestroy", "xrtHttpCallError", "xrtHttpCallInfo",
    "xrtHttpCallOptionsInit", "xrtHttpCallPause", "xrtHttpCallPaused", "xrtHttpCallRef",
    "xrtHttpCallRequestClone", "xrtHttpCallResume", "xrtHttpCallState", "xrtHttpCallWorker",
    "xrtHttpClientAbort", "xrtHttpClientCloseIdle", "xrtHttpClientConfigInit", "xrtHttpClientCreate",
    "xrtHttpClientCache", "xrtHttpClientCacheConfigInit", "xrtHttpClientCacheOptionsInit",
    "xrtHttpClientCookieJar", "xrtHttpClientCreateTls", "xrtHttpClientProxy",
    "xrtHttpClientResumeClear", "xrtHttpClientResumeStats",
    "xrtHttpClientCreateWithResolver", "xrtHttpClientDestroy", "xrtHttpClientDo", "xrtHttpClientDoAsync",
    "xrtHttpClientDoSync", "xrtHttpClientDrain", "xrtHttpClientEngine",
    "xrtHttpClientGet", "xrtHttpClientGetAsync", "xrtHttpClientGetSync",
    "xrtHttpClientPoolConfigInit", "xrtHttpClientPost", "xrtHttpClientPostAsync", "xrtHttpClientPostSync",
    "xrtHttpClientRef", "xrtHttpClientSendBytes", "xrtHttpClientSendBytesAsync", "xrtHttpClientSendBytesSync",
    "xrtHttpClientState", "xrtHttpClientStats", "xrtHttpClientWaitAsync", "xrtHttpCookieOptionsInit",
    "xrtHttpDecompressConfigInit", "xrtHttpProxyOptionsInit", "xrtHttpResumeConfigInit",
    "xrtHttpResultBuffered", "xrtHttpResultDestroy", "xrtHttpResultInfo", "xrtHttpResultRedirects",
    "xrtHttpResultRef", "xrtHttpResultResponse", "xrtHttpResultTakeResponse", "xrtHttpResultTakeTcp",
    "xrtHttpResultTakeTls", "xrtHttpResultTcp", "xrtHttpResultTls", "xrtHttpResultUpgraded",
    "xrtHttpRetryConfigInit", "xrtHttpRetryOptionsInit",
    "xrtHttpSseClientClose", "xrtHttpSseClientConfigInit", "xrtHttpSseClientDestroy", "xrtHttpSseClientError",
    "xrtHttpSseClientInfo", "xrtHttpSseClientPause", "xrtHttpSseClientPaused", "xrtHttpSseClientRef",
    "xrtHttpSseClientResume", "xrtHttpSseClientState", "xrtHttpSseConnect", "xrtHttpSseConnectRequest",
}


def dependency(root, expected, platform, sdk_sha, consumer="xhttp-client"):
    name = expected["name"]
    package = root / name
    manifest = json.loads((package / MANIFEST).read_bytes())
    if any(manifest[key] != value for key, value in expected.items()):
        raise ValueError(f"{consumer} requires a matching {name} package")
    native = manifest["native"]
    if native["platform"] != platform or native["linkage"] != "dynamic":
        raise ValueError(f"stage both native variants of {name} before xhttp-client")
    images = artifacts(package)
    static = json.loads((package / native["variants"]["static"]).read_bytes())["native"]
    if native["loadName"] != images["dynamic"].name or static["platform"] != platform or static["linkage"] != "static":
        raise ValueError(f"incorrect {name} target or linkage")
    vendor = sha256(package / "vendor" / f"{name}.h")
    policy = name == "xhttp-policy"
    host = package / "include" / ("xhttp_policy_host_sha.h" if policy else "xhttp_host_sha.h")
    prefix = "XHTTP_POLICY" if policy else "XHTTP_HOST"
    definitions = host.read_text(encoding="utf-8")
    vendor_symbol = "XHTTP_POLICY_SHA256" if policy else "XHTTP_HOST_XHTTP_SHA256"
    if f'{prefix}_XRT_SHA256 "{sdk_sha}"' not in definitions or f'{vendor_symbol} "{vendor}"' not in definitions:
        raise ValueError(f"{name} was built with different public headers or XRT SDK")
    return {
        "include": package / "include",
        "modules": manifest["artifact"]["xrtModules"],
        "sourceSha256": vendor,
        "hashes": {mode: sha256(path) for mode, path in images.items()},
        "artifacts": images,
    }


def build(package, sdk, dependencies_root, out, *, gcov=False):
    out.mkdir(parents=True)
    manifest_path = package / MANIFEST
    manifest = json.loads(manifest_path.read_bytes())
    artifact = manifest["artifact"]
    windows = os.name == "nt"
    platform = "win_x64" if windows else "linux_x64"
    env = dict(os.environ)
    xrt = sdk / "xrt.h"
    vendor = package / "vendor/xhttp-client.h"
    sdk_sha, client_sha = sha256(xrt), sha256(vendor)
    peers = {row["name"]: dependency(dependencies_root, row, platform, sdk_sha) for row in manifest["dependencies"]}
    http_sha = peers["xhttp"]["sourceSha256"]
    policy_sha = peers["xhttp-policy"]["sourceSha256"]
    policy_definitions = (peers["xhttp-policy"]["include"] / "xhttp_policy_host_sha.h").read_text(encoding="utf-8")
    if f'XHTTP_POLICY_XHTTP_SHA256 "{http_sha}"' not in policy_definitions:
        raise ValueError("xhttp-policy was built with a different xhttp provider")

    modules = dict.fromkeys(module for row in (*peers.values(), {"modules": artifact["xrtModules"]})
                            for module in row["modules"])
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections"]
    if not windows:
        flags.append("-fPIC")
    includes = [sdk, *(row["include"] for row in peers.values()), package / "include", package / "native", out]
    flags += [*(f"-D{module}" for module in modules), *(arg for include in includes for arg in ("-I", include))]
    entry = package / "native/xhttp_client.c"
    direct = out / "xhttp-client-direct.o"
    archive_source = HOSTED / "windows_static_archive.c" if windows else entry
    run(["gcc", *flags, "-c", archive_source, "-o", direct], out, env)
    if windows:
        unresolved = run(["nm", "-u", direct], out, env)
        if "__mingw_snprintf" in unresolved or not re.search(r"\bU\s+xl6XhttpStaticSnprintf$", unresolved, re.M):
            raise ValueError("xhttp-client requires the matched xhttp static formatting boundary")
    symbols = run(["nm", "-g", "--defined-only", direct], out, env)
    actual = set(re.findall(r"^\w+\s+T\s+(xrt\w+)$", symbols, re.M))
    if actual != EXPORTS:
        raise ValueError(f"unexpected upstream functions: {sorted(actual ^ EXPORTS)}")

    imports = set(xrt_imports(direct, out, env))
    peer_symbols = {name: imports.intersection(exports_from_binary(row["artifacts"]["dynamic"], out, env))
                    for name, row in peers.items()}
    peer_imports = set().union(*peer_symbols.values())
    if sum(map(len, peer_symbols.values())) != len(peer_imports):
        raise ValueError("a required symbol is exported by both xhttp-client dependencies")
    resident = imports - peer_imports
    host = (ROOT / "src/runtime/xl6_host_xrt_symbols.h").read_text(encoding="utf-8")
    allowed = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", host, re.M))
    if resident - allowed:
        raise ValueError(f"resident XRT symbols missing: {sorted(resident - allowed)}")
    if "xrtHttp1ExchangeCreate" not in peer_symbols["xhttp"] or "xrtHttpRedirectRequest" not in peer_symbols["xhttp-policy"]:
        raise ValueError("xhttp-client lost the matched exchange or redirect provider")
    if ("xrtHttpRetryAfterFields" not in peer_symbols["xhttp"] or
            not {"xrtHttpRetryBackoff", "xrtHttpRetryStatusDefault"}.issubset(peer_symbols["xhttp-policy"])):
        raise ValueError("xhttp-client lost the matched Retry-After or retry policy provider")
    if not {"xrtHttpSseParserInit", "xrtHttpSseParserRead", "xrtHttpSseResponseCheck"}.issubset(peer_symbols["xhttp"]):
        raise ValueError("xhttp-client lost the matched SSE protocol provider")
    if "xrtHttp1ExchangeOutputWait" not in peer_symbols["xhttp"]:
        raise ValueError("xhttp-client lost the matched asynchronous request exchange")
    if "xrtMalloc" not in resident or "xrtFree" not in resident:
        raise ValueError("xhttp-client lost the resident allocator")

    write_text(out / "xhttp_client_slots.inc", "".join(f"XHTTP_CLIENT_HOST_SLOT({name})\n" for name in sorted(imports)))
    write_text(out / "xhttp_client_redirects.h",
               "".join(f"#undef {name}\n#define {name} (*host_{name})\n" for name in sorted(imports)))
    write_text(package / "include/xhttp_client_dependency_slots.inc",
               "".join(f"XHTTP_CLIENT_DEPENDENCY({name})\n" for name in sorted(peer_imports)))
    write_text(package / "include/xhttp_client_host_sha.h", f'#define XHTTP_CLIENT_HOST_XRT_SHA256 "{sdk_sha}"\n'
               f'#define XHTTP_CLIENT_HOST_XHTTP_SHA256 "{http_sha}"\n'
               f'#define XHTTP_CLIENT_HOST_POLICY_SHA256 "{policy_sha}"\n'
               f'#define XHTTP_CLIENT_HOST_SHA256 "{client_sha}"\n')
    shutil.copy2(HOSTED / "contract.h", package / "include/xhttp_client_host.h")
    hosted = out / "xhttp-client-hosted.o"
    run(["gcc", *flags, *compile_flags(gcov), "-c", HOSTED / "provider.c", "-o", hosted], out, env)
    if missing := xrt_imports(hosted, out, env):
        raise ValueError(f"hosted object still imports XRT directly: {missing}")

    image = package / "native" / ("xhttp_client_native.dll" if windows else "libxhttp_client_native.so")
    exports = sorted(EXPORTS | {"xl6XhttpClientNativeBindV1"})
    if windows:
        table = out / "xhttp-client.def"
        write_text(table, f"LIBRARY {image.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in exports))
        link = [table, "-Wl,--exclude-all-symbols"]
    else:
        table = out / "xhttp-client.map"
        write_text(table, "{\n    global:\n" + "".join(f"        {name};\n" for name in exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{image.name}", f"-Wl,--version-script={table}", "-Wl,-z,defs", "-lm"]
    run(["gcc", *link_flags(gcov), "-shared", hosted, *link, "-o", image], out, env)
    peer_images = {row["artifacts"]["dynamic"].name for row in peers.values()}
    if exports_from_binary(image, out, env) != exports or peer_images.intersection(binary_imports(image, out, env, run)):
        raise ValueError("xhttp-client shared image does not have the required ABI and provider resolution")

    artifact["cSources"].remove("native/xhttp_client.c")
    artifact["xlSources"].append("src/host_bootstrap.xl")
    shutil.copy2(HOSTED / "bootstrap.xl", package / "src/host_bootstrap.xl")
    static = deepcopy(manifest)
    static_dir = package / "native/static"
    static_dir.mkdir()
    archive = static_dir / "libxhttp_client_native.a"
    native_archive(out, env, archive, direct)
    shutil.copy2(HOSTED / "static_bootstrap.c", static_dir / "bootstrap.c")
    static["artifact"]["cSources"] = [f"../../{source}" for source in artifact["cSources"]] + ["bootstrap.c"]
    static["artifact"]["includeDirs"] = ["../../include"]
    static["artifact"]["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    static["links"] = [f"./{archive.name}"]
    static["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"], "sha256": sha256(archive)}
    variant = static_dir / MANIFEST
    write_text(variant, json.dumps(static, indent=2) + "\n")
    artifact["cSources"].append("native/host_bootstrap.c")
    artifact.setdefault("runtimeSymbols", []).append("xl6HostXrtResolveV1")
    shutil.copy2(HOSTED / "bootstrap.c", package / "native/host_bootstrap.c")
    manifest["links"] = manifest["loadlibs"] = [image.relative_to(package).as_posix()]
    manifest["native"] = {"linkage": "dynamic", "singleton": True, "platform": platform,
                          "version": manifest["version"], "loadName": image.name, "sha256": sha256(image),
                          "variants": {"static": variant.relative_to(package).as_posix()}}
    entry.unlink()
    write_text(manifest_path, json.dumps(manifest, indent=2) + "\n")

    if (sdk_sha, client_sha) != (sha256(xrt), sha256(vendor)):
        raise ValueError("a native xhttp-client input changed during artifact construction")
    for row in manifest["dependencies"]:
        name = row["name"]
        if dependency(dependencies_root, row, platform, sdk_sha) != peers[name]:
            raise ValueError(f"the {name} dependency changed during xhttp-client staging")
    return {"platform": platform, "compiler": run(["gcc", "--version"], out, env).splitlines()[0],
            "sdkSha256": sdk_sha, "sourceSha256": client_sha, "exports": exports,
            "residentImports": sorted(resident), "dependencyImports": {name: sorted(items) for name, items in peer_symbols.items()},
            "dependencySha256": {name: {"source": row["sourceSha256"], **row["hashes"]} for name, row in peers.items()},
            "imageSha256": sha256(image), "archiveSha256": sha256(archive),
            "manifestSha256": sha256(manifest_path), "variantManifestSha256": sha256(variant)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--package-root", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    add_gcov_option(parser)
    args = parser.parse_args()
    root, out = args.package_root.resolve(), args.out.resolve()
    target = root / "xhttp-client"
    if target.exists() or target.is_symlink() or out.exists() or out.is_relative_to(target):
        parser.error("use a fresh xhttp-client slot and an external native build directory")
    if not root.is_dir():
        parser.error("stage the xhttp and xhttp-policy dependencies first")
    try:
        with TemporaryDirectory(prefix=".xhttp-client-native-", dir=root) as scratch:
            candidate = stage("xhttp-client", Path(scratch))
            report = build(candidate, args.sdk.resolve(), root, out, gcov=args.gcov)
            if args.gcov:
                report["gcov"] = True
            if target.exists() or target.is_symlink():
                raise FileExistsError(target)
            candidate.rename(target)
        write_text(out / "build.json", json.dumps(report, indent=2) + "\n")
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        parser.exit(1, f"xhttp-client native staging failed: {error}\n")
    print(out / "build.json")


if __name__ == "__main__":
    main()
