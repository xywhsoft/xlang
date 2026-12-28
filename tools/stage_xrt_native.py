"""Build paired static and hosted providers for audited single-header XRT products."""

import argparse
from copy import deepcopy
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory

from check_xjwt import ROOT, run, sha256
from xrt_native_archive import native_archive, native_shared
from stage_xjwt_dynamic import exports_from_binary, undefined_symbols, write_text, xrt_imports
from xrt_gcov import add_gcov_option, compile_flags
from stage_xrt_source_package import stage


TEMPLATES = Path(__file__).resolve().parent / "xrt_hosted"


def staged_macro_path(package):
    # XRT diagnostics expand __FILE__ in the adapters. Preserve the product
    # and source location without embedding the randomized candidate path.
    return f"-fmacro-prefix-map={package}=extlibs/{package.name}"


def hosted_templates():
    """Read the full generator input set before starting any compilation."""
    sources, hashes = {}, {}
    for name in ("contract.h", "provider.c", "bootstrap.xl", "bootstrap.c", "static_bootstrap.c"):
        path = TEMPLATES / (name + ".in")
        try:
            raw = path.read_bytes()
            code = raw.decode("utf8").replace("\r\n", "\n")
        except (OSError, UnicodeDecodeError) as error:
            raise ValueError(f"cannot read XRT host template {path}: {error}") from error
        if not code.strip():
            raise ValueError(f"empty XRT host template {path}")
        sources[name] = code
        hashes[path.name] = hashlib.sha256(raw).hexdigest()
    return sources, hashes


def layout(checked, core_records):
    lines = []
    for name, fields in (*core_records.items(), *sorted(checked["codecFields"].items())):
        lines.append(f"    XL6_LAYOUT_TYPE({name}),")
        lines.extend(f"    XL6_LAYOUT_FIELD({name}, {key})," for key in fields)
    return "\n".join(lines) + "\n"


def header_contract_sha256(source_sha, headers):
    material = json.dumps([source_sha, headers], sort_keys=True, separators=(",", ":"))
    return hashlib.sha256(material.encode()).hexdigest()


def build(package, sdk, host_include, repository, out, *, product, audit, core_records, dependencies=(), gcov=False):
    if not re.fullmatch(r"x[a-z0-9]+(?:-[a-z0-9]+)*", product) or package.name != product:
        raise ValueError("unexpected native product name")
    stem = product.replace("-", "_")
    upper, title = stem.upper(), "".join(p.capitalize() for p in product.split("-"))
    sources, templates = hosted_templates()

    def generate(template, path):
        code = sources[template]
        for key, value in (("@NAME@", stem), ("@TITLE@", title), ("@UPPER@", upper)):
            code = code.replace(key, value)
        write_text(path, code)

    out.mkdir(parents=True)
    host_header = host_include / "__xl_runtime/xl6_host_xrt.h"
    if host_header.read_text(encoding="utf8") != (ROOT / "src/runtime/xl6_host_xrt.h").read_text(encoding="utf8"):
        raise ValueError("stale XRT host resolver declaration")
    checked = audit(repository, sdk, out / "audit")
    audit_path = out / "audit/report.json"
    manifest_path = package / "xlang.package.json"
    manifest = json.loads(manifest_path.read_bytes())
    native = manifest["artifact"]
    xrt, upstream = sdk / "xrt.h", package / f"vendor/{product}.h"
    xrt_sha, source_sha = checked["sdkSha256"], checked["implementationSha256"]
    if manifest["name"] != product or source_sha != sha256(upstream):
        raise ValueError("staged package differs from the audited product")
    env = dict(os.environ)
    windows = os.name == "nt"
    platform = "win_x64" if windows else "linux_x64"
    include = package / "include"
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections"]
    if windows:
        flags.append(staged_macro_path(package))
    else:
        flags.append("-fPIC")
    flags += [*(f"-D{name}" for name in native["xrtModules"]), "-I", sdk, "-I", include,
              "-I", package / "native", "-I", out, "-I", host_include]
    # Header dependencies can contribute inline code. Compile against the
    # staged peer and bind its exact headers into the provider contract.
    contract_sha = source_sha
    peer_inputs = {}
    images, preloads = [], []
    if dependencies or checked.get("headers"):
        peers = {p.name: p for p in dependencies}
        if (len(peers) != len(dependencies) or len(peers) != len(manifest["dependencies"])
                or set(peers) != {v["name"] for v in manifest["dependencies"]} or set(peers) != set(checked["headers"])):
            raise ValueError("unexpected header dependencies")
        for spec in manifest["dependencies"]:
            name = spec["name"]
            peer = peers[name]
            info = json.loads((peer / "xlang.package.json").read_bytes())
            if any(info[key] != val for key, val in spec.items()):
                raise ValueError(f"wrong package identity for {name}")
            headers = checked["headers"][name]
            if info["artifact"]["xrtModules"] != headers["modules"]:
                raise ValueError(f"wrong XRT modules for {name}")
            for path, digest in headers["files"].items():
                if sha256(peer / path) != digest:
                    raise ValueError(f"stale dependency header {name}/{path}")
                peer_inputs[peer / path] = digest
            if name in checked.get("linkDependencies", {}):
                choice = info["native"]
                link, = [key for key in (info["links"] or info["loadlibs"]) if Path(key).name == choice["loadName"]]
                image = (peer / link).resolve()
                if (choice["platform"] != platform or choice["linkage"] != "dynamic"
                        or choice["loadName"] != image.name or not image.is_relative_to(peer.resolve())
                        or sha256(image) != choice["sha256"]):
                    raise ValueError(f"invalid shared dependency {name}")
                required = checked["linkDependencies"][name]
                if not required or not set(required).issubset(exports_from_binary(image, out, env)):
                    raise ValueError(f"missing exports for {name}")
                images.append(image)
                # An ELF dependent may itself have deferred dependencies.
                # Load its direct peer before this image, even when the leaf
                # package is imported first. Only accept a verified sibling.
                if not windows and not info["links"]:
                    if not re.fullmatch(r"x[a-z0-9]+(?:-[a-z0-9]+)*", name):
                        raise ValueError(f"invalid peer name {name}")
                    preloads.append(f"../{name}/" + image.relative_to(peer.resolve()).as_posix())
                peer_inputs[image] = choice["sha256"]
            flags += ["-I", peer / "include", *(f"-D{m}" for m in headers["modules"] if m not in native["xrtModules"])]
        contract_sha = header_contract_sha256(source_sha, checked["headers"])
    if len(images) != len(checked.get("linkDependencies", {})):
        raise ValueError("missing native dependency")

    def undefined(obj):
        return undefined_symbols(run(["nm", "-u", obj], out, env))

    # HTTP functions use the xrt prefix too. Use the exact audited sets,
    # never a package-name prefix, to select peer vs host imports.
    required_peers = {key for values in checked.get("linkDependencies", {}).values() for key in values}
    if (len(required_peers) != sum(map(len, checked.get("linkDependencies", {}).values()))
            or required_peers.intersection(checked["codec"]["resident"])):
        raise ValueError("an import must have exactly one provider")

    def check_peers(obj):
        if not images:
            return
        names = undefined(obj)
        if missing := required_peers - names:
            raise ValueError(f"missing peer references from {obj.name}: {sorted(missing)}")
        if unknown := {s for s in names if s.startswith("xllm")} - required_peers:
            raise ValueError(f"unexpected model references from {obj.name}: {sorted(unknown)}")

    def resident(obj):
        return sorted(set(xrt_imports(obj, out, env)) - required_peers)

    direct = out / f"{product}-direct.o"
    entry = package / f"native/{stem}.c"
    run(["gcc", *flags, "-c", entry, "-o", direct], out, env)
    check_peers(direct)
    # MinGW's inline snprintf can introduce a libmingwex dependency. The
    # standalone compiler provides C snprintf. Only apply the audited static
    # substitution, never change the vendor header or the hosted GCC image.
    crt = None
    if windows and checked["codec"].get("mingwSnprintf"):
        before = undefined(direct)
        symbols = {"__mingw_snprintf": "snprintf"}
        if checked["codec"].get("mingwVsnprintf"):
            symbols["__mingw_vsnprintf"] = "vsnprintf"
        if not symbols.keys() <= before or before.intersection(symbols.values()):
            raise ValueError("unexpected MinGW formatting references")
        mapped = out / f"{product}-crt.o"
        run(["objcopy", *(f"--redefine-sym={a}={b}" for a, b in symbols.items()), direct, mapped], out, env)
        if undefined(mapped) != (before - symbols.keys()) | set(symbols.values()):
            raise ValueError("unexpected changes to static C runtime imports")
        crt = dict(inputSha256=sha256(direct), outputSha256=sha256(mapped),
                   tool=run(["objcopy", "--version"], out, env).splitlines()[0],
                   symbol="__mingw_snprintf", replacement="snprintf", substitutions=symbols)
        direct = mapped
    imports = resident(direct)

    def external_functions(obj):
        defined = run(["nm", "-g", "--defined-only", obj], out, env)
        # Product names need not match C symbols (xrudp uses xrtRudp*).
        # Compare the whole external text section, including private helpers.
        return sorted(set(re.findall(r"^\w+\s+T\s+(\S+)$", defined, re.M)))

    exports = checked["codec"]["exports"]
    internal = checked["codec"].get("internal", [])
    if (external_functions(direct) != sorted(exports + internal)
            or imports != checked["codec"]["resident"]):
        raise ValueError("compiled object differs from the audited surface")
    # Single-header products may use external linkage between their own
    # translation units. Keep the implementations callable inside the object
    # without exposing a second API to consumers of the static archive.
    localized = None
    if internal:
        public = out / f"{product}-public.o"
        run(["objcopy", *(f"--localize-symbol={name}" for name in internal), direct, public], out, env)
        local_symbols = run(["nm", "--defined-only", public], out, env)
        if (external_functions(public) != exports or resident(public) != imports
                or any(not re.search(rf"^\w+\s+t\s+{re.escape(name)}$", local_symbols, re.M) for name in internal)):
            raise ValueError("unexpected symbols after localizing private functions")
        localized = dict(names=internal, inputSha256=sha256(direct), outputSha256=sha256(public),
                         tool=run(["objcopy", "--version"], out, env).splitlines()[0])
        direct = public
    if not imports:
        raise ValueError("this hosted profile needs at least one XRT import")
    # Some MinGW objects reference the stack probe. Standalone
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
    groups = native.get("cSourceGroups", [])
    for name in [*native["cSources"], *(group["source"] for group in groups)]:
        if name == f"native/{stem}.c":
            continue
        obj = out / (Path(name).stem + ".o")
        run(["gcc", *flags, "-c", package / name, "-o", obj], out, env)
        adapters[name] = {"sha256": sha256(obj), "imports": xrt_imports(obj, out, env)}
    write_text(include / f"{stem}_layout.inc", layout(checked, core_records))
    write_text(out / f"{stem}_slots.inc", "".join(f"{upper}_HOST_SLOT({name})\n" for name in imports))
    write_text(out / f"{stem}_redirects.h", "".join(f"#undef {name}\n#define {name} (*host_{name})\n" for name in imports))
    write_text(include / f"{stem}_host_sha.h",
               f'#define XL6_{upper}_REQUIRED_COUNT {len(imports)}u\n#define XL6_{upper}_FIRST_SYMBOL "{imports[0]}"\n'
               f'#define XL6_{upper}_XRT_SHA256 "{xrt_sha}"\n#define XL6_{upper}_SHA256 "{contract_sha}"\n')
    generate("contract.h", include / f"{stem}_host.h")
    hosted = out / f"{product}-hosted.o"
    provider = out / "provider.c"
    generate("provider.c", provider)
    if checked["codec"].get("inlineTimer"):
        # __xrtWaitAfter is defined by the SDK before the provider redirects.
        # Keep its absolute-deadline arithmetic, using the same bound timer.
        code = provider.read_text(encoding="utf8")
        marker = f'#include "{stem}_redirects.h"'
        if "xrtTimer" not in imports or code.count(marker) != 1:
            raise ValueError("missing timer slot or provider inclusion point")
        forwarding = "double xrtTimer(void) { return host_xrtTimer(); }\n"
        if checked["codec"].get("inlineWaitErrors"):
            # __xrtWaitInvalid also precedes redirects. Preserve the SDK's
            # error descriptor and transfer its error object to this host.
            if not {"xrtErrorBuild", "xrtSetErrorTake"} <= set(imports):
                raise ValueError("missing SDK wait error slots")
            forwarding += ("xerror* xrtErrorBuild(const xerrordesc* desc) { return host_xrtErrorBuild(desc); }\n"
                           "void xrtSetErrorTake(xerror* error) { host_xrtSetErrorTake(error); }\n")
        write_text(provider, code.replace(marker, forwarding + marker))
    run(["gcc", *flags, *compile_flags(gcov, product), "-c", provider, "-o", hosted], out, env)
    check_peers(hosted)
    if remaining := resident(hosted):
        raise ValueError(f"hosted {product} still references unbound XRT symbols: {remaining}")
    image = package / "native" / (f"{stem}_native.dll" if windows else f"lib{stem}_native.so")
    shared_exports = sorted([*exports, f"xl6{title}NativeBindV1"])
    if windows:
        table = out / f"{product}.def"
        write_text(table, f"LIBRARY {image.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in shared_exports))
        link = [table, "-Wl,--exclude-all-symbols"]
    else:
        table = out / f"{product}.map"
        write_text(table, "{\n    global:\n" + "".join(f"        {name};\n" for name in shared_exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{image.name}", f"-Wl,--version-script={table}", "-Wl,-z,defs", "-lm"]
    native_shared(out, env, image, hosted, *images, *link, gcov=gcov)
    if exports_from_binary(image, out, env) != shared_exports:
        raise ValueError(f"the shared image exports a different {product} ABI")

    native["cSources"].remove(f"native/{stem}.c")
    native["xlSources"].append("src/host_bootstrap.xl")
    generate("bootstrap.xl", package / "src/host_bootstrap.xl")
    static = deepcopy(manifest)
    static_dir = package / "native/static"
    static_dir.mkdir()
    archive = static_dir / f"lib{stem}_native.a"
    native_archive(out, env, archive, direct, *stack)
    generate("static_bootstrap.c", static_dir / "bootstrap.c")
    static["artifact"]["cSources"] = [f"../../{name}" for name in native["cSources"]] + ["bootstrap.c"]
    # Group sources must stay below the variant manifest. Keep references
    # to the shared headers but copy each adapter to the static variant.
    for group in static["artifact"].get("cSourceGroups", []):
        source = (package / group["source"]).resolve()
        target = static_dir / source.name
        if not source.is_relative_to(package.resolve()) or target.exists():
            raise ValueError("invalid or duplicate static group source")
        shutil.copy2(source, target)
        group["source"] = source.name
    static["artifact"]["includeDirs"] = ["../../include"]
    if windows and images:
        # PE JIT resolves DLLs in order of referenced symbols, before the
        # bootstrap runs. Emit a relocation to each peer's existing binder
        # in the generated module. Keep static consumers free of DLL imports.
        host = include / f"{stem}_host.h"
        anchors = []
        for name in checked["linkDependencies"]:
            prefix = name.replace("-", "_")
            binder = "xl6" + "".join(s.capitalize() for s in name.split("-")) + "NativeBindV1"
            header = checked["headers"][name].get("hostHeader", f"{prefix}_host.h")
            anchors.extend([f'#include "{header}"',
                            f'static __typeof__(&{binder}) const xl6{title}Requires_{prefix} = &{binder};'])
            for path in (peers[name] / "include").iterdir():
                if path.is_file():
                    peer_inputs[path] = sha256(path)
            if peers[name] / "include" / header not in peer_inputs:
                raise ValueError(f"missing host declaration for {name}")
        code = host.read_text(encoding="utf8")
        marker = f'#include "xlang_{stem}.h"'
        if code.count(marker) != 1:
            raise ValueError("unexpected host header template")
        # The public include directory may also be passed explicitly to
        # the compiler. Select preload imports from the variant directory.
        selector = f"{stem}_preload.h"
        insert = f'#if defined(__TINYC__)\n#include "{selector}"\n#endif\n'
        write_text(host, code.replace(marker, insert + marker))
        write_text(package / "native" / selector, "\n".join(anchors) + "\n")
        write_text(static_dir / selector, "/* Static link: no DLL imports. */\n")
        native["includeDirs"].append("native")
        static["artifact"]["includeDirs"].insert(0, ".")
    static["artifact"]["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    static["links"] = [f"./{archive.name}"]
    static["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"], "sha256": sha256(archive)}
    variant = static_dir / "xlang.package.json"
    write_text(variant, json.dumps(static, indent=2) + "\n")
    native["cSources"].append("native/host_bootstrap.c")
    native.setdefault("runtimeSymbols", []).append("xl6HostXrtResolveV1")
    generate("bootstrap.c", package / "native/host_bootstrap.c")
    # JIT opens links before loadlibs. Defer a dependent image until the
    # direct provider has been opened, even for a session-only import.
    manifest["loadlibs"] = [*preloads, image.relative_to(package).as_posix()]
    manifest["links"] = [] if images else list(manifest["loadlibs"])
    manifest["native"] = {"linkage": "dynamic", "singleton": True, "platform": platform, "version": manifest["version"],
                          "loadName": image.name, "sha256": sha256(image),
                          "variants": {"static": variant.relative_to(package).as_posix()}}
    entry.unlink()
    write_text(manifest_path, json.dumps(manifest, indent=2) + "\n")
    if (xrt_sha, source_sha) != (sha256(xrt), sha256(upstream)):
        raise ValueError("a native input changed during artifact construction")
    if any(sha256(p) != h for p, h in peer_inputs.items()):
        raise ValueError("a dependency header changed during artifact construction")
    if hosted_templates()[1] != templates:
        raise ValueError("XRT host templates changed during artifact construction")
    return {**({"staticCrt": crt} if crt else {}),
            **({"linkedImages": {img.name: peer_inputs[img] for img in images}} if images else {}),
            **({"contractInputSha256": contract_sha} if dependencies else {}),
            "templates": templates, "platform": platform, "nativeCompiler": run(["gcc", "--version"], out, env).splitlines()[0],
            "sdkSha256": xrt_sha, "upstreamSha256": source_sha, "exports": shared_exports, "imports": imports,
            "stackProbe": stack_receipt, "adapters": adapters, "localized": localized, "layoutSha256": sha256(include / f"{stem}_layout.inc"),
            "auditSha256": sha256(audit_path), "contractSha256": sha256(include / f"{stem}_host.h"),
            "hostHeaderSha256": sha256(host_header),
            "archiveSha256": sha256(archive), "imageSha256": sha256(image),
            "manifestSha256": sha256(manifest_path), "variantManifestSha256": sha256(variant)}


def run_cli(description, product, builder, *, header_dependencies=()):
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("--sdk", required=True, type=Path)
    parser.add_argument("--host-include", required=True, type=Path)
    parser.add_argument("--xrt", required=True, type=Path)
    parser.add_argument("--package-root", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    add_gcov_option(parser)
    args = parser.parse_args()
    root, out = args.package_root.resolve(), args.out.resolve()
    target = root / product
    if out.exists() or out.is_relative_to(target):
        parser.error("use a fresh native build directory outside the installed package")
    if target.exists() or target.is_symlink():
        parser.error(f"use a fresh {product} package slot")
    root.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=f".{product}-native-", dir=root) as scratch:
        candidate = stage(product, Path(scratch))
        options = {"dependencies": tuple(root / name for name in header_dependencies)} if header_dependencies else {}
        report = builder(candidate, args.sdk.resolve(), args.host_include.resolve(), args.xrt.resolve(), out, gcov=args.gcov, **options)
        if args.gcov:
            report["gcov"] = True
        if target.exists() or target.is_symlink():
            raise FileExistsError(target)
        candidate.rename(target)
    write_text(out / "build.json", json.dumps(report, indent=2) + "\n")
    print(out / "build.json")
