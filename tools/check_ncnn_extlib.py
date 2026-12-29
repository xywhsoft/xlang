"""Build the ncnn CPU extension and check convolution and classifier outputs independently."""
import argparse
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
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/ncnn"
LIBRARY = "xlang_ncnn.dll" if WINDOWS else "libxlang_ncnn.so"
VERSION = "20261020"
DIGEST = "968d8d8e65ccadc803322f8238736176e0f9c929fcf484895f58a63e6b227127"


def compile_ncnn(work, args):
    src = Path(f"ncnn-{VERSION}")
    cmd = ["cmake", "-S", src, "-B", "build", "-DCMAKE_BUILD_TYPE=Release", "-DNCNN_SHARED_LIB=OFF",
           "-DCMAKE_POSITION_INDEPENDENT_CODE=ON", f"-DCMAKE_C_COMPILER={args.cc}",
           f"-DCMAKE_CXX_COMPILER={args.cxx}", f"-DNCNN_VERSION={VERSION}",
           "-DNCNN_RUNTIME_CPU=OFF", "-DNCNN_AVX=OFF", "-DNCNN_OPENMP=OFF", "-DNCNN_VULKAN=OFF",
           "-DNCNN_BUILD_EXAMPLES=OFF", "-DNCNN_BUILD_TOOLS=OFF", "-DNCNN_BUILD_BENCHMARK=OFF",
           "-DNCNN_BUILD_TESTS=OFF", "-DNCNN_VALIDATION=ON", "-DNCNN_C_API=OFF", "-DNCNN_INSTALL_SDK=OFF"]
    remap = f"-ffile-prefix-map={work.as_posix()}=."
    cmd.extend(["-DCMAKE_C_FLAGS=" + remap, "-DCMAKE_CXX_FLAGS=" + remap])
    if WINDOWS:
        cmd += ["-G", "MinGW Makefiles"]
    for step in [cmd, ["cmake", "--build", "build", "--parallel", str(args.jobs)]]:
        with (work / "compile.log").open("ab") as log:
            result = subprocess.run(step, cwd=work, stdout=log, stderr=subprocess.STDOUT, timeout=5400,
                                    env=dict(os.environ, SOURCE_DATE_EPOCH="946684800"))
        if result.returncode:
            raise RuntimeError(f"ncnn build failed. See {log.name}")
    return next(p for p in (work / "build").rglob("*.a") if p.name in ("ncnn.a", "libncnn.a"))


def link_package(work, cxx, archive):
    package = work / "extlibs/ncnn"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    shutil.copy2(work / f"ncnn-{VERSION}" / "LICENSE.txt", package)
    link = [archive]
    if WINDOWS:
        exports = re.findall(r"\b(xl_ncnn_\w+)\(", (package / "include/xl_ncnn.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_ncnn_*; local: *; };\n", encoding="ascii")
        link.extend(["-Wl,--version-script=binding.map", "-ldl", "-pthread"])
    command([cxx, "-std=c++17", "-O2", "-DNDEBUG", "-DNCNN_STATIC_DEFINE", "-Wall", "-Wextra", "-shared", "-s",
             "-I", package / "include", "-I", XL.parent / "include", "-I", f"ncnn-{VERSION}/src", "-I", "build/src",
             BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "ncnn", "version": "2.1.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/model.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def build(work, args):
    path = work.parent / "downloads" / f"ncnn-{VERSION}.tar.gz"
    url = f"https://codeload.github.com/Tencent/ncnn/tar.gz/refs/tags/{VERSION}"
    download(path, url, DIGEST, args.fetch)
    with tarfile.open(path) as tar:
        tar.extractall(work, filter="data")
    archive = compile_ncnn(work, args)
    return link_package(work, args.cxx, archive)


PARAM = """7767517
6 7
Input source 0 1 pixels 0=4 1=4 2=1
Convolution conv 1 1 pixels features 0=2 1=2 3=1 5=1 6=8
Split branch 1 2 features raw for_class
ReLU activation 1 1 for_class positive
InnerProduct dense 1 1 positive logits 0=3 1=1 2=54
Softmax classification 1 1 logits prob 0=0 1=1
"""
KERNEL = [1, -1, 0.5, 0, -0.25, 0.75, 1, -1]
BIAS = [0.125, -0.25]
DENSE = [((i * 7 + 3) % 13 - 6) / 16 for i in range(54)]
OFFSET = [0.125, -0.375, 0.25]


def write_model(case):
    # ncnn float32 weight blocks start with a zero tag. Biases have no type tag.
    data = struct.pack("<I8f2fI54f3f", 0, *KERNEL, *BIAS, 0, *DENSE, *OFFSET)
    (case / "卷积.param").write_bytes(PARAM.encode())
    (case / "卷积.bin").write_bytes(data)
    (case / "short.bin").write_bytes(data[:-4])


def expected():
    for step in range(24):
        x = [((i * 3 + step * 7) % 31 - 15) / 8 for i in range(16)]
        raw = []
        for c in range(2):
            for r in range(3):
                for col in range(3):
                    start = r * 4 + col
                    raw.append(BIAS[c] + sum(x[start + d] * KERNEL[c * 4 + k]
                                             for k, d in enumerate((0, 1, 4, 5))))
        yield from raw
        logits = [OFFSET[j] + sum(max(t, 0) * DENSE[18 * j + k] for k, t in enumerate(raw)) for j in range(3)]
        scores = [math.exp(t - max(logits)) for t in logits]
        yield from (v / sum(scores) for v in scores)


def compare(path):
    actual = [value for value, in struct.iter_unpack("<f", path.read_bytes())]
    errors = [abs(got - ref) for got, ref in zip(actual, expected(), strict=True)]
    if not all(e <= 2e-6 for e in errors):
        raise ValueError(f"{path} does not match reference convolution and classification")
    return {"values": len(actual), "maxAbsoluteError": max(errors), "sha256": sha(path)}


def compare_pairs(path):
    # The fractions are exact binary numbers. Include every element in both
    # channels to detect a swapped input or ncnn's internal channel padding.
    values = []
    for step in range(32):
        left = [((i * 7 + step * 5) % 41 - 20) / 4 for i in range(6)]
        right = [((i * 13 + step * 3) % 37 - 18) / 8 for i in range(6)]
        values.extend(a + b for a, b in zip(left, right))
        values.extend(a - b for a, b in zip(left, right))
    if path.read_bytes() != struct.pack(f"<{len(values)}f", *values):
        raise ValueError(f"{path} differs from the paired sum and difference")
    return {"values": len(values), "sha256": sha(path)}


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
    work = Path(tempfile.mkdtemp(prefix=f"ncnn-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_ncnn_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    if not 1 <= args.jobs <= 32:
        parser.error("Choose 1 to 32 compiler jobs")
    archive, package = build(work, args)
    runs = {}

    def prepare(case, source):
        if source.name == "inference.xl":
            write_model(case)
        if source.name == "inference.xl" or (source.name == "multi.xl" and source.parent.name == "test"):
            runs[source.stem] = case
            return lambda mode: [f"{mode}.bin"]
        return []

    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare)
    case = runs["inference"]
    pairs = {mode: compare_pairs(runs["multi"] / f"{mode}.bin") for mode in ("jit", "aot")}
    outputs = {mode: compare(case / f"{mode}.bin") for mode in ("jit", "aot")}
    report = {
        "name": "ncnn", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": VERSION, "sha256": DIGEST},
        "cc": command([args.cc, "--version"], work).splitlines()[0],
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "cmake": command(["cmake", "--version"], work).splitlines()[0],
        "native": tree(package / "native"), "builders": builders,
        "reference": {"parameters": sha(case / "卷积.param"), "weights": sha(case / "卷积.bin"),
                      "images": 24, "outputs": outputs, "inputPairs": 32, "pairedOutputs": pairs},
        "checks": ["check", "JIT", "AOT", "ncnn CPU graph with generated param and float32 model files",
                   "convolution with two 3x3 channels, split, ReLU, dense classification, Softmax",
                   "named inputs, shared extractor, exact two-channel addition and subtraction, compact F32 round trip",
                   "truncation, wrong dimensions and output names, failed calls, close and output lifetime"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"ncnn-{PLATFORM}-repeat-", dir=base))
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
