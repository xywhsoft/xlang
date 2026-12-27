"""Build the mnn CPU extension and check tensor layouts and classifier outputs independently."""
import argparse
import hashlib
import urllib.request
import json
from pathlib import Path
import math
import os
import platform
import re
import shutil
import subprocess
import struct
import sys
import tarfile
import tempfile

from check_ml_extlibs import (ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
                              sha, tree, verify)


BINDING = ROOT / "lib/bindings/mnn"
LIBRARY = "xlang_mnn.dll" if WINDOWS else "libxlang_mnn.so"
VERSION = "3.6.2"
DIGEST = "3470ee82104c3c2b570ef581030e29956bb38f972c5f6cef51805ba8f41a40e5"


def compile_mnn(work, args):
    src = Path(f"MNN-{VERSION}")
    cmd = ["cmake", "-S", src, "-B", "build", "-DCMAKE_BUILD_TYPE=Release", "-DMNN_BUILD_SHARED_LIBS=OFF",
           "-DCMAKE_POSITION_INDEPENDENT_CODE=ON", f"-DCMAKE_C_COMPILER={args.cc}",
           f"-DCMAKE_CXX_COMPILER={args.cxx}", "-DMNN_SEP_BUILD=OFF", "-DMNN_USE_SSE=OFF", "-DMNN_AVX2=OFF",
           "-DMNN_BUILD_TOOLS=OFF", "-DMNN_BUILD_CONVERTER=OFF", "-DMNN_BUILD_TEST=OFF", "-DMNN_BUILD_DEMO=OFF",
           "-DMNN_USE_THREAD_POOL=OFF", "-DMNN_OPENMP=OFF", "-DMNN_BUILD_PROTOBUFFER=OFF", "-DMNN_SUPPORT_BF16=OFF",
           "-DMNN_SUPPORT_FP16=OFF", "-DMNN_USE_CPP11=ON"]
    remap = f"-ffile-prefix-map={work.as_posix()}=."
    cmd.extend(["-DCMAKE_C_FLAGS=" + remap, "-DCMAKE_CXX_FLAGS=" + remap])
    if WINDOWS:
        cmd += ["-G", "MinGW Makefiles"]
    for step in [cmd, ["cmake", "--build", "build", "--target", "MNN", "--parallel", str(args.jobs)]]:
        with (work / "compile.log").open("ab") as log:
            result = subprocess.run(step, cwd=work, stdout=log, stderr=subprocess.STDOUT, timeout=4800,
                                    env=dict(os.environ, SOURCE_DATE_EPOCH="946684800"))
        if result.returncode:
            raise RuntimeError(f"mnn build failed. See {log.name}")
    return next(p for p in (work / "build").rglob("*.a") if p.name in ("MNN.a", "libMNN.a"))


def link_package(work, cxx, archive):
    package = work / "extlibs/mnn"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    src = work / f"MNN-{VERSION}"
    shutil.copy2(src / "LICENSE.txt", package)
    shutil.copytree(src / "3rd_party/lic", package / "licenses")
    for dep in ("half", "flatbuffers"):
        shutil.copy2(src / f"3rd_party/{dep}/LICENSE.txt", package / f"licenses/{dep}.txt")
    link = [archive]
    if WINDOWS:
        exports = re.findall(r"\b(xl_mnn_\w+)\(", (package / "include/xl_mnn.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_mnn_*; local: *; };\n", encoding="ascii")
        link.extend(["-Wl,--version-script=binding.map", "-ldl", "-pthread"])
    command([cxx, "-std=c++17", "-O2", "-DNDEBUG", "-DMNN_BUILD_STATIC_LIBS", "-Wall", "-Wextra", "-shared", "-s",
             "-I", package / "include", "-I", XL.parent / "include", "-I", src / "include", *schema(src),
             BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "mnn", "version": "2.0.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/model.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def schema(src):
    return ["-I", src / "schema/current", "-I", src / "3rd_party/flatbuffers/include"]


def diagnostics(src):
    # The default CPU feature banner interleaves with the application's stdout.
    path = src / "source/backend/cpu/CPURuntime.cpp"
    text = path.read_text(encoding="utf-8")
    for start in ('"%s\\n", message.c_str()', '"The device supports:'):
        old = "MNN_PRINT(" + start
        if text.count(old) != 1:
            raise ValueError("Unexpected upstream CPU diagnostic")
        text = text.replace(old, "fprintf(stderr, " + start)
    path.write_text(text, encoding="utf-8", newline="\n")


def build(work, args):
    path = work.parent / "downloads" / f"MNN-{VERSION}.tar.gz"
    url = f"https://codeload.github.com/alibaba/MNN/tar.gz/refs/tags/{VERSION}"
    if args.fetch and not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=180) as response:
            data = response.read(128 * 1024 * 1024)
        if hashlib.sha256(data).hexdigest() != DIGEST:
            raise ValueError(f"Unexpected download from {url}")
        with path.open("xb") as file:
            file.write(data)
    if not path.is_file() or sha(path) != DIGEST:
        raise ValueError(f"Need {path} with SHA-256 {DIGEST} from {url}")
    with tarfile.open(path) as tar:
        tar.extractall(work, filter="data")
    diagnostics(work / f"MNN-{VERSION}")
    archive = compile_mnn(work, args)
    return link_package(work, args.cxx, archive)


def make_models(work, cxx):
    generator = work / ("fixtures.exe" if WINDOWS else "fixtures")
    command([cxx, "-std=c++17", "-O0", "-DNDEBUG", *schema(work / f"MNN-{VERSION}"),
             ROOT / "tools/mnn_fixtures.cc", "-o", generator], work)
    command([generator], work)
    example = (BINDING / "examples/relu.xl").read_text(encoding="utf-8")
    encoded = "".join(re.findall(r'hex \+= "([0-9a-f]+)"', example))
    if bytes.fromhex(encoded) != (work / "relu.mnn").read_bytes():
        raise ValueError("Embedded example differs from generated model")


def expected():
    weights = [1, -1, 0.25, 0.5, 0, 1, -0.5, 0.75, 1, 0, 1, -1]
    bias = [0.125, -0.375, 0.25]
    for step in range(32):
        x = [((i * 3 + step * 11) % 41 - 20) / 8 for i in range(8)]
        for row in (0, 4):
            logits = [bias[j] + sum(x[row + i] * weights[i * 3 + j] for i in range(4)) for j in range(3)]
            scores = [math.exp(t - max(logits)) for t in logits]
            yield from (v / sum(scores) for v in scores)


def compare(path):
    actual = [value for value, in struct.iter_unpack("<f", path.read_bytes())]
    errors = [abs(got - ref) for got, ref in zip(actual, expected(), strict=True)]
    if not all(e <= 2e-6 for e in errors):
        raise ValueError(f"{path} does not match reference classification")
    return {"values": len(actual), "maxAbsoluteError": max(errors), "sha256": sha(path)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"mnn-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_mnn_extlib.py", "mnn_fixtures.cc", "check_ml_extlibs.py", "check_core_extlibs.py")}
    if not 1 <= args.jobs <= 32:
        parser.error("Choose 1 to 32 compiler jobs")
    archive, package = build(work, args)
    make_models(work, args.cxx)
    runs = []

    def prepare(case, source):
        if source.name == "inference.xl":
            shutil.copy2(work / "classifier.mnn", case / "分类.mnn")
            runs.append(case)
            return lambda mode: [f"{mode}.bin"]
        if source.name in ("errors.xl", "multi.xl", "image.xl"):
            for file in work.glob("*.mnn"):
                shutil.copy2(file, case)
            (case / "short.bin").write_bytes((work / "classifier.mnn").read_bytes()[:96])
            (case / "inputs.f32").write_bytes(struct.pack("<12f", *range(12)))
            (case / "inf.f32").write_bytes(struct.pack("<12f", *range(11), math.inf))
        return []

    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare)
    case, = runs
    outputs = {mode: compare(case / f"{mode}.bin") for mode in ("jit", "aot")}
    report = {
        "name": "mnn", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": VERSION, "sha256": DIGEST},
        "cc": command([args.cc, "--version"], work).splitlines()[0],
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "cmake": command(["cmake", "--version"], work).splitlines()[0],
        "native": tree(package / "native"), "builders": builders,
        "reference": {"graphs": {p.name: sha(p) for p in sorted(work.glob("*.mnn"))},
                      "batches": 32, "outputs": outputs},
        "checks": ["check", "JIT", "AOT", "MNN CPU MatMul plus bias broadcast and row Softmax",
                   "two inputs and outputs ordered by name, NHWC Softmax via channel-first host tensors",
                   "truncated models, dynamic or integer inputs, port bounds, non-finite data, output lifetime"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"mnn-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, args)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or bindings changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
