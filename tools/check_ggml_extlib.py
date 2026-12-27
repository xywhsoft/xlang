"""Build the CPU ggml extension and check repeated GGUF inference against an independent calculation."""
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


BINDING = ROOT / "lib/bindings/ggml"
LIBRARY = "xlang_ggml.dll" if WINDOWS else "libxlang_ggml.so"
VERSION = "1.3.0"
DIGEST = "23607509b44d9a6ced6f0ebfbc19505c014a47395e8edd1082b1a9fc61322832"


def compile_ggml(work, args):
    src = Path(f"ggml-{VERSION}")
    cmd = ["cmake", "-S", src, "-B", "build", "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_SHARED_LIBS=OFF",
           "-DCMAKE_POSITION_INDEPENDENT_CODE=ON", f"-DCMAKE_C_COMPILER={args.cc}",
           f"-DCMAKE_CXX_COMPILER={args.cxx}", "-DGGML_NATIVE=OFF", "-DGGML_OPENMP=OFF",
           "-DGGML_BUILD_EXAMPLES=OFF", "-DGGML_BUILD_TESTS=OFF", "-DGGML_LLAMAFILE=OFF",
           "-DGGML_AVX=OFF", "-DGGML_AVX2=OFF", "-DGGML_FMA=OFF", "-DGGML_F16C=OFF",
           "-DGGML_BMI2=OFF", "-DGGML_SSE42=OFF", "-DGGML_BLAS=OFF", "-DGGML_BACKEND_DL=OFF",
           "-DGGML_CCACHE=OFF"]
    remap = f"-ffile-prefix-map={work.as_posix()}=."
    cmd.extend(["-DCMAKE_C_FLAGS=" + remap, "-DCMAKE_CXX_FLAGS=" + remap])
    if WINDOWS:
        cmd += ["-G", "MinGW Makefiles"]
    for step in [cmd, ["cmake", "--build", "build", "--parallel", str(args.jobs)]]:
        with (work / "compile.log").open("ab") as log:
            result = subprocess.run(step, cwd=work, stdout=log, stderr=subprocess.STDOUT, timeout=1200,
                                    env=dict(os.environ, SOURCE_DATE_EPOCH="946684800"))
        if result.returncode:
            raise RuntimeError(f"ggml build failed. See {log.name}")
    prefix = "" if WINDOWS else "lib"
    return [next((work / "build").rglob(f"{prefix}{name}.a")) for name in ("ggml", "ggml-cpu", "ggml-base")]


def link_package(work, cxx, archives):
    package = work / "extlibs/ggml"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    for name in ("LICENSE", "AUTHORS"):
        shutil.copy2(work / f"ggml-{VERSION}" / name, package)
    link = ["-Wl,--start-group", *archives, "-Wl,--end-group"]
    if WINDOWS:
        exports = re.findall(r"\b(xl_ggml_\w+)\(", (package / "include/xl_ggml.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_ggml_*; local: *; };\n", encoding="ascii")
        link.extend(["-Wl,--version-script=binding.map", "-ldl", "-pthread"])
    command([cxx, "-std=c++17", "-O2", "-DNDEBUG", "-Wall", "-Wextra", "-shared", "-s",
             "-I", package / "include", "-I", XL.parent / "include", "-I", f"ggml-{VERSION}/include",
             BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "ggml", "version": "2.0.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/graph.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def build(work, args):
    path = work.parent / "downloads" / f"ggml-{VERSION}.tar.gz"
    url = f"https://codeload.github.com/ggml-org/ggml/tar.gz/refs/tags/v{VERSION}"
    download(path, url, DIGEST, args.fetch)
    with tarfile.open(path) as tar:
        tar.extractall(work, filter="data")
    archive = compile_ggml(work, args)
    return link_package(work, args.cxx, archive)


WEIGHTS = [
    ("hidden.weight", (3, 4), "e", [0.75, -0.5, 0.25, -1, 0.125, 0.5, 0.5, 0.25, -1, -0.25, 0.5, 0.75]),
    ("hidden.bias", (4,), "f", [0.125, 0, -0.375, 0.25]),
    ("output.weight", (4, 2), "f", [0.5, -0.5, 0.25, 0.75, 0.25, 0.125, -0.75, 0.5]),
    ("output.bias", (2,), "e", [0.125, -0.25]),
]


def write_model(path):
    # GGUF v3 with default 32-byte alignment. Construct the fixture independently of ggml.
    header = bytearray(struct.pack("<4sIQQ", b"GGUF", 3, len(WEIGHTS), 0))
    data = bytearray()
    for name, dims, kind, values in WEIGHTS:
        header += struct.pack("<Q", len(name)) + name.encode("ascii")
        header += struct.pack("<I", len(dims)) + struct.pack("<" + "Q" * len(dims), *dims)
        header += struct.pack("<IQ", int(kind == "e"), len(data))
        data += struct.pack("<" + kind * len(values), *values)
        data += bytes(-len(data) % 32)
    path.write_bytes(header + bytes(-len(header) % 32) + data)


def expected():
    def dense(x, weights, bias):
        return [b + math.fsum(u * v for u, v in zip(x, weights[i * len(x):]))
                for i, b in enumerate(bias)]

    w1, b1, w2, b2 = [entry[-1] for entry in WEIGHTS]
    for step in range(32):
        for row in range(4):
            x = [(step - 16) / 8, (row - 2) / 4, (step + row) / 16]
            hidden = [max(0, v) for v in dense(x, w1, b1)]
            logits = dense(hidden, w2, b2)
            scores = [math.exp(v - max(logits)) for v in logits]
            yield from (v / sum(scores) for v in scores)


def compare(path):
    actual = [value for value, in struct.iter_unpack("<f", path.read_bytes())]
    errors = [abs(got - ref) for got, ref in zip(actual, expected(), strict=True)]
    if not all(e <= 2e-6 for e in errors):
        raise ValueError(f"{path} does not match reference inference")
    return {"values": len(actual), "maxAbsoluteError": max(errors), "sha256": sha(path)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"ggml-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_ggml_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    if not 1 <= args.jobs <= 32:
        parser.error("Choose 1 to 32 compiler jobs")
    archive, package = build(work, args)
    runs = []

    def prepare(case, source):
        if source.name == "inference.xl":
            write_model(case / "tiny.gguf")
            runs.append(case)
            return lambda mode: [f"{mode}.bin"]
        return []

    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare)
    case, = runs
    outputs = {mode: compare(case / f"{mode}.bin") for mode in ("jit", "aot")}
    report = {
        "name": "ggml", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": VERSION, "sha256": DIGEST},
        "cc": command([args.cc, "--version"], work).splitlines()[0],
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "cmake": command(["cmake", "--version"], work).splitlines()[0],
        "native": tree(package / "native"), "builders": builders,
        "reference": {"modelSha256": sha(case / "tiny.gguf"), "batches": 32, "outputs": outputs},
        "checks": ["check", "JIT", "AOT", "GGUF v3 with F16 and F32 weights vs independent Python inference",
                   "matrix multiplication, broadcasting, activations, transpose, reshape and normalization",
                   "closed and mixed contexts, arena exhaustion, invalid dimensions and failed updates"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"ggml-{PLATFORM}-repeat-", dir=base))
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
