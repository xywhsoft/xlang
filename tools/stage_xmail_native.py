"""Stage matched xmail providers after checking the pinned mail family."""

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
from check_xmail_products import PACKAGE, audit, resident_symbols
from stage_xjwt_dynamic import exports_from_binary, write_text, xrt_imports
from xrt_gcov import add_gcov_option, compile_flags, link_flags
from stage_xrt_source_package import stage
from xrt_declaration_probe import field_name


HOSTED = PACKAGE / "hosted"


def layout(table):
    rows = []
    for name, definitions in sorted(table["records"].items()):
        definition, = definitions
        rows.append(f"    MAIL_TYPE({name}),")
        for field in definition.get("fieldDeclarations", []):
            rows.append(f"    MAIL_FIELD({name}, {field_name(field)}),")
    return "\n".join(rows) + "\n"


def build(package, sdk, host_include, repository, out, *, gcov=False):
    out.mkdir(parents=True)
    host_header = host_include / "__xl_runtime/xl6_host_xrt.h"
    if host_header.read_text(encoding="utf8") != (ROOT / "src/runtime/xl6_host_xrt.h").read_text(encoding="utf8"):
        raise ValueError("stale XRT host resolver declaration")
    audit_path = audit(repository, sdk, out / "audit")
    checked = json.loads(audit_path.read_bytes())
    manifest_path = package / "xlang.package.json"
    manifest = json.loads(manifest_path.read_bytes())
    native = manifest["artifact"]
    xrt, upstream = sdk / "xrt.h", package / "vendor/xmail.h"
    xrt_sha, xmail_sha = checked["sdkSha256"], checked["products"]["xmail"]["sourceSha256"]
    env = dict(os.environ)
    windows = os.name == "nt"
    platform = "win_x64" if windows else "linux_x64"
    include = package / "include"
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections"]
    if not windows:
        flags.append("-fPIC")
    flags += [*(f"-D{name}" for name in native["xrtModules"]), "-I", sdk, "-I", include,
              "-I", package / "native", "-I", out, "-I", host_include]
    direct = out / "xmail-direct.o"
    entry = package / "native/xmail.c"
    run(["gcc", *flags, "-c", entry, "-o", direct], out, env)
    imports = xrt_imports(direct, out, env)
    defined = run(["nm", "-g", "--defined-only", direct], out, env)
    exports = sorted(set(re.findall(r"^\w+\s+T\s+(xrt[A-Z]\w+)$", defined, re.M)))
    if exports != checked["provider"]["exports"] or imports != checked["provider"]["resident"]:
        raise ValueError("mail object differs from the checked surface")
    # The consumer owns the view handles in both variants. Compile its source
    # without implicit compiler modules so the manifest is sufficient alone.
    view_objects = {}
    allowed = set(exports) | resident_symbols()
    for name in [*native["cSources"], *(group["source"] for group in native["cSourceGroups"])]:
        if name == "native/xmail.c":
            continue
        obj = out / ("xmail-" + Path(name).stem + ".o")
        run(["gcc", *flags, "-c", package / name, "-o", obj], out, env)
        used = xrt_imports(obj, out, env)
        if missing := set(used) - allowed:
            raise ValueError(f"unresolved {name} dependencies: {sorted(missing)}")
        view_objects[name] = {"imports": used, "objectSha256": sha256(obj)}
    stack = []
    if windows and "___chkstk_ms" in run(["nm", "-u", direct], out, env):
        # The final archive consumer can be TinyCC. Keep the existing public-domain source with the package.
        probe_source = package / "vendor/win_stack_probe.S"
        shutil.copy2(ROOT / "lib/bindings/xmqtt/hosted/win_stack_probe.S", probe_source)
        probe = out / "win_stack_probe.o"
        run(["gcc", "-DCHKSTK_MS=1", "-Wa,--no-pad-sections", "-c", probe_source, "-o", probe], out, env)
        stack.append(probe)

    write_text(out / "xmail_slots.inc", "".join(f"XMAIL_HOST_SLOT({name})\n" for name in imports))
    write_text(out / "xmail_redirects.h", "".join(f"#undef {name}\n#define {name} (*host_{name})\n" for name in imports))
    write_text(include / "xmail_host_sha.h",
               f'#define XL6_XMAIL_XRT_SHA256 "{xrt_sha}"\n#define XL6_XMAIL_SHA256 "{xmail_sha}"\n')
    write_text(include / "xmail_layout.inc", layout(json.loads((out / "audit/xmail.json").read_bytes())))
    shutil.copy2(HOSTED / "contract.h", include / "xmail_host.h")
    hosted = out / "xmail-hosted.o"
    run(["gcc", *flags, *compile_flags(gcov), "-c", HOSTED / "provider.c", "-o", hosted], out, env)
    if remaining := xrt_imports(hosted, out, env):
        raise ValueError(f"hosted xmail still references unbound XRT symbols: {remaining}")
    image = package / "native" / ("xmail_native.dll" if windows else "libxmail_native.so")
    peers = sorted(checked["peerSymbols"].values())
    # Only these versioned private calls may cross the package boundary.
    for obj in (direct, hosted):
        text = run(["nm", "-g", "--defined-only", obj], out, env)
        actual = sorted(re.findall(r"^\w+\s+T\s+(xl6MailPeer_\w+)$", text, re.M))
        if actual != peers:
            raise ValueError(f"incompatible XMail peer definitions in {obj.name}")
    shared_exports = sorted([*exports, *peers, "xl6XmailNativeBindV1"])
    if windows:
        table = out / "xmail.def"
        write_text(table, f"LIBRARY {image.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in shared_exports))
        link = [table, "-Wl,--exclude-all-symbols"]
    else:
        table = out / "xmail.map"
        write_text(table, "{\n    global:\n" + "".join(f"        {name};\n" for name in shared_exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{image.name}", f"-Wl,--version-script={table}", "-Wl,-z,defs"]
    run(["gcc", *link_flags(gcov), "-shared", hosted, *link, "-o", image], out, env)
    if exports_from_binary(image, out, env) != shared_exports:
        raise ValueError("the shared image exports a different xmail ABI")

    native["cSources"].remove("native/xmail.c")
    native["xlSources"].append("src/host_bootstrap.xl")
    shutil.copy2(HOSTED / "bootstrap.xl", package / "src/host_bootstrap.xl")
    static = deepcopy(manifest)
    static_dir = package / "native/static"
    static_dir.mkdir()
    archive = static_dir / "libxmail_native.a"
    native_archive(out, env, archive, direct, *stack)
    shutil.copy2(HOSTED / "static_bootstrap.c", static_dir / "bootstrap.c")
    static["artifact"]["cSources"] = [f"../../{source}" for source in native["cSources"]] + ["bootstrap.c"]
    # Group sources must stay below their own manifest directory. Keep the
    # static adapter byte-identical and select it by the same call targets.
    for group in static["artifact"]["cSourceGroups"]:
        source = package / group["source"]
        shutil.copy2(source, static_dir / source.name)
        group["source"] = source.name
    static["artifact"]["includeDirs"] = ["../../include"]
    static["artifact"]["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    static["links"] = [f"./{archive.name}"]
    static["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"], "sha256": sha256(archive)}
    variant = static_dir / "xlang.package.json"
    write_text(variant, json.dumps(static, indent=2) + "\n")
    native["cSources"].append("native/host_bootstrap.c")
    native["runtimeSymbols"] = ["xl6HostXrtResolveV1"]
    shutil.copy2(HOSTED / "bootstrap.c", package / "native/host_bootstrap.c")
    manifest["links"] = manifest["loadlibs"] = [image.relative_to(package).as_posix()]
    manifest["native"] = {"linkage": "dynamic", "singleton": True, "platform": platform, "version": manifest["version"],
                          "loadName": image.name, "sha256": sha256(image),
                          "variants": {"static": variant.relative_to(package).as_posix()}}
    entry.unlink()
    write_text(manifest_path, json.dumps(manifest, indent=2) + "\n")
    if (xrt_sha, xmail_sha) != (sha256(xrt), sha256(upstream)):
        raise ValueError("an xmail native input changed during artifact construction")
    return {"platform": platform, "nativeCompiler": run(["gcc", "--version"], out, env).splitlines()[0],
            "sdkSha256": xrt_sha, "upstreamSha256": xmail_sha, "exports": shared_exports, "imports": imports,
            "viewObjects": view_objects, "peerSymbols": checked["peerSymbols"],
            "auditSha256": sha256(audit_path), "layoutSha256": sha256(include / "xmail_layout.inc"),
            "stackSha256": sha256(probe_source) if stack else None, "hostHeaderSha256": sha256(host_header),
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
    target = root / "xmail"
    if out.exists() or out.is_relative_to(target):
        parser.error("use a fresh native build directory outside the installed package")
    if target.exists() or target.is_symlink():
        parser.error("use a fresh xmail package slot")
    root.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".xmail-native-", dir=root) as scratch:
        candidate = stage("xmail", Path(scratch))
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
