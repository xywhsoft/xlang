"""Build xhttp-policy against the matched xhttp native package and resident XRT."""

import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory

from check_xjwt import ROOT, binary_imports, run, sha256
from xrt_native_archive import native_archive
from stage_xjwt_dynamic import exports_from_binary, write_text, xrt_imports
from xrt_gcov import add_gcov_option, compile_flags, link_flags
from stage_xrt_source_package import stage


HOSTED = ROOT / "lib/bindings/xhttp-policy/hosted"
MANIFEST = "xlang.package.json"
EXPORTS = {
    "xrtHttpRedirectConfigInit", "xrtHttpRedirectRequest", "xrtHttpRedirectStatus",
    "xrtHttpRetryBackoff", "xrtHttpRetryStatusDefault",
    "xrtCookieJarConfigInit", "xrtCookieJarCreate", "xrtCookieJarCreateOwned", "xrtCookieJarRetain", "xrtCookieJarRelease",
    "xrtCookieJarClear", "xrtCookieJarCount", "xrtCookieJarPurge", "xrtCookieJarSet", "xrtCookieJarStore",
    "xrtCookieJarStoreUrl", "xrtCookieJarWrite", "xrtCookieJarBuild", "xrtCookieJarWriteUrl", "xrtCookieJarBuildUrl",
    "xrtCookieJarSnapshot", "xrtCookieSnapshotDestroy", "xrtCookieSnapshotCount", "xrtCookieSnapshotAt",
    "xrtCookieJarStoreHeaders", "xrtCookieJarApply",
    "xrtHttpCacheMethodDefault", "xrtHttpCacheStatusHeuristic", "xrtHttpCacheStoreInputInit",
    "xrtHttpCacheStorePlan", "xrtHttpCacheUseInputInit", "xrtHttpCacheUsePlan",
    "xrtHttpCacheEntryValid", "xrtHttpCacheValidatePlan", "xrtHttpCacheValidateETagsWrite",
    "xrtHttpCacheIfRangePlan", "xrtHttpCachePreconditionsEvaluate", "xrtHttpCacheValidateResult",
    "xrtHttpCache304Select", "xrtHttpCacheHeadPlan", "xrtHttpCacheFieldUpdate", "xrtHttpCacheFieldStore",
    "xrtHttpCacheInvalidationCursorInit", "xrtHttpCacheInvalidationNext", "xrtHttpCacheInvalidationWrite",
    "xrtHttpCacheFragmentInputInit", "xrtHttpCacheFragmentPlan", "xrtHttpCacheFragmentValid",
    "xrtHttpCacheFragmentComplete", "xrtHttpCacheCoverageValid", "xrtHttpCacheCoverageCovers",
    "xrtHttpCacheMissingCursorInit", "xrtHttpCacheMissingNext", "xrtHttpCacheCombinePlan",
    "xrtHttpCacheConfigInit", "xrtHttpCacheKeyInit", "xrtHttpCacheRecordInputInit",
    "xrtHttpCacheRecordCreate", "xrtHttpCacheRecordRetain", "xrtHttpCacheRecordRelease",
    "xrtHttpCacheRecordKey", "xrtHttpCacheRecordVersion", "xrtHttpCacheRecordStatus",
    "xrtHttpCacheRecordFlags", "xrtHttpCacheRecordReason", "xrtHttpCacheRecordFieldCount",
    "xrtHttpCacheRecordFieldAt", "xrtHttpCacheRecordField", "xrtHttpCacheRecordTrailerCount",
    "xrtHttpCacheRecordTrailerAt", "xrtHttpCacheRecordPartCount", "xrtHttpCacheRecordPartAt",
    "xrtHttpCacheRecordBodyBytes", "xrtHttpCacheRecordLength", "xrtHttpCacheRecordResponseTime",
    "xrtHttpCacheRecordRequestClock", "xrtHttpCacheRecordResponseClock", "xrtHttpCacheRecordCharge",
    "xrtHttpCacheRecordVaryCount", "xrtHttpCacheRecordVaryAt", "xrtHttpCacheRecordMatches",
    "xrtHttpCacheRecordEntry", "xrtHttpCacheCreate", "xrtHttpCacheOpen",
    "xrtHttpCacheRetain", "xrtHttpCacheRelease", "xrtHttpCacheGet",
    "xrtHttpCachePut", "xrtHttpCacheInsert", "xrtHttpCacheReplace",
    "xrtHttpCacheRemoveRecord", "xrtHttpCacheRemove", "xrtHttpCacheRemoveURI",
    "xrtHttpCacheClear", "xrtHttpCacheStats",
    "xrtHttp1RequestPrepareDigest", "xrtHttp1RequestPrepareProxyDigest",
    "xrtHttpDigestChallengeChoose", "xrtHttpDigestClientAuth",
    "xrtHttpDigestEqual", "xrtHttpDigestExchangeAuth",
    "xrtHttpDigestExchangeProof", "xrtHttpDigestExchangeRelease",
    "xrtHttpDigestExchangeRetain", "xrtHttpDigestHash",
    "xrtHttpDigestInfoVerify", "xrtHttpDigestNonceCreate",
    "xrtHttpDigestNonceVerify", "xrtHttpDigestNonceWrite",
    "xrtHttpDigestPolicyInit", "xrtHttpDigestProofVerify",
    "xrtHttpDigestReplayCheck", "xrtHttpDigestReplayCheckKey",
    "xrtHttpDigestReplayClear", "xrtHttpDigestReplayConfigInit",
    "xrtHttpDigestReplayCreate", "xrtHttpDigestReplayDestroy",
    "xrtHttpDigestReplayKey", "xrtHttpDigestReplayPurge",
    "xrtHttpDigestReplayStats", "xrtHttpDigestRequest",
    "xrtHttpDigestRspAuth", "xrtHttpDigestSecret",
    "xrtHttpDigestSessionAccept", "xrtHttpDigestSessionAuthorize",
    "xrtHttpDigestSessionCreate", "xrtHttpDigestSessionRelease",
    "xrtHttpDigestSessionRetain", "xrtHttpDigestSessionUpdate",
    "xrtHttpDigestUserHash", "xrtHttpDigestVerify",
    "xrtHttpResponseDigestChallengeChoose", "xrtHttpResponseDigestSessionAccept",
    "xrtHttpResponseProxyDigestChallengeChoose", "xrtHttpResponseProxyDigestSessionAccept",
}


def dependency(root, manifest, sdk_sha, platform):
    path = root / MANIFEST
    selected = json.loads(path.read_bytes())
    if any(selected.get(key) != manifest[key] for key in ("name", "version", "abiVersion")):
        raise ValueError("xhttp-policy requires a matching xhttp package")
    native = selected["native"]
    if native["platform"] != platform or native["linkage"] != "dynamic":
        raise ValueError("stage xhttp with its static and dynamic variants first")
    image = (root / selected["links"][0]).resolve()
    if not image.is_relative_to(root) or image.name != native["loadName"] or sha256(image) != native["sha256"]:
        raise ValueError("the linked xhttp shared image differs from its manifest")
    variant_path = (root / native["variants"]["static"]).resolve()
    if not variant_path.is_relative_to(root):
        raise ValueError("the linked xhttp variant is outside its package")
    variant = json.loads(variant_path.read_bytes())
    archive = (variant_path.parent / variant["links"][0]).resolve()
    if not archive.is_relative_to(root) or variant["native"]["linkage"] != "static" or (
        variant["native"]["platform"] != platform or sha256(archive) != variant["native"]["sha256"]
    ):
        raise ValueError("the linked xhttp static archive differs from its manifest")
    vendor = sha256(root / "vendor/xhttp.h")
    host_hashes = (root / "include/xhttp_host_sha.h").read_text(encoding="utf-8")
    if f'XHTTP_HOST_XRT_SHA256 "{sdk_sha}"' not in host_hashes or (
        f'XHTTP_HOST_XHTTP_SHA256 "{vendor}"' not in host_hashes
    ):
        raise ValueError("xhttp was built with different public headers or XRT SDK")
    return image, archive, vendor, selected["artifact"]["xrtModules"], native["sha256"], variant["native"]["sha256"]


def build(package, sdk, xhttp, out, *, gcov=False):
    out.mkdir(parents=True)
    manifest_path = package / MANIFEST
    manifest = json.loads(manifest_path.read_bytes())
    artifact = manifest["artifact"]
    windows = os.name == "nt"
    platform = "win_x64" if windows else "linux_x64"
    env = dict(os.environ)
    policy_sha = sha256(package / "vendor/xhttp-policy.h")
    sdk_sha = sha256(sdk / "xrt.h")
    peer, peer_archive, peer_sha, peer_modules, peer_image_sha, peer_archive_sha = dependency(
        xhttp, manifest["dependencies"][0], sdk_sha, platform
    )
    required = {"XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CRYPTO_SHA512_256"}
    if not required.issubset(peer_modules):
        raise ValueError("restage xhttp with the SHA-2 capabilities required by xhttp-policy")
    modules = dict.fromkeys([*peer_modules, *artifact["xrtModules"]])
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections"]
    if not windows:
        flags.append("-fPIC")
    flags += [*(f"-D{name}" for name in modules), "-I", sdk, "-I", xhttp / "include",
              "-I", package / "include", "-I", package / "native", "-I", out]
    entry = package / "native/xhttp_policy.c"
    direct = out / "xhttp-policy-direct.o"
    run(["gcc", *flags, "-c", entry, "-o", direct], out, env)
    defined = run(["nm", "-g", "--defined-only", direct], out, env)
    if set(re.findall(r"^\w+\s+T\s+(xrt\w+)$", defined, re.M)) != EXPORTS:
        raise ValueError("xhttp-policy exports differ from the selected upstream functions")
    host_symbols = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$",
                                  (ROOT / "src/runtime/xl6_host_xrt_symbols.h").read_text(encoding="utf-8"), re.M))
    imports = set(xrt_imports(direct, out, env))
    resident = sorted(imports & host_symbols)
    from_peer = sorted(imports - host_symbols)
    peer_exports = set(exports_from_binary(peer, out, env))
    if set(from_peer) - peer_exports or "xrtHttpRequestClone" not in from_peer or "xrtFree" not in resident:
        raise ValueError("xhttp-policy requires missing xhttp exports or lost the resident allocator")
    slots = sorted(imports)
    write_text(out / "xhttp_policy_slots.inc", "".join(f"XHTTP_POLICY_HOST_SLOT({name})\n" for name in slots))
    write_text(out / "xhttp_policy_redirects.h",
               "".join(f"#undef {name}\n#define {name} (*host_{name})\n" for name in slots))
    write_text(package / "include/xhttp_policy_dependency_slots.inc",
               "".join(f"XHTTP_POLICY_DEPENDENCY({name})\n" for name in from_peer))
    write_text(package / "include/xhttp_policy_host_sha.h",
               f'#define XHTTP_POLICY_XRT_SHA256 "{sdk_sha}"\n'
               f'#define XHTTP_POLICY_XHTTP_SHA256 "{peer_sha}"\n'
               f'#define XHTTP_POLICY_SHA256 "{policy_sha}"\n')
    shutil.copy2(HOSTED / "contract.h", package / "include/xhttp_policy_host.h")
    hosted = out / "xhttp-policy-hosted.o"
    run(["gcc", *flags, *compile_flags(gcov), "-c", HOSTED / "provider.c", "-o", hosted], out, env)
    if xrt_imports(hosted, out, env):
        raise ValueError("xhttp-policy dynamic object must use the consumer's XRT and xhttp functions")
    image = package / "native" / ("xhttp_policy_native.dll" if windows else "libxhttp_policy_native.so")
    exports = sorted(EXPORTS | {"xl6XhttpPolicyNativeBindV1"})
    if windows:
        table = out / "xhttp-policy.def"
        write_text(table, f"LIBRARY {image.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in exports))
        link = [table, "-Wl,--exclude-all-symbols"]
    else:
        table = out / "xhttp-policy.map"
        write_text(table, "{\n    global:\n" + "".join(f"        {name};\n" for name in exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{image.name}", f"-Wl,--version-script={table}", "-Wl,-z,defs"]
    run(["gcc", *link_flags(gcov), "-shared", hosted, *link, "-o", image], out, env)
    if exports_from_binary(image, out, env) != exports or peer.name in binary_imports(image, out, env, run):
        raise ValueError("xhttp-policy shared image does not have the required native ABI")

    artifact["cSources"].remove("native/xhttp_policy.c")
    artifact["xlSources"].append("src/host_bootstrap.xl")
    shutil.copy2(HOSTED / "bootstrap.xl", package / "src/host_bootstrap.xl")
    static = deepcopy(manifest)
    static_dir = package / "native/static"
    static_dir.mkdir()
    archive = static_dir / "libxhttp_policy_native.a"
    native_archive(out, env, archive, direct)
    shutil.copy2(HOSTED / "static_bootstrap.c", static_dir / "bootstrap.c")
    static["artifact"]["cSources"] = [f"../../{path}" for path in artifact["cSources"]] + ["bootstrap.c"]
    static["artifact"]["includeDirs"] = ["../../include"]
    static["artifact"]["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    static["links"] = [f"./{archive.name}"]
    static["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"], "sha256": sha256(archive)}
    variant = static_dir / MANIFEST
    write_text(variant, json.dumps(static, indent=2) + "\n")
    artifact["cSources"].append("native/host_bootstrap.c")
    artifact["runtimeSymbols"] = ["xl6HostXrtResolveV1"]
    shutil.copy2(HOSTED / "bootstrap.c", package / "native/host_bootstrap.c")
    manifest["loadlibs"] = manifest["links"] = [image.relative_to(package).as_posix()]
    manifest["native"] = {
        "linkage": "dynamic", "singleton": True, "platform": platform, "version": manifest["version"],
        "loadName": image.name, "sha256": sha256(image),
        "variants": {"static": variant.relative_to(package).as_posix()},
    }
    entry.unlink()
    write_text(manifest_path, json.dumps(manifest, indent=2) + "\n")
    if (sdk_sha, policy_sha, peer_sha, peer_image_sha, peer_archive_sha) != (
        sha256(sdk / "xrt.h"), sha256(package / "vendor/xhttp-policy.h"), sha256(xhttp / "vendor/xhttp.h"),
        sha256(peer), sha256(peer_archive)
    ):
        raise ValueError("an xhttp-policy native input changed during artifact construction")
    return {
        "platform": platform, "compiler": run(["gcc", "--version"], out, env).splitlines()[0],
        "sdkSha256": sdk_sha, "policySha256": policy_sha, "xhttpSha256": peer_sha,
        "exports": exports, "residentImports": resident, "xhttpImports": from_peer,
        "xhttpSharedImageSha256": peer_image_sha, "xhttpArchiveSha256": peer_archive_sha,
        "imageSha256": sha256(image), "archiveSha256": sha256(archive),
        "manifestSha256": sha256(manifest_path), "variantManifestSha256": sha256(variant),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--package-root", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    add_gcov_option(parser)
    args = parser.parse_args()
    root, out = args.package_root.resolve(), args.out.resolve()
    target = root / "xhttp-policy"
    if target.exists() or target.is_symlink() or out.exists() or out.is_relative_to(target):
        parser.error("use a fresh package slot and an external native build directory")
    try:
        with TemporaryDirectory(prefix=".xhttp-policy-native-", dir=root) as scratch:
            candidate = stage("xhttp-policy", Path(scratch))
            report = build(candidate, args.sdk.resolve(), root / "xhttp", out, gcov=args.gcov)
            if args.gcov:
                report["gcov"] = True
            if target.exists() or target.is_symlink():
                raise FileExistsError(target)
            candidate.rename(target)
        write_text(out / "build.json", json.dumps(report, indent=2) + "\n")
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        parser.exit(1, f"xhttp-policy native staging failed: {error}\n")
    print(out / "build.json")


if __name__ == "__main__":
    main()
