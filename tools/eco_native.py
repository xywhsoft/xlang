"""Build matching YAML and FreeType target packages with the SDK's Clang."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import shutil
import subprocess
import struct
import tarfile
import tempfile
import urllib.request

from eco_inventory import ROOT, read, sha, MANIFEST
from eco_packages import digest, write_lock
from build_android_apk import android_elf
from runtime_layout import runtime_directory


TRIPLES = {"win_x64": "x86_64-w64-windows-gnu", "linux_x64": "x86_64-linux-gnu",
           "android_arm64": "aarch64-linux-android24"}
UPSTREAM = {
    "freetype": ("freetype/freetype", "VER-2-15-0", "2.15.0",
                 "87c7f1f8699b91e89f773f7dcfa505b044e1dae67f62a55d4e29c3afdcac4fb8"),
    "yaml": ("pantoniou/libfyaml", "v0.9.6", "0.9.6",
             "2d016379a69f6cf6beaf06d12bcefe1ad1784bab28fbb41a6fa8d49d25f1bc0a"),
}
BINDINGS = ROOT / "lib/bindings"


def library_name(name, target):
    return f"xlang_{name}.dll" if target == "win_x64" else f"libxlang_{name}.so"


def fyaml_config(work, target):
    # The portable upstream configuration avoids platform-specific CPU backends.
    flags = ["HAVE_PORTABLE_TARGET", "HAVE___BUILTIN_BSWAP16", "HAVE___BUILTIN_BSWAP32",
             "HAVE___BUILTIN_BSWAP64"]
    if target != "win_x64":
        flags.extend(["HAVE_ALLOCA_H", "HAVE_BYTESWAP_H", "HAVE_DECL_ENVIRON"])
    if target == "linux_x64":
        flags.extend(["HAVE_QSORT_R", "HAVE_MREMAP"])
    config = ["#pragma once", '#define VERSION "0.9.6"'] + ["#define " + f + " 1" for f in flags]
    (work / "config.h").write_text("\n".join(config) + "\n", encoding="ascii")


def cmake_sources(source, key, count):
    data = (source / "CMakeLists.txt").read_text(encoding="utf8")
    files = re.findall(r"^\s+(src/\S+\.c)$", data.split("set(" + key, 1)[1].split(")", 1)[0], re.M)
    if len(files) != count:
        raise ValueError(f"unexpected {key} list in {source}")
    return files


def units(name, target, source, work, sdk):
    windows = target == "win_x64"
    common = ["-I", source / "include"]
    if name == "freetype":
        local = [*common, "-DFT2_BUILD_LIBRARY"]
        if windows:
            local.append("-DDLL_EXPORT")
            common.append("-DXL_FT_BUILD_DLL")
        for file in cmake_sources(source, "BASE_SRCS", 41):
            yield source / file, local
        for file in ("ftsystem.c", "ftdebug.c"):
            yield source / "src/base" / file, local
    else:
        fyaml_config(work, target)
        local = [*common, "-I", work, "-DHAVE_CONFIG_H"]
        for path in ("lib", "util", "xxhash", "thread", "allocator", "blake3", "generic", "reflection"):
            local.extend(["-I", source / "src" / path])
        local += ["-DWIN32_LEAN_AND_MEAN", "-D_CRT_SECURE_NO_WARNINGS"] if windows else ["-D_GNU_SOURCE"]
        for file in cmake_sources(source, "LIBSRCS", 37):
            yield source / file, local
        for file in ("blake3.c", "blake3_portable.c"):
            yield source / "src/blake3" / file, [*local, "-DHASHER_SUFFIX=portable", "-DSIMD_DEGREE=1"]
        common.append("-DXL_YAML_BUILD_DLL" if windows else "-D_POSIX_C_SOURCE=200809L")
    for unit in sorted((BINDINGS / name / "native").glob("*.c")):
        yield unit, [*common, "-isystem", sdk / "include"]


def build(name, target, source, work, sdk, jobs):
    work.mkdir(parents=True, exist_ok=True)
    win = target == "win_x64"
    tool = sdk / "toolchains"
    compiler = tool / "llvm/bin/clang.exe"
    flags = [compiler, "--target=" + TRIPLES[target], "--sysroot=" + str(tool / "targets" / target / "sysroot")]
    compile_flags = [*flags, "-std=gnu11", "-O2", "-DNDEBUG", "-ffunction-sections", "-fdata-sections"]
    for path, prefix in ((source, "upstream"), (work, "objects"), (BINDINGS, "bindings"), (sdk, "sdk")):
        compile_flags.append(f"-ffile-prefix-map={path}={prefix}")
    if not win:
        compile_flags.append("-fPIC")

    def run(cmd, log):
        with log.open("wb") as f:
            result = subprocess.run(cmd, stdout=f, stderr=f, timeout=240)
        if result.returncode:
            raise RuntimeError(f"{log}\n{log.read_text('utf8', errors='replace')[:1200]}")

    def compile_one(unit):
        file, options = unit
        obj = work / (file.name + ".o")
        run([*compile_flags, *options, "-c", file, "-o", obj], obj.with_suffix(".log"))
        return obj

    inputs = list(units(name, target, source, work, sdk))
    if len({p.name.lower() for p, _ in inputs}) != len(inputs):
        raise ValueError("duplicate native compilation unit name")
    with ThreadPoolExecutor(jobs) as pool:
        objects = list(pool.map(compile_one, inputs))
    output = work / library_name(name, target)
    link = ["-fuse-ld=lld", "-shared", "-s", "-Wl,--gc-sections"]
    if win:
        link += ["--rtlib=compiler-rt", "-Wl,--no-insert-timestamp", "-Wl,--export-all-symbols"]
    else:
        link += ["-Wl,-z,defs", "-Wl,-soname," + output.name, "-lm", "-pthread"]
    if target == "android_arm64":
        link.append("-Wl,-z,max-page-size=16384")
    run([*flags, *objects, *link, "-o", output], work / "link.log")
    return output

SOURCES = {
    "freetype": ("freetype face_types constants glyph_images outlines raster stroker bitmap color variation "
                 "sfnt sfnt_constants cache svg library metadata metadata_constants metrics computations "
                 "lcd attachment sizes validation compressed_stream list native").split(),
    "yaml": "yaml stream cursor diagnostics metadata options tree path walk compose".split(),
}
VERSIONS = {"freetype": "2.21.0", "yaml": "2.17.0"}


def package(name, target, upstream, output, folder):
    binding = BINDINGS / name
    folder.mkdir(parents=True)
    xl = ["src/" + unit + ".xl" for unit in SOURCES[name]]
    for path in ("src", "include", "examples"):
        shutil.copytree(binding / path, folder / path)
    shutil.copyfile(binding / "README.md", folder / "README.md")
    tests = ["test/fallback.xl"] if name == "freetype" else ["test/boundaries.xl"]
    (folder / "test").mkdir()
    for path in tests:
        shutil.copyfile(binding / path, folder / path)
    (folder / "native").mkdir()
    (folder / "notices").mkdir()
    if name == "freetype":
        shutil.copyfile(upstream / "include/ft2build.h", folder / "include/ft2build.h")
        shutil.copytree(upstream / "include/freetype", folder / "include/freetype")
        for path in ("LICENSE.TXT", "docs/FTL.TXT", "docs/GPLv2.TXT"):
            shutil.copyfile(upstream / path, folder / "notices" / Path(path).name)
        (folder / "notices/FreeType.txt").write_text(
            "Portions of this software are copyright (C) 1996-2026 The FreeType Project "
            "(www.freetype.org). All rights reserved.\n", encoding="ascii")
    else:
        shutil.copytree(upstream / "include/libfyaml", folder / "include/libfyaml")
        shutil.copyfile(upstream / "LICENSE", folder / "notices/LICENSE.libfyaml")
    # Retain the bundled dependency notice from each pinned source tree.
    header = "src/gzip/zlib.h" if name == "freetype" else "src/xxhash/xxhash.h"
    license_text = (upstream / header).read_text(encoding="utf8").split("/*", 1)[1].split("*/", 1)[0]
    (folder / "notices" / (Path(header).stem + ".txt")).write_text(license_text, encoding="utf8", newline="\n")
    path = "native/" + output.name
    shutil.copyfile(output, folder / path)
    # LLD accepts the PE DLL as a direct link input. A separate Windows
    # load request would force the build host to open the target image.
    manifest = {"format": "xlang-package-1", "name": name, "version": VERSIONS[name],
                "abiVersion": "1", "kind": "demo6-extlib",
                "artifact": {"kind": "source", "xlSources": xl, "includeDirs": ["include"], "xrtModules": []},
                "coverage": {"mode": "suite", "tests": tests},
                "links": [path], "loadlibs": [] if target == "win_x64" else [path], "dependencies": [],
                "native": {"singleton": name == "freetype", "loadName": output.name,
                           "version": UPSTREAM[name][2], "linkage": "dynamic",
                           "platform": target, "sha256": sha(output)}}
    (folder / MANIFEST).write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf8", newline="\n")


LOCK = ROOT / "dev/extlibs/native.lock.json"


def source_archive(name, cache, download):
    repo, tag, _, expected = UPSTREAM[name]
    archive = cache / (repo.split("/")[1] + "-" + tag + ".tar.gz")
    if not archive.is_file() and download:
        cache.mkdir(parents=True, exist_ok=True)
        url = f"https://codeload.github.com/{repo}/tar.gz/refs/tags/{tag}"
        with tempfile.TemporaryDirectory(dir=cache) as temp:
            candidate = Path(temp) / archive.name
            with urllib.request.urlopen(url, timeout=60) as response:
                candidate.write_bytes(response.read(8 * 1024 * 1024))
            if sha(candidate) != expected:
                raise ValueError(f"{name} upstream archive hash mismatch")
            candidate.rename(archive)
    if not archive.is_file() or sha(archive) != expected:
        raise ValueError(f"expected pinned archive {archive} ({expected})")
    return archive


def inspect_library(path, target):
    data = path.read_bytes()
    if target == "win_x64" and data[:2] == b"MZ" and len(data) >= 64:
        offset = int.from_bytes(data[60:64], "little")
        if data[offset:offset+6] == b"PE\0\0\x64\x86" and len(data) >= offset + 24:
            if struct.unpack_from("<H", data, offset + 22)[0] & 0x2000:
                return
    if target == "linux_x64" and data[:6] == b"\x7fELF\x02\x01" and data[16:20] == b"\x03\x00\x3e\x00":
        if b"libc.so.6\0" in data:
            return
    if target == "android_arm64":
        soname, needed = android_elf(path)
        if soname == path.name and set(needed) <= {"libm.so", "libdl.so", "libc.so"}:
            return
    raise ValueError(f"wrong library for {target}: {path}")


def package_info(folder, target, name):
    manifest = read(folder / MANIFEST)
    native = manifest["native"]
    filename = library_name(name, target)
    link = "native/" + filename
    path = folder / link
    if (manifest["name"] != name or native["platform"] != target or native["loadName"] != filename
            or manifest["links"] != [link] or manifest["loadlibs"] != ([] if target == "win_x64" else [link])
            or sha(path) != native["sha256"] or not any((folder / "notices").glob("*"))):
        raise ValueError(f"invalid package {folder}")
    inspect_library(path, target)
    return dict(version=manifest["version"], abi=manifest["abiVersion"], tree=digest(folder),
                native=sha(path), bytes=path.stat().st_size, manifest=sha(folder / MANIFEST))


def snapshot(targets):
    packages = {t: {k: package_info(targets / t / "extlibs" / k, t, k) for k in UPSTREAM} for t in TRIPLES}
    return dict(format="xlang-native-sdk-1", packages=packages,
                inputs={k: {"version": v[2], "sha256": v[3]} for k, v in UPSTREAM.items()})


def verify(targets, lock):
    if snapshot(targets) != lock:
        raise ValueError("native package set does not match the reviewed lock")


def assemble(sdk, cache, output, jobs, download):
    if output.exists():
        raise ValueError(f"use a fresh output folder: {output}")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        work = Path(tmp)
        dest = work / "result"
        for name in UPSTREAM:
            archive = source_archive(name, cache, download)
            with tarfile.open(archive, "r:gz") as tar:
                # No upstream build scripts or symlinks are needed.
                tar.extractall(work / name, members=[m for m in tar if m.isfile()], filter="data")
            source, = (work / name).iterdir()
            before = digest(BINDINGS / name)
            for target in TRIPLES:
                obj = work / "obj" / target / name
                binary = build(name, target, source, obj, sdk, jobs)
                package(name, target, source, binary, dest / target / "extlibs" / name)
                print(target, name, sha(binary), flush=True)
            if before != digest(BINDINGS / name):
                raise ValueError(f"{name} binding changed during assembly")
        write_lock(dest / "native.lock.json", snapshot(dest))
        dest.rename(output)


def install(source, sdk, lock):
    """Install new or identical variants without replacing unrelated SDK files."""
    verify(source, lock)
    targets = sdk / "toolchains/targets"
    targets.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=targets) as tmp:
        staged = Path(tmp)
        pending = []
        for target in TRIPLES:
            for name in UPSTREAM:
                leaf = Path(target) / "extlibs" / name
                dest = targets / leaf
                if any(p.is_symlink() or p.is_junction() for p in (dest.parent.parent, dest.parent, dest)):
                    raise ValueError(f"linked package destination {dest}")
                if dest.exists():
                    if digest(dest) != lock["packages"][target][name]["tree"]:
                        raise ValueError(f"refusing to replace different package {dest}")
                    continue
                shutil.copytree(source / leaf, staged / leaf)
                if package_info(staged / leaf, target, name) != lock["packages"][target][name]:
                    raise ValueError(f"changed while copying {leaf}")
                pending.append(leaf)
        done = []
        try:
            for leaf in pending:
                dest = targets / leaf
                dest.parent.mkdir(parents=True, exist_ok=True)
                (staged / leaf).rename(dest)
                done.append(leaf)
            verify(targets, lock)
        except BaseException:
            for leaf in reversed(done):
                if digest(targets / leaf) == lock["packages"][leaf.parts[0]][leaf.name]["tree"]:
                    (targets / leaf).rename(staged / leaf)
            raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=runtime_directory(ROOT))
    commands = parser.add_subparsers(dest="action", required=True)
    make = commands.add_parser("build")
    make.add_argument("--cache", type=Path, required=True)
    make.add_argument("--download", action="store_true")
    make.add_argument("--output", type=Path, required=True)
    make.add_argument("--jobs", type=int, default=4)
    for action in ("install", "verify"):
        sub = commands.add_parser(action)
        sub.add_argument("--source", type=Path, required=action == "install")
        sub.add_argument("--lock", type=Path, default=LOCK)
    args = parser.parse_args()
    sdk = args.sdk.resolve()
    if args.action == "build":
        assemble(sdk, args.cache.resolve(), args.output.resolve(), args.jobs, args.download)
    elif args.action == "install":
        install(args.source.resolve(), sdk, read(args.lock))
    else:
        verify(args.source or sdk / "toolchains/targets", read(args.lock))
    print(f"{args.action} passed")


if __name__ == "__main__":
    main()
