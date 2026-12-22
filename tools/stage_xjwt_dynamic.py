"""Stage the hosted xjwt DLL/DSO, optionally with its static alternative."""

import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from check_xjwt import PACKAGE, ROOT, run, sha256
from xrt_native_archive import native_archive
from xrt_gcov import add_gcov_option, compile_flags, link_flags
from stage_xrt_source_package import stage


def undefined_symbols(output):
    """Read strong undefined references from nm -u after run() strips stdout."""
    # The first line can start with U at column zero. Ignore weak references
    # and never join a malformed row to a symbol on a subsequent line.
    return {fields[1] for line in output.splitlines()
            if len(fields := line.split()) == 2 and fields[0] == "U"}


def xrt_imports(obj, cwd, env):
    symbols = run(["nm", "-u", obj], cwd, env)
    return sorted(set(re.findall(r"\b(?:__imp_)?((?:__)?xrt[A-Z]\w+)\s*$", symbols, re.M)))


def write_text(path, content):
    path.write_text(content, encoding="utf-8", newline="\n")


def exports_from_binary(binary, cwd, env):
    if os.name == "nt":
        dump = run(["objdump", "-p", binary], cwd, env)
        table = dump.partition("[Ordinal/Name Pointer] Table")[2].split("\n\n", 1)[0]
        names = re.findall(r"^\s*\[\s*\d+\]\s+(?:\+base\[\s*\d+\]\s+\S+\s+)?(\w+)\s*$", table, re.M)
    else:
        dump = run(["nm", "-D", "--defined-only", "--format=posix", binary], cwd, env)
        names = [line.split()[0] for line in dump.splitlines()]
    return sorted(names)


def build_static(package, out, manifest, sources, flags, env, platform):
    variant_dir = package / "native/static"
    variant_dir.mkdir()

    objects = []
    direct_imports = set()
    inputs = [*(package / name for name in sources), PACKAGE / "hosted/static_bootstrap.c"]
    for source in inputs:
        obj = out / f"archive-{source.stem}.o"
        run(["gcc", *flags, "-ffunction-sections", "-fdata-sections",
             "-c", source, "-o", obj], out, env)
        objects.append(obj)
        direct_imports.update(xrt_imports(obj, out, env))
    if "xrtFree" not in direct_imports:
        raise ValueError("the static archive lost its direct XRT allocation contract")
    archive = variant_dir / "libxjwt_native.a"
    native_archive(out, env, archive, *objects)

    variant = deepcopy(manifest)
    artifact = variant["artifact"]
    artifact["cSources"] = []
    artifact["includeDirs"] = ["../../include"]
    artifact.pop("runtimeSymbols")
    artifact["nativeLink"] = {"functionSections": True, "dataSections": True, "gcSections": True}
    variant["links"] = [f"./{archive.name}"]
    variant["loadlibs"] = []
    variant["native"] = {"linkage": "static", "platform": platform, "version": manifest["version"],
                         "sha256": sha256(archive)}
    path = variant_dir / "xlang.package.json"
    write_text(path, json.dumps(variant, indent=2) + "\n")
    relative_manifest = path.relative_to(package).as_posix()
    manifest["native"]["variants"] = {"static": relative_manifest}
    return {
        "manifest": {"file": relative_manifest, "sha256": sha256(path)},
        "archive": {"file": archive.relative_to(package).as_posix(), "sha256": sha256(archive)},
        "directXrtImports": sorted(direct_imports),
    }


def build(package, sdk, out, with_static=False, *, gcov=False):
    manifest_path = package / "xlang.package.json"
    manifest = json.loads(manifest_path.read_bytes())
    hosted = PACKAGE / "hosted"
    env = dict(os.environ)
    windows = os.name == "nt"
    ext = "win_x64" if windows else "linux_x64"
    binary = package / "native" / ("xjwt_native.dll" if windows else "libxjwt_native.so")
    entry = package / "native/xjwt.c"
    header = sdk / "xrt.h"
    header_sha256 = sha256(header)
    native_xjwt = package / "vendor/xjwt.h"

    version = run(["gcc", "--version"], out, env).splitlines()[0]
    flags = ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror"]
    if not windows:
        flags.append("-fPIC")
    flags.extend(f"-D{module}" for module in manifest["artifact"]["xrtModules"])
    flags.extend(["-I", sdk, "-I", package / "include", "-I", package / "native", "-I", out])
    unresolved = out / "native-without-host.o"
    run(["gcc", *flags, "-c", entry, "-o", unresolved], out, env)
    imports = xrt_imports(unresolved, out, env)
    if not imports:
        raise ValueError("the upstream object has no unresolved XRT imports")
    names = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$",
                           (ROOT / "src/runtime/xl6_host_xrt_symbols.h").read_text(encoding="utf-8"), re.M))
    imports = sorted(set(imports) | {"xrtVersion"})
    if missing := sorted(set(imports) - names):
        raise ValueError("resident XRT has no resolver entries for " + ", ".join(missing))

    write_text(out / "xjwt_host_slots.inc", "".join(f"XJWT_HOST_SLOT({name})\n" for name in imports))
    write_text(out / "xjwt_host_redirects.h", "".join(
        f"#undef {name}\n#define {name} (*host_{name})\n" for name in imports))
    write_text(package / "include/xjwt_host_header_sha.h", f'#define XJWT_HOST_HEADER_SHA256 "{header_sha256}"\n')
    shutil.copy2(hosted / "xjwt_native_host.h", package / "include/xjwt_native_host.h")
    linked = out / "native-with-host.o"
    run(["gcc", *flags, *compile_flags(gcov), "-c", hosted / "native.c", "-o", linked], out, env)
    if missing := xrt_imports(linked, out, env):
        raise ValueError("unmapped direct XRT references in hosted xjwt: " + ", ".join(missing))

    api = sorted(set(re.findall(r"^XRT_API [^\n(]*?\b(xjwt\w+)\(",
                                native_xjwt.read_text(encoding="utf-8"), re.M)))
    if len(api) != 24:
        raise ValueError("the xjwt public export surface changed")
    exports = sorted([*api, "xl6XjwtNativeBindV1"])
    if windows:
        export_file = out / "xjwt-native.def"
        write_text(export_file, f"LIBRARY {binary.name}\nEXPORTS\n" + "".join(f"    {name}\n" for name in exports))
        link = [export_file, "-Wl,--exclude-all-symbols"]
    else:
        export_file = out / "xjwt-native.map"
        write_text(export_file, "{\n    global:\n" + "".join(f"        {name};\n" for name in exports) + "    local: *;\n};\n")
        link = [f"-Wl,-soname,{binary.name}", f"-Wl,--version-script={export_file}", "-Wl,-z,defs"]
    run(["gcc", *link_flags(gcov), "-shared", linked, *link, "-o", binary], out, env)
    if exports_from_binary(binary, out, env) != exports:
        raise ValueError("the linked xjwt image exports a different ABI from its declared surface")

    binding_test = out / ("binding-contract.exe" if windows else "binding-contract")
    test_source = PACKAGE / "test/native_bind_contract.c"
    run(["gcc", *flags, test_source, binary, "-o", binding_test], out, env)
    loader_var = "PATH" if windows else "LD_LIBRARY_PATH"
    test_env = dict(env, **{loader_var: str(binary.parent) + os.pathsep + env.get(loader_var, "")})
    outcome = run([binding_test], out, test_env, "xjwt native binding contract passed")

    shutil.copy2(hosted / "bootstrap.c", package / "native/host_bootstrap.c")
    shutil.copy2(hosted / "bootstrap.xl", package / "src/host_bootstrap.xl")
    artifact = manifest["artifact"]
    original_sources = artifact["cSources"]
    artifact["cSources"] = [name for name in original_sources if name != "native/xjwt.c"]
    artifact["cSources"].append("native/host_bootstrap.c")
    artifact["xlSources"].append("src/host_bootstrap.xl")
    artifact["runtimeSymbols"] = ["xl6HostXrtResolveV1"]
    manifest["links"] = [binary.relative_to(package).as_posix()]
    manifest["loadlibs"] = list(manifest["links"])
    manifest["native"] = {
        "linkage": "dynamic",
        "singleton": True,
        "loadName": binary.name,
        "version": manifest["version"],
        "platform": ext,
        "sha256": sha256(binary),
    }
    static_variant = build_static(package, out, manifest, original_sources, flags, env, ext) if with_static else None
    entry.unlink()
    write_text(manifest_path, json.dumps(manifest, indent=2) + "\n")
    if header_sha256 != sha256(header):
        raise ValueError("the host XRT header changed while building the provider")
    return {
        "platform": ext,
        "nativeCompiler": version,
        "nativeImage": {"file": binary.name, "sha256": sha256(binary)},
        "upstreamSha256": sha256(native_xjwt),
        "hostXrtHeaderSha256": header_sha256,
        "packageManifestSha256": sha256(manifest_path),
        "hostImports": imports,
        "nativeExports": exports,
        "bindingContract": {"result": outcome, "sourceSha256": sha256(test_source),
                            "binarySha256": sha256(binding_test)},
        **({"staticVariant": static_variant} if static_variant is not None else {}),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True, help="include directory of the actual host SDK")
    parser.add_argument("--package-root", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="fresh native build and evidence directory")
    parser.add_argument("--with-static", action="store_true", help="add the matched static archive alternative")
    add_gcov_option(parser)
    args = parser.parse_args()
    sdk, root, out = args.sdk.resolve(), args.package_root.resolve(), args.out.resolve()
    try:
        target = root / "xjwt"
        if target.exists() or target.is_symlink():
            raise ValueError(f"use a fresh package slot: {target}")
        out.mkdir(parents=True, exist_ok=False)
        root.mkdir(parents=True, exist_ok=True)
        with TemporaryDirectory(prefix=".xjwt-hosted-", dir=root) as scratch:
            temporary = stage("xjwt", Path(scratch))
            result = build(temporary, sdk, out, args.with_static, gcov=args.gcov)
            if args.gcov:
                result["gcov"] = True
            temporary.rename(target)
        report = out / "native-build.json"
        write_text(report, json.dumps(result, indent=2) + "\n")
        print(target)
        print(report)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xjwt dynamic package staging failed: {error}\n")


if __name__ == "__main__":
    main()
