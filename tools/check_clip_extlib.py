"""Verify CLIP ViT-B/32 image/text retrieval with ONNX Runtime and held-out photographs."""
import argparse
import hashlib
import json
from pathlib import Path
import platform
import re
import shutil
import sys
import tempfile
import urllib.request
import zipfile

import numpy as np
from PIL import Image

from check_ml_extlibs import (ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
                              sha, tree, verify)


BINDING = ROOT / "lib/bindings/clip"
LIBRARY = "xlang_clip.dll"
RUNTIME = "xlang_clip_ort.dll"
ORT = "1.24.1"
BUNDLE = f"onnxruntime-win-x64-{ORT}.zip"
ZIP_URL = f"https://github.com/microsoft/onnxruntime/releases/download/v{ORT}/{BUNDLE}"
PHOTO_URL = "https://raw.githubusercontent.com/scikit-image/scikit-image/v0.23.2/skimage/data/"
ZIP_SHA = "c72736c16442cad417ee4f45e3e2fbd10778e70a0fc1cb0e86f028d766e525af"
MODEL_URL = ("https://huggingface.co/Xenova/clip-vit-base-patch32/resolve/"
             "6b7c523703ae26e39be4b03774966f8571c7f523/")
MODELS = {
    "onnx/text_model_quantized.onnx": "73baab855d406190da9faa498cfedf65f15cf309f4cc7385b7b032e6d08e5c3a",
    "onnx/vision_model_quantized.onnx": "583fd1110a514667812fee7d684952aaf82a99b959760c8d7dca7e0ab9839299",
    "tokenizer.json": "f7f3b7af117d467b58374797691a6438d3e6b9e9cef800dfd5dced7f697a90cd",
    "preprocessor_config.json": "6f638fb9401a6d6296feff533ee7efe657b787c49f954f82f5906b36ef2a1b1f",
}
PHOTOS = {
    "coffee.png": "cc02f8ca188b167c775a7101b5d767d1e71792cf762c33d6fa15a4599b5a8de7",
    "chelsea.png": "596aa1e7cb875eb79f437e310381d26b338a81c2da23439704a73c4651e8c4bb",
    "rocket.jpg": "c2dd0de7c538df8d111e479619b129464d0269d0ae5fd18ca91d33a7fdfea95c",
}
PYPI = "https://files.pythonhosted.org/packages/"
WHEELS = {
    "ff/37/5beb65270864037d5c8fb25cfe6b23c48b618d1f4d06022d425cbf29bd9c/onnxruntime-1.24.1-cp312-cp312-win_amd64.whl":
        "df0af2f1cfcfff9094971c7eb1d1dfae7ccf81af197493c4dc4643e4342c0946",
    "65/71/0670843133a43d43070abeb1949abfdef12a86d490bea9cd9e18e37c5ff7/tokenizers-0.22.2-cp39-abi3-win_amd64.whl":
        "c9ea31edff2968b44a88f97d784c2f16dc0729b8b143ed004699ebca91f05c48",
}
TOKEN_REPORT = ROOT / "dev/release-materials/provenance/core-ml-tokenizers-batch-win-x64-20261228.json"


def download(path, url, expected, fetch):
    if not path.exists() and fetch:
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=600) as response:
            content = response.read(128 * 1024 * 1024)
        if hashlib.sha256(content).hexdigest() != expected:
            raise ValueError(f"Unexpected response from {url}")
        with path.open("xb") as stream:
            stream.write(content)
    if not path.is_file() or sha(path) != expected:
        raise ValueError(f"Need {path} with SHA-256 {expected} from {url}")
    return path


def link(work, package, ort, cxx):
    native = package / "native"
    native.mkdir(parents=True)
    lib = native / LIBRARY
    shutil.copy2(ort / "lib/onnxruntime.dll", native / RUNTIME)
    shutil.copy2(ort / "LICENSE", package)
    shutil.copy2(ort / "ThirdPartyNotices.txt", package)
    # A private import prevents Windows' system onnxruntime.dll from taking precedence.
    (work / "ort.def").write_text(f"LIBRARY {RUNTIME}\nEXPORTS\nOrtGetApiBase\n", encoding="ascii")
    command(["dlltool", "-d", "ort.def", "-l", "libort.a"], work)
    symbols = re.findall(r"\b(xl_clip_\w+)\(", (package / "include/xl_clip.h").read_text())
    (work / "binding.def").write_text("EXPORTS\n" + "\n".join(symbols) + "\n", encoding="ascii")
    command([cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-DNDEBUG", "-shared", "-static", "-s",
             "-ffile-prefix-map=" + work.as_posix() + "=.", "-Wl,--no-insert-timestamp",
             "-I", package / "include", "-I", XL.parent / "include", "-I", ort / "include",
             BINDING / "native/binding.cc", "libort.a", "-lole32", "-lwindowscodecs", "-luuid",
             "binding.def", "-o", lib.relative_to(work)], work)
    return lib


def manifest(package, lib):
    spec = "native/" + LIBRARY
    data = {
        "name": "clip", "version": "2.0.1", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/model.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": ["native/" + RUNTIME, spec],
        "dependencies": [{"name": "tokenizers", "version": "2.1.0", "abiVersion": "1"}],
        "native": {"singleton": True, "loadName": lib.name, "version": ORT,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def build(work, args):
    package = work / "extlibs/clip"
    for folder in ("include", "src", "test", "examples"):
        shutil.copytree(BINDING / folder, package / folder)
    shutil.copy2(BINDING / "README.md", package)
    cache = work.parent / "downloads"
    bundle = download(cache / ("clip-" + BUNDLE), ZIP_URL, ZIP_SHA, args.fetch)
    with zipfile.ZipFile(bundle) as z:
        z.extractall(work)
    lib = link(work, package, work / BUNDLE[:-4], args.cxx)
    manifest(package, lib)
    return archive_package(package, work)


def dependency(work, args):
    report = json.loads(TOKEN_REPORT.read_text(encoding="utf-8"))
    archive = args.tokenizers or Path(report["archive"])
    if not archive.is_file() or sha(archive) != report["archiveSha256"]:
        raise ValueError(f"Pass --tokenizers with a tokenizers 2.1.0 ZIP matching {TOKEN_REPORT}")
    with zipfile.ZipFile(archive) as z:
        z.extractall(work / "unpacked")
    return work / "unpacked/extlibs/tokenizers/native/xlang_tokenizers.dll", report["archiveSha256"]


def fixtures(work, fetch):
    cache = work.parent / "downloads"
    folder = work / "python"
    for suffix, digest in WHEELS.items():
        path = download(cache / Path(suffix).name, PYPI + suffix, digest, fetch)
        with zipfile.ZipFile(path) as z:
            z.extractall(folder)
    sys.path.insert(0, str(folder))
    import onnxruntime as rt
    import tokenizers as tk
    if not all(Path(module.__file__).resolve().is_relative_to(folder) for module in (rt, tk)):
        raise RuntimeError("Expected external reference wheels")
    models = [download(cache / ("clip-vit-b32-" + Path(k).name), MODEL_URL + k + "?download=true", v, fetch)
              for k, v in MODELS.items()]
    photos = [download(cache / ("clip-" + k), PHOTO_URL + k, v, fetch) for k, v in PHOTOS.items()]
    config = json.loads(models[3].read_text("utf-8"))
    if not np.allclose(config["image_mean"], MEAN) or not np.allclose(config["image_std"], STD):
        raise ValueError("Image normalization differs from the model")
    return models, photos, reference(rt, tk, models, photos)


LABELS = ["a photo of a cup of coffee", "a photo of a cat", "a photo of a rocket"]
MEAN = np.array([0.48145466, 0.4578275, 0.40821073], dtype=np.float32)
STD = np.array([0.26862954, 0.26130258, 0.27577711], dtype=np.float32)


def pixels(path):
    with Image.open(path) as photo:
        rgb = photo.convert("RGB")
    width, height = rgb.size
    short = min(width, height)
    larger = rgb.resize((width * 224 // short, height * 224 // short), Image.Resampling.BICUBIC)
    left, top = (larger.width - 224) // 2, (larger.height - 224) // 2
    cropped = np.array(larger.crop((left, top, left + 224, top + 224)), dtype=np.float32)
    return ((cropped / 255 - MEAN) / STD).transpose(2, 0, 1)[None]


def normalized(x):
    return x / np.linalg.norm(x, axis=-1, keepdims=True)


def reference(rt, tk, models, photos):
    options = rt.SessionOptions()
    options.intra_op_num_threads = 1
    options.inter_op_num_threads = 1
    tokenizer = tk.Tokenizer.from_file(str(models[2]))
    tokenizer.enable_truncation(max_length=77)
    tokenizer.enable_padding(length=77, pad_id=49407)
    tokens = [tokenizer.encode(caption).ids for caption in LABELS]
    text, vision = [rt.InferenceSession(str(p), options, providers=["CPUExecutionProvider"]) for p in models[:2]]
    texts = [text.run(["text_embeds"], {"input_ids": np.array([ids], dtype=np.int64)})[0][0] for ids in tokens]
    images = [vision.run(["image_embeds"], {"pixel_values": pixels(p)})[0][0] for p in photos]
    return normalized(np.stack(texts)), normalized(np.stack(images))


def compare(path, reference_vectors):
    features = np.stack([json.loads(line) for line in path.read_text("utf-8").splitlines()])
    if features.shape != (6, 512) or not np.allclose(np.linalg.norm(features, axis=1), 1, atol=2e-6):
        raise ValueError("Invalid feature shape or norm")
    matched = np.sum(features * np.vstack(reference_vectors), axis=1)
    # WIC and Pillow use different JPEG decoders. Check PNG and text more tightly.
    if not np.all(matched[:5] > 0.99999) or not matched[5] > 0.99:
        raise ValueError(f"Feature mismatch: {matched}")
    scores = features[3:] @ features[:3].T
    if any(scores.argmax(axis=axis).tolist() != [0, 1, 2] for axis in (0, 1)):
        raise ValueError("Unexpected cross-modal ranking")
    return {"features": int(features.size), "cosines": matched.tolist(),
            "imageTextScores": scores.tolist(), "sha256": sha(path)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--tokenizers", type=Path, help="Verified tokenizers 2.1.0 archive")
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info[:2] != (3, 12):
        parser.error("Choose an external work directory and Python 3.12")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"clip-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_clip_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work, args)
    tokenizer, token_digest = dependency(work, args)
    models, photos, vectors = fixtures(work, args.fetch)
    paths = [str(p) for p in models[:3]]
    cases = []

    def prepare(case, source):
        if source.name == "classify.xl":
            return paths + [str(photos[1])]
        if source.name == "errors.xl":
            return paths
        if source.name == "matching.xl":
            cases.append(case)
            for path, name in zip(photos, PHOTOS, strict=True):
                shutil.copy2(path, case / name)
            with Image.open(photos[0]) as photo:
                (case / "coffee.rgb").write_bytes(photo.convert("RGB").tobytes())
            return lambda mode: paths + [mode + ".jsonl"]
        return []

    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare,
                   companions=[package / "native" / RUNTIME, tokenizer])
    case, = cases
    outputs = {mode: compare(case / f"{mode}.jsonl", vectors) for mode in ("jit", "aot")}
    if outputs["jit"] != outputs["aot"]:
        raise ValueError("Different JIT and AOT features")
    report = {
        "name": "clip", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": ORT, "url": ZIP_URL, "sha256": ZIP_SHA},
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "native": tree(package / "native"), "builders": builders,
        "dependency": {"name": "tokenizers", "version": "2.1.0", "archiveSha256": token_digest},
        "models": {"url": MODEL_URL, "sha256": MODELS, "packaged": False},
        "reference": {"wheels": WHEELS, "pillow": Image.__version__, "numpy": np.__version__,
                      "photos": PHOTOS, "source": PHOTO_URL, "outputs": outputs},
        "checks": ["check", "JIT", "AOT", "CLIP ViT-B/32 CPU text and image features vs Python ONNX Runtime",
                   "Pillow preprocessing, WIC PNG and JPEG, raw RGB8 and both retrieval directions",
                   "swapped graphs, bad dimensions, invalid image, tokenizer truncation and resource lifetime"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"clip-{PLATFORM}-repeat-", dir=base))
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
