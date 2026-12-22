"""Build an xhttp shared provider and static archive against the matched XRT SDK."""

import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory

from check_xjwt import ROOT, run, sha256
from inventory_xrt_extlibs import BASELINE, inventory
from xrt_native_archive import native_archive
from stage_xjwt_dynamic import exports_from_binary, write_text, xrt_imports
from xrt_gcov import add_gcov_option, compile_flags, link_flags
from stage_xrt_source_package import stage


HOSTED = ROOT / "lib/bindings/xhttp/hosted"


def compile_adapters(sdk, out, env, flags, sources):
    """Use the same declarations and XRT feature set as the final compiler."""
    declarations = [sdk / "__xl_runtime" / name for name in ("xrt_decl.h", "xruntime_decl.h")]
    if declarations[0].read_bytes() != (sdk / "xrt_decl.h").read_bytes():
        raise ValueError("xhttp adapters require matching public and private XRT declarations")
    includes = [option for path in declarations for option in ("-include", path)]
    objects = []
    for source in sources:
        obj = out / ("adapter-" + source.stem + ".o")
        if obj in objects:
            raise ValueError(f"duplicate xhttp adapter object: {obj.name}")
        run(["gcc", *flags, "-fno-lto", *includes, "-c", source, "-o", obj], out, env)
        objects.append(obj)
    return objects, {path.name: sha256(path) for path in declarations}


def verify_exports(header, exports):
    """Every public XHTTP function in the pinned amalgamation must be linkable."""
    spec = json.loads(BASELINE.read_bytes())["products"]["xhttp"]
    if sha256(header) != spec["implementationHeader"]["sha256"]:
        raise ValueError("xhttp implementation does not match the pinned upstream header")
    boundary = "#if defined(XHTTP_IMPLEMENTATION) && !defined(XHTTP_IMPLEMENTATION_ONCE)"
    public, marker, _ = header.read_text(encoding="utf8").partition(boundary)
    if not marker:
        raise ValueError("missing xhttp implementation boundary")
    expected = set(inventory(public)["functions"])
    missing, extra = sorted(expected - set(exports)), sorted(set(exports) - expected)
    if len(expected) != 719 or missing or extra:
        raise ValueError(f"unexpected xhttp API surface: {len(exports)} exports, missing {missing}, extra {extra}")


def build(package, sdk, out, *, source_adapters=False, gcov=False):
    out.mkdir(parents=True)
    manifest_path = package / "xlang.package.json"
    manifest = json.loads(manifest_path.read_bytes())
    native = manifest["artifact"]
    xrt = sdk / "xrt.h"
    upstream = package / "vendor/xhttp.h"
    xrt_sha, xhttp_sha = sha256(xrt), sha256(upstream)
    env = dict(os.environ)
    windows = os.name == "nt"
    platform = "win_x64" if windows else "linux_x64"
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections"]
    if not windows:
        flags.append("-fPIC")
    flags += [*(f"-D{name}" for name in native["xrtModules"]), "-I", sdk, "-I", package / "include",
              "-I", package / "native", "-I", out]
    entry = package / "native/xhttp.c"
    direct = out / "xhttp-direct.o"
    direct_source = HOSTED / "windows_static_archive.c" if windows else entry
    run(["gcc", *flags, "-c", direct_source, "-o", direct], out, env)
    if windows:
        unresolved = run(["nm", "-u", direct], out, env)
        if not re.search(r"\bU\s+xl6XhttpStaticSnprintf$", unresolved, re.M) or "__mingw_snprintf" in unresolved:
            raise ValueError("the Windows xhttp archive must use the final compiler's formatting boundary")
    defined = run(["nm", "-g", "--defined-only", direct], out, env)
    exports = sorted(set(re.findall(r"^\w+\s+T\s+(xrt[A-Z]\w+)$", defined, re.M)))
    required_api = {"xrtHttpHeadersGetAll", "xrtHttpAcceptLanguageLookup", "xrtHttpAcceptSelect", "xrtMimeByPath",
                    "xrtHttpBodyNext", "xrtHttpBodyReaderWait", "xrtHttpBodyCompose", "xrtHttpBodyStreamCreate",
                    "xrtHttpBodyStreamWriteTake", "xrtHttpBridgeBodyStreamBuild", "xrtHttpBodyDeflate",
                    "xrtHttpBodyInflate", "xrtHttpBodyDecode", "xrtHttpBodyDecodeFields",
                    "xrtHttpRequestCreate", "xrtHttpRequestClone", "xrtHttpRequestSetQueryParams", "xrtHttpRequestSetForm",
                    "xrtHttpBridgeRequestOutputValid", "xrtHttp1RequestPrepare", "xrtHttp1RequestPlanHead",
                    "xrtHttp1RequestAcceptTrailers", "xrtHttpRequestAddTrailer", "xrtHttpBridge1RequestPrepareField",
                    "xrtHttp1ExchangeCreate", "xrtHttp1ExchangeOutput", "xrtHttp1ExchangeFeed",
                    "xrtHttp1ExchangeOutputWait", "xrtHttp1ExchangeTakeResponse", "xrtHttpResponseTrailerAt",
                    "xrtCookieNext", "xrtSetCookieParse", "xrtHttpResponseSetCookieNext",
                    "xrtHttpCacheDirectiveName", "xrtHttpCacheDirectiveParse", "xrtHttpCacheCursorInit",
                    "xrtHttpCacheNext", "xrtHttpCacheDeltaParse", "xrtHttpCacheDeltaRead",
                    "xrtHttpCacheControlInit", "xrtHttpCacheControlValid", "xrtHttpCacheControlAdd",
                    "xrtHttpCacheControlParse", "xrtHttpCacheTimeInit", "xrtHttpCacheTimeValid",
                    "xrtHttpCacheTimeParse", "xrtHttpCacheCurrentAge", "xrtHttpCacheFreshness",
                    "xrtHttpCacheAgeValid", "xrtHttpCacheFreshnessValid", "xrtHttpCacheFresh",
                    "xrtHttpBridgeCacheTimeAdd", "xrtHttpBridgeCacheTimeSeconds", "xrtHttpVaryCursorInit",
                    "xrtHttpVaryNext", "xrtHttpVaryPlan", "xrtHttpVaryFind", "xrtHttpVaryWrite",
                    "xrtHttpHopFieldKnown", "xrtHttpHopField", "xrtHttpMaxForwardsParse",
                    "xrtHttpMaxForwardsUpdate", "xrtHttpMaxForwardsWrite", "xrtHttpETagParse", "xrtHttpETagNext",
                    "xrtHttpETagStrongEqual", "xrtHttpETagWeakEqual", "xrtHttpETagListStrongHas", "xrtHttpETagListWeakHas",
                    "xrtHttpETagWrite", "xrtHttpETagBuild", "xrtHttpPreconditionsEvaluate", "xrtHttpIfRangeMatch",
                    "xrtHttpBridgeETagParseValue", "xrtHttpBridgeETagValid", "xrtHttpBridgePreconditionInputRead",
                    "xrtHttpOriginCursorInit", "xrtHttpOriginNull", "xrtHttpOriginParse", "xrtHttpOriginFromUrl",
                    "xrtHttpOriginValid", "xrtHttpOriginNext", "xrtHttpOriginFields", "xrtHttpOriginSame",
                    "xrtHttpOriginWrite", "xrtHttpOriginListWrite", "xrtHttpOriginBuild",
                    "xrtHttpBridgeOriginTupleSame", "xrtHttpBridgeOriginValueValid",
                    "xrtHttpRangeParse", "xrtHttpByteRangeNext", "xrtHttpByteRangeCount", "xrtHttpByteRangeResolve",
                    "xrtHttpByteRangesResolve", "xrtHttpRangeWrite", "xrtHttpRangeBuild", "xrtHttpContentRangeParse",
                    "xrtHttpContentRangeWrite", "xrtHttpContentRangeBuild", "xrtHttpRangeMultipartLength",
                    "xrtHttpRangeMultipartHeadWrite", "xrtHttpRangeMultipartEndWrite", "xrtHttpRangeMultipartCloseWrite",
                    "xrtHttpBridgeByteRangeNextValue", "xrtHttpBridgeContentRangeParseValue",
                    "xrtHttpBridgeRangeMultipartLength", "xrtHttpBridgeRangeParseValue",
                    "xrtHttpAuthToken68Valid", "xrtHttpAuthParamNext", "xrtHttpChallengeNext", "xrtHttpAuthCursorInit",
                    "xrtHttpFieldChallengeNext", "xrtHttpAuthParse", "xrtHttpAuthWrite", "xrtHttpAuthBuild",
                    "xrtHttpDigestAlgorithmParse", "xrtHttpDigestAlgorithmName", "xrtHttpDigestSize",
                    "xrtHttpDigestAlgorithmSession", "xrtHttpDigestAlgorithmSupported", "xrtHttpDigestQopParse",
                    "xrtHttpDigestQopName", "xrtHttpBridgeDigestHexValue", "xrtHttpBridgeDigestHexViewValid",
                    "xrtHttpBridgeDigestNonceCountWrite", "xrtHttpExtValueParse", "xrtHttpExtValueRead",
                    "xrtHttpExtValueWrite", "xrtHttpExtValueBuild", "xrtHttpDigestChallengeRead",
                    "xrtHttpDigestChallengeWrite", "xrtHttpDigestAuthRead", "xrtHttpDigestAuthWrite",
                    "xrtHttpDigestInfoRead", "xrtHttpDigestInfoWrite", "xrtHttpBasicRead",
                    "xrtHttpBasicWrite", "xrtHttpBasicChallengeRead", "xrtHttpBasicChallengeWrite",
                    "xrtHttpBearerTokenValid", "xrtHttpBearerRead", "xrtHttpBearerWrite",
                    "xrtHttpBearerChallengeRead", "xrtHttpBearerChallengeWrite",
                    "xrtHttpRequestSetAuth", "xrtHttpRequestSetProxyAuth", "xrtHttpRequestClearAuth",
                    "xrtHttpRequestClearProxyAuth", "xrtHttpRequestSetBasicAuth", "xrtHttpRequestSetProxyBasicAuth",
                    "xrtHttpRequestSetBearerAuth", "xrtHttpRequestSetProxyBearerAuth", "xrtHttpRequestSetDigestAuth",
                    "xrtHttpRequestSetProxyDigestAuth", "xrtHttpResponseChallengeNext",
                    "xrtHttpResponseProxyChallengeNext", "xrtHttpResponseBasicChallengeNext",
                    "xrtHttpResponseProxyBasicChallengeNext", "xrtHttpResponseBearerChallengeNext",
                    "xrtHttpResponseProxyBearerChallengeNext", "xrtHttpResponseDigestChallengeNext",
                    "xrtHttpResponseProxyDigestChallengeNext", "xrtHttpResponseDigestInfo",
                    "xrtHttpResponseProxyDigestInfo", "xrtHttpServerRequestRef", "xrtHttpServerRequestDestroy",
                    "xrtHttpServerRequestParseTarget", "xrtHttpServerRequestAuthority", "xrtHttpServerRequestBody",
                    "xrtHttpServerRequestHeaderData", "xrtHttpServerRequestTrailerData", "xrtHttpReplyConfigInit",
                    "xrtHttpReplyCreateWithConfig", "xrtHttpReplyClone", "xrtHttpReplyEditHeaders",
                    "xrtHttpReplyEditTrailers", "xrtHttpReplySetBytes", "xrtHttp1ServerExchangeCreate",
                    "xrtHttp1ServerExchangeFeed", "xrtHttp1ServerExchangeNext", "xrtHttp1ServerExchangeRequest",
                    "xrtHttp1ServerResponseInform", "xrtHttp1ServerResponsePrepare", "xrtHttp1ServerResponseCreate",
                    "xrtHttp1ServerResponseOutput", "xrtHttp1ServerResponseOutputConsume", "xrtHttp1ServerResponseWait",
                    "xrtHttpBridge1ServerResponsePrepareSource", "xrtHttpBridgeServerWireBody", "xrtHttpBridgeServerWireChunks",
                    "xrtHttpServerRequestAuth", "xrtHttpServerRequestProxyAuth", "xrtHttpServerRequestBasicAuth",
                    "xrtHttpServerRequestProxyBasicAuth", "xrtHttpServerRequestBearerAuth",
                    "xrtHttpServerRequestProxyBearerAuth", "xrtHttpServerRequestDigestAuth",
                    "xrtHttpServerRequestProxyDigestAuth", "xrtHttpReplyAddChallenge", "xrtHttpReplyAddProxyChallenge",
                    "xrtHttpReplyAddBasicChallenge", "xrtHttpReplyAddProxyBasicChallenge", "xrtHttpReplyAddBearerChallenge",
                    "xrtHttpReplyAddProxyBearerChallenge", "xrtHttpReplyAddDigestChallenge",
                    "xrtHttpReplyAddProxyDigestChallenge", "xrtHttpReplySetDigestInfo", "xrtHttpReplySetProxyDigestInfo",
                    "xrtHttpServerRequestQueryParams", "xrtHttpServerRequestForm", "xrtHttpServerRequestCookies",
                    "xrtHttpServerRequestCookie", "xrtHttpServerRequestContentType",
                    "xrtFormDataAppendBody", "xrtFormDataAppendBytes", "xrtFormDataAppendText",
                    "xrtFormDataAt", "xrtFormDataBody", "xrtFormDataBodyRandom",
                    "xrtFormDataClear", "xrtFormDataClone", "xrtFormDataConfigInit",
                    "xrtFormDataCount", "xrtFormDataCountName", "xrtFormDataCreate",
                    "xrtFormDataDestroy", "xrtFormDataFind", "xrtFormDataGet",
                    "xrtFormDataHas", "xrtFormDataMetadata", "xrtFormDataParse",
                    "xrtFormDataParseContentType", "xrtFormDataRemove", "xrtFormDataReserve",
                    "xrtFormDataSetBody", "xrtFormDataSetBytes", "xrtFormDataSetText",
                    "xrtHttpContentDispositionBuild", "xrtHttpContentDispositionFileNameBuild", "xrtHttpContentDispositionFileNameWrite",
                    "xrtHttpContentDispositionParam", "xrtHttpContentDispositionParse", "xrtHttpContentDispositionWrite",
                    "xrtHttpRequestSetFormData", "xrtHttpRequestSetFormDataRandom", "xrtHttpServerRequestFormData",
                    "xrtMultipartBoundaryFromContentType", "xrtMultipartBoundaryParse", "xrtMultipartBoundaryRandom",
                    "xrtMultipartBoundaryView", "xrtMultipartCloseWrite", "xrtMultipartContentTypeWrite",
                    "xrtMultipartFieldWrite", "xrtMultipartFileWrite", "xrtMultipartFormHeadWrite",
                    "xrtMultipartFormPartValid", "xrtMultipartLimitsInit", "xrtMultipartNext",
                    "xrtMultipartParse", "xrtMultipartPartEndWrite", "xrtMultipartPartFileNameWrite",
                    "xrtMultipartPartHeadWrite", "xrtMultipartPartNameWrite", "xrtMultipartPartWrite",
                    "xrtMultipartReaderDone", "xrtMultipartReaderInit", "xrtMultipartReaderRead",
                    "xrtMultipartReaderReset", "xrtMultipartValidate", "xrtMultipartValidateCount",
                    "xrtHttpRetryAfterBuild", "xrtHttpRetryAfterDelay", "xrtHttpRetryAfterFields",
                    "xrtHttpRetryAfterParse", "xrtHttpRetryAfterWrite",
                    "xrtHttpSseCommentBuild", "xrtHttpSseCommentSize", "xrtHttpSseCommentWrite",
                    "xrtHttpSseContentTypeValid", "xrtHttpSseEventBuild", "xrtHttpSseEventSize",
                    "xrtHttpSseEventValid", "xrtHttpSseEventWrite", "xrtHttpSseLastEventIdValid",
                    "xrtHttpSseParserConfigInit", "xrtHttpSseParserConfigValid", "xrtHttpSseParserCreate",
                    "xrtHttpSseParserDestroy", "xrtHttpSseParserInit", "xrtHttpSseParserLastEventId",
                    "xrtHttpSseParserRead", "xrtHttpSseParserReconnect", "xrtHttpSseParserReset",
                    "xrtHttpSseParserRetry", "xrtHttpSseParserTrim", "xrtHttpSseParserUnit",
                    "xrtHttpSseRequestHeaders", "xrtHttpSseResponseCheck", "xrtHttpSseResponseHeaders"}
    verify_exports(upstream, exports)
    if not required_api.issubset(exports):
        raise ValueError(f"unexpected xhttp API surface: {len(exports)} exports, missing {sorted(required_api - set(exports))}")
    imports = xrt_imports(direct, out, env)
    allowed = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$",
                             (ROOT / "src/runtime/xl6_host_xrt_symbols.h").read_text(encoding="utf-8"), re.M))
    if missing := sorted(set(imports) - allowed):
        raise ValueError("resident XRT resolver lacks " + ", ".join(missing))
    if not {"xrtMalloc", "xrtFree", "xrtSetErrorKind", "xrtHttpFieldParse"}.issubset(imports):
        raise ValueError("xhttp lost the resident allocator, diagnostic or HTTP field parser imports")
    write_text(out / "xhttp_host_slots.inc", "".join(f"XHTTP_HOST_SLOT({name})\n" for name in imports))
    write_text(out / "xhttp_host_redirects.h", "".join(f"#undef {name}\n#define {name} (*host_{name})\n" for name in imports))
    write_text(package / "include/xhttp_host_sha.h",
               f'#define XHTTP_HOST_XRT_SHA256 "{xrt_sha}"\n#define XHTTP_HOST_XHTTP_SHA256 "{xhttp_sha}"\n')
    shutil.copy2(HOSTED / "xhttp_native_host.h", package / "include")
    hosted = out / "xhttp-hosted.o"
    run(["gcc", *flags, *compile_flags(gcov), "-c", HOSTED / "provider.c", "-o", hosted], out, env)
    if xrt_imports(hosted, out, env):
        raise ValueError("the dynamic provider still imports a separate XRT")
    image = package / "native" / ("xhttp_native.dll" if windows else "libxhttp_native.so")
    shared_exports = sorted([*exports, "xl6XhttpNativeBindV1"])
    if windows:
        table = out / "xhttp.def"
        write_text(table, f"LIBRARY {image.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in shared_exports))
        link = [table, "-Wl,--exclude-all-symbols"]
    else:
        table = out / "xhttp.map"
        write_text(table, "{\n    global:\n" + "".join(f"        {name};\n" for name in shared_exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{image.name}", f"-Wl,--version-script={table}", "-Wl,-z,defs"]
    run(["gcc", *link_flags(gcov), "-shared", hosted, *link, "-o", image], out, env)
    if exports_from_binary(image, out, env) != shared_exports:
        raise ValueError("the shared image exports a different xhttp ABI")

    native["cSources"].remove("native/xhttp.c")
    native["xlSources"].append("src/host_bootstrap.xl")
    shutil.copy2(HOSTED / "bootstrap.xl", package / "src/host_bootstrap.xl")
    static = deepcopy(manifest)
    static_dir = package / "native/static"
    static_dir.mkdir()
    archive = static_dir / "libxhttp_native.a"
    sources = [package / source for source in native["cSources"]]
    adapter_report = {}
    bridges = package / "native/libxhttp_adapters.a"
    if source_adapters:
        native_archive(out, env, archive, direct)
        shutil.copy2(HOSTED / "static_bootstrap.c", static_dir / "bootstrap.c")
        static["artifact"]["cSources"] = [f"../../{source}" for source in native["cSources"]] + ["bootstrap.c"]
        native["cSources"].append("native/host_bootstrap.c")
        shutil.copy2(HOSTED / "bootstrap.c", package / "native/host_bootstrap.c")
    else:
        # Keep dependencies on the host allocator and runtime unresolved.
        # Only the static variant contains the upstream implementation.
        objects, declarations = compile_adapters(
            sdk, out, env, flags, [*sources, HOSTED / "static_bootstrap.c", HOSTED / "bootstrap.c"])
        common, static_init, dynamic_init = objects[:-2], objects[-2], objects[-1]
        native_archive(out, env, archive, direct, *common, static_init, flags="rcsD")
        native_archive(out, env, bridges, *common, dynamic_init, flags="rcsD")
        adapter_report = {"adapterArchiveSha256": sha256(bridges), "runtimeDeclarations": declarations,
                          "adapterSources": {path.name: sha256(path) for path in sources}}
        native["cSources"] = []
        static["artifact"]["cSources"] = []
        for source in sources:
            source.unlink()
    if windows:
        # vsnprintf belongs to the final compiler's CRT, not MinGW's.
        shutil.copy2(HOSTED / "windows_static_stdio.c", static_dir / "windows_static_stdio.c")
        static["artifact"]["cSources"].append("windows_static_stdio.c")
    static["artifact"]["includeDirs"] = ["../../include"]
    static["artifact"]["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    static["links"] = [f"./{archive.name}"]
    static["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"], "sha256": sha256(archive)}
    variant = static_dir / "xlang.package.json"
    write_text(variant, json.dumps(static, indent=2) + "\n")
    native["runtimeSymbols"] = ["xl6HostXrtResolveV1"]
    manifest["loadlibs"] = [image.relative_to(package).as_posix()]
    manifest["links"] = list(manifest["loadlibs"])
    if not source_adapters:
        manifest["links"].append(bridges.relative_to(package).as_posix())
    manifest["native"] = {"linkage": "dynamic", "singleton": True, "platform": platform, "version": manifest["version"],
                          "loadName": image.name, "sha256": sha256(image),
                          "variants": {"static": variant.relative_to(package).as_posix()}}
    entry.unlink()
    write_text(manifest_path, json.dumps(manifest, indent=2) + "\n")
    if (xrt_sha, xhttp_sha) != (sha256(xrt), sha256(upstream)):
        raise ValueError("an xhttp native input changed during artifact construction")
    return {"platform": platform, "nativeCompiler": run(["gcc", "--version"], out, env).splitlines()[0],
            "sdkSha256": xrt_sha, "upstreamSha256": xhttp_sha, "exports": shared_exports, "imports": imports,
            "archiveSha256": sha256(archive), "imageSha256": sha256(image), **adapter_report,
            "manifestSha256": sha256(manifest_path), "variantManifestSha256": sha256(variant)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", required=True, type=Path)
    parser.add_argument("--package-root", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source-adapters", action="store_true",
                        help="keep C adapters for toolchains that cannot use the matching GCC objects")
    add_gcov_option(parser)
    args = parser.parse_args()
    root, out = args.package_root.resolve(), args.out.resolve()
    target = root / "xhttp"
    if out.exists() or out.is_relative_to(target):
        parser.error("use a fresh native build directory outside the installed package")
    if target.exists() or target.is_symlink():
        parser.error("use a fresh xhttp package slot")
    root.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".xhttp-native-", dir=root) as scratch:
        candidate = stage("xhttp", Path(scratch))
        report = build(candidate, args.sdk.resolve(), out, source_adapters=args.source_adapters, gcov=args.gcov)
        if args.gcov:
            report["gcov"] = True
        if target.exists() or target.is_symlink():
            raise FileExistsError(target)
        candidate.rename(target)
    write_text(out / "build.json", json.dumps(report, indent=2) + "\n")
    print(out / "build.json")


if __name__ == "__main__":
    main()
