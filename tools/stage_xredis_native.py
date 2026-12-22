"""Stage matching static and hosted xredis providers in a fresh package slot."""

import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory

from check_xjwt import ROOT, run, sha256
from xrt_native_archive import native_archive
from check_xredis import PACKAGE, STREAM_FIELDS, audit, selected
from xrt_declaration_probe import field_names
from stage_xjwt_dynamic import exports_from_binary, write_text, xrt_imports
from xrt_gcov import add_gcov_option, compile_flags, link_flags
from stage_xrt_source_package import stage


HOSTED = PACKAGE / "hosted"


def layout(table):
    lines = ["    REDIS_TYPE(xnetaddr),", "    REDIS_TYPE(xnetstreamconfig),",
             *(f"    REDIS_FIELD(xnetstreamconfig, {key})," for key in STREAM_FIELDS),
             "    REDIS_TYPE(xfutureresult),", "    REDIS_FIELD(xfutureresult, State),",
             "    REDIS_FIELD(xfutureresult, Value),", "    REDIS_FIELD(xfutureresult, Error),"]
    for name, fields in {
            "xtlsclientconfig": "Context ServerName VerifyName Protocols ProtocolCount Verifier Resume ResumeLimit ResumeOnly",
            "xtlsstreamconfig": "HandshakeTimeout CloseTimeout AsyncBytesLimit AsyncCountLimit AsyncBatch",
            "xtlsclientauthconfigv1": "Size Identity MaxCertificates MaxCertificateBytes MaxTranscriptBytes RequireCertificate",
            "xstrview": "Data Size"}.items():
        lines.append(f"    REDIS_TYPE({name}),")
        lines.extend(f"    REDIS_FIELD({name}, {field})," for field in fields.split())
    for name, (row,) in sorted(selected(table["records"]).items()):
        lines.append(f"    REDIS_TYPE({name}),")
        for key in field_names(row.get("fieldDeclarations", [])):
            lines.append(f"    REDIS_FIELD({name}, {key}),")
    return "\n".join(lines) + "\n"


def build(package, sdk, host_include, repository, out, *, gcov=False):
    out.mkdir(parents=True)
    host_header = host_include / "__xl_runtime/xl6_host_xrt.h"
    if host_header.read_text(encoding="utf8") != (ROOT / "src/runtime/xl6_host_xrt.h").read_text(encoding="utf8"):
        raise ValueError("stale XRT host resolver declaration")
    checked = audit(repository, sdk, out / "audit")
    audit_path = out / "audit/report.json"
    manifest_path = package / "xlang.package.json"
    manifest = json.loads(manifest_path.read_bytes())
    native = manifest["artifact"]
    xrt, upstream = sdk / "xrt.h", package / "vendor/xredis.h"
    xrt_sha, xredis_sha = checked["sdkSha256"], sha256(PACKAGE / "vendor/xredis.h")
    env = dict(os.environ)
    windows = os.name == "nt"
    platform = "win_x64" if windows else "linux_x64"
    include = package / "include"
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections"]
    if not windows:
        flags.append("-fPIC")
    flags += [*(f"-D{name}" for name in native["xrtModules"]), "-I", sdk, "-I", include,
              "-I", package / "native", "-I", out, "-I", host_include]
    direct = out / "xredis-direct.o"
    entry = package / "native/xredis.c"
    run(["gcc", *flags, "-c", entry, "-o", direct], out, env)
    imports = xrt_imports(direct, out, env)
    defined = run(["nm", "-g", "--defined-only", direct], out, env)
    exports = sorted(set(re.findall(r"^\w+\s+T\s+(xredis[A-Z]\w+)$", defined, re.M)))
    if exports != checked["codec"]["exports"] or imports != checked["codec"]["resident"]:
        raise ValueError("xredis codec object differs from the checked surface")
    if not imports or "xrtSetErrorInfo" not in imports:
        raise ValueError("xredis codec needs the host error domain")
    # MinGW probes the stack for the Cluster topology builder. Standalone
    # static consumers do not link libgcc. Reuse the public-domain probe.
    stack, stack_receipt = [], None
    if windows and "___chkstk_ms" in run(["nm", "-u", direct], out, env).split():
        source = ROOT / "lib/bindings/xmqtt/hosted/win_stack_probe.S"
        copied = package / "vendor/win_stack_probe.S"
        shutil.copy2(source, copied)
        probe = out / "win_stack_probe.o"
        run(["gcc", "-DCHKSTK_MS=1", "-Wa,--no-pad-sections", "-c", copied, "-o", probe], out, env)
        if (sha256(copied) != sha256(source) or not re.search(r"^\w+\s+T\s+___chkstk_ms$",
                run(["nm", "-g", "--defined-only", probe], out, env), re.M)):
            raise ValueError("unexpected Windows stack probe input or symbol")
        stack.append(probe)
        stack_receipt = {"sourceSha256": sha256(copied), "objectSha256": sha256(probe)}
    adapters = {}
    for name in native["cSources"]:
        if name == "native/xredis.c":
            continue
        obj = out / (Path(name).stem + ".o")
        run(["gcc", *flags, "-c", package / name, "-o", obj], out, env)
        adapters[name] = {"sha256": sha256(obj), "imports": xrt_imports(obj, out, env)}
    write_text(include / "xredis_layout.inc", layout(json.loads((out / "audit/xredis.json").read_bytes())))
    write_text(out / "xredis_slots.inc", "".join(f"XREDIS_HOST_SLOT({name})\n" for name in imports))
    write_text(out / "xredis_redirects.h", "".join(f"#undef {name}\n#define {name} (*host_{name})\n" for name in imports))
    write_text(include / "xredis_host_sha.h",
               f'#define XL6_XREDIS_REQUIRED_COUNT {len(imports)}u\n#define XL6_XREDIS_FIRST_SYMBOL "{imports[0]}"\n'
               f'#define XL6_XREDIS_XRT_SHA256 "{xrt_sha}"\n#define XL6_XREDIS_SHA256 "{xredis_sha}"\n')
    shutil.copy2(HOSTED / "contract.h", include / "xredis_host.h")
    hosted = out / "xredis-hosted.o"
    run(["gcc", *flags, *compile_flags(gcov), "-c", HOSTED / "provider.c", "-o", hosted], out, env)
    if remaining := xrt_imports(hosted, out, env):
        raise ValueError(f"hosted xredis still references unbound XRT symbols: {remaining}")
    image = package / "native" / ("xredis_native.dll" if windows else "libxredis_native.so")
    shared_exports = sorted([*exports, "xl6XredisNativeBindV1"])
    if windows:
        table = out / "xredis.def"
        write_text(table, f"LIBRARY {image.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in shared_exports))
        link = [table, "-Wl,--exclude-all-symbols"]
    else:
        table = out / "xredis.map"
        write_text(table, "{\n    global:\n" + "".join(f"        {name};\n" for name in shared_exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{image.name}", f"-Wl,--version-script={table}", "-Wl,-z,defs", "-lm"]
    run(["gcc", *link_flags(gcov), "-shared", hosted, *link, "-o", image], out, env)
    if exports_from_binary(image, out, env) != shared_exports:
        raise ValueError("the shared image exports a different xredis ABI")

    native["cSources"].remove("native/xredis.c")
    native["xlSources"].append("src/host_bootstrap.xl")
    shutil.copy2(HOSTED / "bootstrap.xl", package / "src/host_bootstrap.xl")
    static = deepcopy(manifest)
    static_dir = package / "native/static"
    static_dir.mkdir()
    archive = static_dir / "libxredis_native.a"
    native_archive(out, env, archive, direct, *stack)
    shutil.copy2(HOSTED / "static_bootstrap.c", static_dir / "bootstrap.c")
    static["artifact"]["cSources"] = [f"../../{name}" for name in native["cSources"]] + ["bootstrap.c"]
    static["artifact"]["includeDirs"] = ["../../include"]
    static["artifact"]["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    static["links"] = [f"./{archive.name}"]
    static["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"], "sha256": sha256(archive)}
    variant = static_dir / "xlang.package.json"
    write_text(variant, json.dumps(static, indent=2) + "\n")
    native["cSources"].append("native/host_bootstrap.c")
    native["runtimeSymbols"].append("xl6HostXrtResolveV1")
    shutil.copy2(HOSTED / "bootstrap.c", package / "native/host_bootstrap.c")
    manifest["links"] = manifest["loadlibs"] = [image.relative_to(package).as_posix()]
    manifest["native"] = {"linkage": "dynamic", "singleton": True, "platform": platform, "version": manifest["version"],
                          "loadName": image.name, "sha256": sha256(image),
                          "variants": {"static": variant.relative_to(package).as_posix()}}
    entry.unlink()
    write_text(manifest_path, json.dumps(manifest, indent=2) + "\n")
    if (xrt_sha, xredis_sha) != (sha256(xrt), sha256(upstream)):
        raise ValueError("an xredis native input changed during artifact construction")
    return {"platform": platform, "nativeCompiler": run(["gcc", "--version"], out, env).splitlines()[0],
            "sdkSha256": xrt_sha, "upstreamSha256": xredis_sha, "exports": shared_exports, "imports": imports,
            "stackProbe": stack_receipt, "adapters": adapters, "layoutSha256": sha256(include / "xredis_layout.inc"),
            "auditSha256": sha256(audit_path), "contractSha256": sha256(include / "xredis_host.h"),
            "hostHeaderSha256": sha256(host_header),
            "archiveSha256": sha256(archive), "imageSha256": sha256(image),
            "manifestSha256": sha256(manifest_path), "variantManifestSha256": sha256(variant)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", required=True, type=Path)
    parser.add_argument("--host-include", required=True, type=Path)
    parser.add_argument("--xrt", required=True, type=Path)
    parser.add_argument("--package-root", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    add_gcov_option(parser)
    args = parser.parse_args()
    root, out = args.package_root.resolve(), args.out.resolve()
    target = root / "xredis"
    if out.exists() or out.is_relative_to(target):
        parser.error("use a fresh native build directory outside the installed package")
    if target.exists() or target.is_symlink():
        parser.error("use a fresh xredis package slot")
    root.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".xredis-native-", dir=root) as scratch:
        candidate = stage("xredis", Path(scratch))
        report = build(candidate, args.sdk.resolve(), args.host_include.resolve(), args.xrt.resolve(), out, gcov=args.gcov)
        if args.gcov:
            report["gcov"] = True
        if target.exists() or target.is_symlink():
            raise FileExistsError(target)
        candidate.rename(target)
    write_text(out / "build.json", json.dumps(report, indent=2) + "\n")
    print(out / "build.json")


if __name__ == "__main__":
    main()
