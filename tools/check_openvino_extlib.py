"""Package the OpenVINO CPU runtime and check IR and ONNX inference."""
import argparse
import json
import math
from pathlib import Path
import platform
import re
import shutil
import struct
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile

from check_ml_extlibs import (ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/openvino"
LIBRARY = "xlang_openvino.dll"
VERSION = "2025.4.1"
URL = ("https://files.pythonhosted.org/packages/64/c2/"
       "582bd6d01fc6588bfe35c0f363d294a54daa4587cafe30e932fa51420d04/"
       "openvino-2025.4.1-20426-cp312-cp312-win_amd64.whl")
DIGEST = "c50293d1463698012eaa526dcc83f841b85a3f4952eea4c9445c83e0346f8e80"
RUNTIME = ["tbb12.dll", "openvino.dll", "openvino_c.dll"]
PLUGINS = ["openvino_intel_cpu_plugin.dll", "openvino_ir_frontend.dll", "openvino_onnx_frontend.dll"]
NOTICES = ["LICENSE", "licensing/runtime-third-party-programs.txt", "licensing/onednn_third-party-programs.txt",
           "licensing/onetbb_third-party-programs.txt"]


def build(work, args):
    path = work.parent / "downloads" / URL.rsplit("/", 1)[1]
    download(path, URL, DIGEST, args.fetch)
    package = work / "extlibs/openvino"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    with zipfile.ZipFile(path) as wheel:
        for name in wheel.namelist():
            if name.startswith("openvino/include/openvino/c/") and name.endswith(".h"):
                wheel.extract(name, work)
        api = wheel.extract("openvino/libs/openvino_c.lib", work)
        for name in RUNTIME + PLUGINS:
            (lib.parent / name).write_bytes(wheel.read("openvino/libs/" + name))
        for item in NOTICES:
            dest = package / item
            dest.parent.mkdir(exist_ok=True)
            dest.write_bytes(wheel.read(f"openvino-{VERSION}.dist-info/licenses/{item}"))

    header = (package / "include/xl_openvino.h").read_text(encoding="utf-8")
    exports = re.findall(r"\b(xl_ov_\w+)\(", header)
    (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
    command([args.cxx, "-std=c++17", "-O2", "-DNDEBUG", "-Wall", "-Wextra", "-shared", "-s",
             "-I", package / "include", "-I", XL.parent / "include", "-I", "openvino/include",
             BINDING / "native/binding.cc", api, "-static", "-Wl,--no-insert-timestamp", "binding.def",
             "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "openvino", "version": "2.1.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/model.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": ["native/" + name for name in RUNTIME] + [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


WEIGHTS = [(i % 7 - 3) / 4 for i in range(12)]
BIAS = [0.125, -0.25, 0.5]


def classifier(dynamic=False):
    net = ET.Element("net", name="classifier", version="11")
    layers = ET.SubElement(net, "layers")
    edges = ET.SubElement(net, "edges")

    def port(parent, index, dims, **attrs):
        node = ET.SubElement(parent, "port", id=str(index), precision="FP32", **attrs)
        for dim in dims:
            ET.SubElement(node, "dim").text = str(dim)

    def layer(kind, name, shape, sources=(), **data):
        index = str(len(layers))
        node = ET.SubElement(layers, "layer", id=index, name=name, type=kind, version="opset1")
        if kind in ("Const", "Parameter"):
            data.update(element_type="f32", shape=",".join(map(str, shape)))
        if data:
            ET.SubElement(node, "data", **data)
        if sources:
            inputs = ET.SubElement(node, "input")
            for i, (src, output, dims) in enumerate(sources):
                port(inputs, i, dims)
                ET.SubElement(edges, "edge", {"from-layer": src, "from-port": output,
                                              "to-layer": index, "to-port": str(i)})
        if shape:
            port(ET.SubElement(node, "output"), len(sources), shape, names=name)
        return index, str(len(sources)), shape

    batch = -1 if dynamic else 2
    x = layer("Parameter", "data", (batch, 4))
    if dynamic:
        layers[0].find("data").set("shape", "1..8,4")
    weights = layer("Const", "weights", (4, 3), offset="0", size="48")
    bias = layer("Const", "bias", (3,), offset="48", size="12")
    y = layer("MatMul", "linear", (batch, 3), (x, weights), transpose_a="false", transpose_b="false")
    z = layer("Add", "biased", (batch, 3), (y, bias), auto_broadcast="numpy")
    probs = layer("SoftMax", "prob", (batch, 3), (z,), axis="1")
    layer("Result", "result", (), (probs,))
    return ET.tostring(net, encoding="utf-8")


def write_ir(case):
    weights = struct.pack("<15f", *WEIGHTS, *BIAS)
    (case / "分类.xml").write_bytes(classifier())
    (case / "批量.xml").write_bytes(classifier(dynamic=True))
    (case / "分类.bin").write_bytes(weights)
    (case / "short.bin").write_bytes(weights[:-4])


DYNAMIC_BATCHES = (1, 4, 8, 2, 7)


def expected(batch=2, steps=32):
    for step in range(steps):
        values = [((i * 3 + 11 * step) % 41 - 20) / 8 for i in range(batch * 4)]
        for start in range(0, len(values), 4):
            logits = [BIAS[j] + sum(values[start + i] * WEIGHTS[3 * i + j] for i in range(4)) for j in range(3)]
            exp = [math.exp(v - max(logits)) for v in logits]
            yield from (v / sum(exp) for v in exp)


def compare(path, dynamic=False):
    reference = (v for batch in DYNAMIC_BATCHES for v in expected(batch, 4)) if dynamic else expected()
    values = [v for v, in struct.iter_unpack("<f", path.read_bytes())]
    errors = [abs(got - ref) for got, ref in zip(values, reference, strict=True)]
    if not all(e <= 2e-6 for e in errors):
        raise ValueError(f"{path} does not match reference classifier")
    return {"values": len(values), "maxAbsoluteError": max(errors), "sha256": sha(path)}


def arithmetic(dtype=1, dynamic=False, variable_width=False, scalar=False):
    """ONNX IR 8, opset 13. Both inputs feed Add and Sub. All fields are tiny."""
    def varint(n):
        return bytes([n]) if n < 128 else bytes([128 + n % 128]) + varint(n >> 7)

    def field(tag, value):
        if isinstance(value, int):
            return varint(tag << 3) + varint(value)
        if isinstance(value, str):
            value = value.encode()
        return varint(tag << 3 | 2) + varint(len(value)) + value

    def tensor(name):
        batch = field(2, "n") if dynamic else field(1, 2)
        width = field(2, "m") if variable_width else field(1, 3)
        shape = b"" if scalar else field(1, batch) + field(1, width)
        return field(1, name) + field(2, field(1, field(1, dtype) + field(2, shape)))

    def node(op, output):
        return field(1, field(1, "left") + field(1, "right") + field(2, output) + field(4, op))

    graph = node("Add", "sum") + node("Sub", "difference") + field(2, "arithmetic")
    graph += field(11, tensor("left")) + field(11, tensor("right"))
    graph += field(12, tensor("sum")) + field(12, tensor("difference"))
    return field(1, 8) + field(7, graph) + field(8, field(1, "") + field(2, 13))


def write_onnx(case):
    (case / "ops.onnx").write_bytes(arithmetic())
    (case / "integers.onnx").write_bytes(arithmetic(dtype=6))
    (case / "dynamic.onnx").write_bytes(arithmetic(dynamic=True))
    (case / "matrix.onnx").write_bytes(arithmetic(dynamic=True, variable_width=True))
    (case / "scalar.onnx").write_bytes(arithmetic(scalar=True))
    (case / "inputs.f32").write_bytes(struct.pack("<12f", *range(12)))
    (case / "inf.f32").write_bytes(struct.pack("<12f", *range(11), math.inf))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"openvino-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_openvino_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work, args)
    runs = {}

    def prepare(case, source):
        if source.name in ("errors.xl", "inference.xl", "dynamic.xl"):
            write_ir(case)
        if source.name in ("errors.xl", "multi.xl"):
            write_onnx(case)
        if source.name == "multi.xl":
            runs["onnx"] = case
        if source.name in ("inference.xl", "dynamic.xl"):
            runs["ir" if source.name == "inference.xl" else "dynamic"] = case
            return lambda mode: [f"{mode}.bin"]
        return []

    companions = [package / "native" / name for name in RUNTIME + PLUGINS]
    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare, companions=companions)
    case = runs["ir"]
    outputs = {mode: compare(case / f"{mode}.bin") for mode in ("jit", "aot")}
    shaped = runs["dynamic"]
    specialized = {mode: compare(shaped / f"{mode}.bin", dynamic=True) for mode in ("jit", "aot")}
    report = {
        "name": "openvino", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": VERSION, "url": URL, "sha256": DIGEST},
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "native": tree(package / "native"), "builders": builders,
        "reference": {"ir": sha(case / "分类.xml"), "weights": sha(case / "分类.bin"),
                      "onnx": sha(runs["onnx"] / "ops.onnx"), "batches": 32, "outputs": outputs,
                      "dynamic": {"ir": sha(shaped / "批量.xml"), "rows": DYNAMIC_BATCHES,
                                  "stepsPerSize": 4, "outputs": specialized,
                                  "onnx": sha(runs["onnx"] / "dynamic.onnx"), "onnxRows": [1, 3, 17],
                                  "matrix": sha(runs["onnx"] / "matrix.onnx"),
                                  "scalar": sha(runs["onnx"] / "scalar.onnx")}},
        "checks": ["check", "JIT", "AOT", "CPU plugin, IR v11 MatMul, bias, Softmax vs Python",
                   "ONNX two-input Add and Sub, two outputs, float arrays and packed bytes",
                   "specialize bounded dynamic IR and two-input dynamic ONNX, reject invalid and oversized shapes",
                   "malformed files, unresolved or integer ports, invalid inputs, independent result lifetime"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"openvino-{PLATFORM}-repeat-", dir=base))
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
