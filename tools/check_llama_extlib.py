"""Build llama.cpp and independently check CPU generation and GGUF model inference."""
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

import numpy as np

from check_ml_extlibs import (ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/llama"
LIBRARY = "xlang_llama.dll" if WINDOWS else "libxlang_llama.so"
VERSION = "b7551"
DIGEST = "937b50483a3f7f821d1cad99f9ecb0fc1783338c5ae2a48252cb7d5d4ef02451"
MODEL_URL = ("https://huggingface.co/ggml-org/models-moved/resolve/"
             "499bc8821c6b12b4e53c5bffcb21ec206f212d81/tinyllamas/")
MODELS = {"stories260K.gguf": "270cba1bd5109f42d03350f60406024560464db173c0e387d91f0426d3bd256d",
          "stories15M-q4_0.gguf": "66967fbece6dbe97886593fdbb73589584927e29119ec31f08090732d1861739"}


def compile_llama(work, args):
    src = Path(f"llama.cpp-{VERSION}")
    cmd = ["cmake", "-S", src, "-B", "build", "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_SHARED_LIBS=OFF",
           "-DCMAKE_POSITION_INDEPENDENT_CODE=ON", f"-DCMAKE_C_COMPILER={args.cc}",
           f"-DCMAKE_CXX_COMPILER={args.cxx}", "-DGGML_NATIVE=OFF", "-DGGML_OPENMP=OFF",
           "-DGGML_BUILD_EXAMPLES=OFF", "-DGGML_BUILD_TESTS=OFF", "-DGGML_LLAMAFILE=OFF",
           "-DGGML_AVX=OFF", "-DGGML_AVX2=OFF", "-DGGML_FMA=OFF", "-DGGML_F16C=OFF",
           "-DGGML_BMI2=OFF", "-DGGML_SSE42=OFF", "-DGGML_BLAS=OFF", "-DGGML_BACKEND_DL=OFF",
           "-DGGML_CCACHE=OFF", "-DLLAMA_BUILD_TESTS=OFF", "-DLLAMA_BUILD_EXAMPLES=OFF",
           "-DLLAMA_BUILD_SERVER=OFF", "-DLLAMA_CURL=OFF", "-DLLAMA_BUILD_TOOLS=OFF",
           "-DLLAMA_BUILD_COMMON=OFF", "-DLLAMA_OPENSSL=OFF", "-DLLAMA_HTTPLIB=OFF",
           "-DLLAMA_BUILD_NUMBER=7551", "-DLLAMA_BUILD_COMMIT=b7551"]
    remap = f"-ffile-prefix-map={work.as_posix()}=."
    cmd.extend(["-DCMAKE_C_FLAGS=" + remap, "-DCMAKE_CXX_FLAGS=" + remap])
    if WINDOWS:
        cmd += ["-G", "MinGW Makefiles"]
    for step in [cmd, ["cmake", "--build", "build", "--target", "llama", "--parallel", str(args.jobs)]]:
        with (work / "compile.log").open("ab") as log:
            result = subprocess.run(step, cwd=work, stdout=log, stderr=subprocess.STDOUT, timeout=5400,
                                    env=dict(os.environ, SOURCE_DATE_EPOCH="946684800"))
        if result.returncode:
            raise RuntimeError(f"llama.cpp build failed. See {log.name}")
    archives = []
    for name in ("llama", "ggml", "ggml-cpu", "ggml-base"):
        archives.append(next(p for p in (work / "build").rglob("*.a") if p.name in (f"lib{name}.a", f"{name}.a")))
    return archives


def link_package(work, cxx, archives):
    package = work / "extlibs/llama"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    for name in ("LICENSE", "AUTHORS"):
        shutil.copy2(work / f"llama.cpp-{VERSION}" / name, package)
    shutil.copytree(work / f"llama.cpp-{VERSION}" / "licenses", package / "licenses")
    link = ["-Wl,--start-group", *archives, "-Wl,--end-group"]
    if WINDOWS:
        exports = re.findall(r"\b(xl_llama_\w+)\(", (package / "include/xl_llama.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_llama_*; local: *; };\n", encoding="ascii")
        link.extend(["-Wl,--version-script=binding.map", "-ldl", "-pthread"])
    command([cxx, "-std=c++17", "-O2", "-DNDEBUG", "-Wall", "-Wextra", "-shared", "-s",
             "-I", package / "include", "-I", XL.parent / "include", "-I", f"llama.cpp-{VERSION}/include",
             "-I", f"llama.cpp-{VERSION}/ggml/include",
             BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "llama", "version": "2.1.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/model.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def build(work, args):
    path = work.parent / "downloads" / f"llama.cpp-{VERSION}.tar.gz"
    url = f"https://codeload.github.com/ggml-org/llama.cpp/tar.gz/refs/tags/{VERSION}"
    download(path, url, DIGEST, args.fetch)
    with tarfile.open(path) as tar:
        tar.extractall(work, filter="data")
    archive = compile_llama(work, args)
    return link_package(work, args.cxx, archive)


def errors(case, source):
    raw = source.read_bytes()
    (case / "invalid.gguf").write_bytes(b"not a model" * 16)
    (case / "short.gguf").write_bytes(raw[:len(raw) // 2])


def read_fixture(path):
    # The oracle is deliberately limited to the pinned little-endian GGUF fixture.
    with open(path, "rb") as data:
        def take(fmt):
            return struct.unpack("<" + fmt, data.read(struct.calcsize("<" + fmt)))[0]

        def string():
            return data.read(take("Q"))

        def value(kind):
            if kind == 8:
                return string()
            if kind == 9:
                typ, length = take("I"), take("Q")
                return [value(typ) for _ in range(length)]
            return take("BbHhIif?xxQqd"[kind])

        if data.read(4) != b"GGUF" or take("I") != 3:
            raise ValueError("Expected GGUF v3")
        count, pairs = take("Q"), take("Q")
        meta = {string().decode(): value(take("I")) for _ in range(pairs)}
        tensors = {}
        for _ in range(count):
            name, rank = string().decode(), take("I")
            shape = tuple(reversed([take("Q") for _ in range(rank)]))
            tensors[name] = (shape, take("I"), take("Q"))
        start = (data.tell() + 31) // 32 * 32
        return meta, tensors, start

def oracle(path):
    # Full-sequence inference for stories260K in NumPy, without llama.cpp,
    # quantized kernels, or a cache. K and V are rounded like the CPU cache.
    meta, tensors, start = read_fixture(path)
    blob = path.read_bytes()
    weights = {}
    for name, (shape, kind, offset) in tensors.items():
        if kind != 0:
            raise ValueError("Reference fixture must have float32 weights")
        raw = np.frombuffer(blob, "<f4", math.prod(shape), start + offset)
        weights[name] = raw.reshape(shape).astype(np.float64)
    heads = meta["llama.attention.head_count"]
    groups = meta["llama.attention.head_count_kv"]
    width = meta["llama.embedding_length"] // heads
    eps = meta["llama.attention.layer_norm_rms_epsilon"]

    def norm(x, scale):
        return x * scale / np.sqrt(np.mean(x * x, axis=1, keepdims=True) + eps)

    def logits(ids):
        n = len(ids)
        x = weights["token_embd.weight"][ids]
        angles = np.outer(np.arange(n), 10000.0 ** (-np.arange(0, width, 2) / width))
        rotation = np.exp(1j * angles[:, None, :])

        def rope(values):
            pairs = values.reshape(n, -1, width // 2, 2)
            rotated = (pairs[..., 0] + 1j * pairs[..., 1]) * rotation
            return np.stack((rotated.real, rotated.imag), axis=-1).reshape(n, -1, width)

        for i in range(meta["llama.block_count"]):
            def w(key):
                return weights[f"blk.{i}.{key}.weight"]

            hidden = norm(x, w("attn_norm"))
            q = rope(hidden @ w("attn_q").T)
            k = rope(hidden @ w("attn_k").T)
            v = (hidden @ w("attn_v").T).reshape(n, groups, width)
            k, v = [np.repeat(t.astype(np.float16).astype(np.float64), heads // groups, axis=1) for t in (k, v)]
            scores = np.einsum("ihd,jhd->hij", q, k) / np.sqrt(width)
            scores[:, np.triu(np.ones((n, n), dtype=bool), k=1)] = -np.inf
            scores = np.exp(scores - np.max(scores, axis=-1, keepdims=True))
            probs = scores / scores.sum(axis=-1, keepdims=True)
            attention = np.einsum("hij,jhd->ihd", probs, v)
            x += attention.reshape(n, -1) @ w("attn_output").T
            hidden = norm(x, w("ffn_norm"))
            gate = hidden @ w("ffn_gate").T
            active = gate / (1 + np.exp(-gate))
            x += (active * (hidden @ w("ffn_up").T)) @ w("ffn_down").T
        return norm(x[-1:], weights["output_norm.weight"])[0] @ weights["output.weight"].T

    return logits


def references(path):
    # Known token sequences include BOS and the UTF-8 byte fallback for 你好.
    evaluate = oracle(path)
    results = []
    for prompt in ([1, 403, 407, 261, 378], [1, 410, 231, 192, 163, 232, 168, 192], [1, 320, 417, 443]):
        continuation = []
        for _ in range(16):
            continuation.append(int(evaluate(prompt + continuation).argmax()))
        results.append((prompt, continuation, evaluate(prompt)))
    return results


def compare(cases, mode, reference):
    case = cases["generation.xl"]
    path = case / (mode + ".f32")
    values = np.fromfile(path, dtype="<f4").reshape(len(reference), 512)
    records = (case / (mode + ".jsonl")).read_text("utf-8").splitlines()
    errors = []
    for raw, actual, (prompt, continuation, wanted) in zip(records, values, reference, strict=True):
        if json.loads(raw) != {"input": prompt, "tokens": continuation, "stream": continuation}:
            raise ValueError(f"{mode} tokenization or greedy generation mismatch")
        errors.append(float(np.max(np.abs(actual - wanted))))
    if not all(error < 0.02 for error in errors):
        raise ValueError(f"{mode} logits exceed the independent reference tolerance")
    ids = json.loads((cases["quantized.xl"] / (mode + ".json")).read_text("utf-8"))
    expected = [29892, 727, 471, 263, 2217, 7826, 4257, 365, 2354, 29889, 2296, 18012, 304, 1708, 5377, 322]
    if ids != expected:
        raise ValueError(f"{mode} quantized model regression")
    return {"values": int(values.size), "maxAbsoluteError": max(errors), "sha256": sha(path),
            "greedyTokens": sum(len(r[1]) for r in reference), "quantizedTokens": len(ids),
            "streamedGreedyTokens": sum(len(r[1]) for r in reference), "streamedQuantizedTokens": len(ids)}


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
    work = Path(tempfile.mkdtemp(prefix=f"llama-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_llama_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    if not 1 <= args.jobs <= 32:
        parser.error("Choose 1 to 32 compiler jobs")
    paths = []
    for name, digest in MODELS.items():
        path = base / "downloads" / name
        download(path, MODEL_URL + name, digest, args.fetch)
        paths.append(path)
    small, quantized = paths
    archive, package = build(work, args)
    cases = {}

    def prepare(case, source):
        cases[source.name] = case
        if source.name == "errors.xl":
            errors(case, small)
            return [str(small)]
        if source.name in ("story.xl", "stream.xl"):
            return [str(small)]
        if source.name == "generation.xl":
            local = case / "故事.gguf"
            shutil.copy2(small, local)
            return lambda mode: [str(local), mode]
        if source.name == "quantized.xl":
            return lambda mode: [str(quantized), mode]
        return []

    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare)
    reference = references(small)
    outputs = {mode: compare(cases, mode, reference) for mode in ("jit", "aot")}
    if outputs["jit"] != outputs["aot"] or any(sha(p) != MODELS[p.name] for p in paths):
        raise ValueError("JIT and AOT differ or model inputs changed")
    report = {
        "name": "llama", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": VERSION, "sha256": DIGEST},
        "cc": command([args.cc, "--version"], work).splitlines()[0],
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "cmake": command(["cmake", "--version"], work).splitlines()[0],
        "native": tree(package / "native"), "builders": builders,
        "models": {"url": MODEL_URL, "sha256": MODELS, "packaged": False},
        "reference": {"numpy": np.__version__, "outputs": outputs},
        "checks": ["check", "JIT", "AOT", "GGUF CPU inference with external float32 and Q4_0 models",
                   "independent NumPy forward pass, 1536 logits and 48 greedy tokens, quantized regression",
                   "BOS and UTF-8 round trips, multi-batch prompt, seeded sampling and context reset",
                   "streamed tokens vs NumPy greedy decode, seeded sampling, EOG at both chunk boundaries",
                   "cancellation, context ownership, prompt batching, Q4_0 stream after closing the model",
                   "truncated weights, invalid IDs and sampling parameters, context exhaustion and close"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"llama-{PLATFORM}-repeat-", dir=base))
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
