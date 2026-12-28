"""Check optional SentenceEncoder inference against the pinned Python ONNX and tokenizer wheels."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import zipfile

import numpy as np

from check_clip_extlib import PYPI, TOKEN_REPORT, WHEELS, dependency, download
from check_ml_extlibs import XL, command, sha, tree


REVISION = "1110a243fdf4706b3f48f1d95db1a4f5529b4d41"
URL = f"https://huggingface.co/sentence-transformers/all-MiniLM-L6-v2/resolve/{REVISION}/"
FILES = {
    "onnx/model.onnx": "6fd5d72fe4589f189f8ebc006442dbb529bb7ce38f8082112682524616046452",
    "tokenizer.json": "be50c3628f2bf5bb5e3a7f17b1f74611b2561a3a27eeab05e5aa30f411572037",
}
FLAG = "-DXL_EMBEDDINGS_ONNX"
SENTENCES = ["A dog is playing outside.", "Dogs run.", "", "Hello, 世界!",
             "  A  puppy  plays in the park. ", "It is snowing.", "Numbers: 1234.56"]


def reference(rt, tk, graph, vocabulary):
    """Use the upstream Python wheels for tokenization and CPU inference."""
    session = rt.InferenceSession(str(graph), providers=["CPUExecutionProvider"])
    tokenizer = tk.Tokenizer.from_file(str(vocabulary))
    tokenizer.enable_padding(pad_id=tokenizer.token_to_id("[PAD]"), pad_token="[PAD]")

    def infer(texts, limit):
        tokenizer.enable_truncation(max_length=limit)
        items = tokenizer.encode_batch(texts)
        feed = {port: np.array([getattr(row, field) for row in items], dtype=np.int64)
                for port, field in [("input_ids", "ids"), ("attention_mask", "attention_mask"),
                                    ("token_type_ids", "type_ids")]}
        hidden = session.run(["last_hidden_state"], feed)[0].astype(np.float64)
        return hidden, feed["attention_mask"][:, :, None]

    def pool(mode, batch, normalize=True):
        hidden, mask = batch
        if mode == "cls":
            output = hidden[:, 0, :]
        elif mode == "max":
            output = np.max(np.where(mask, hidden, -np.inf), axis=1)
        else:
            output = (mask * hidden).sum(axis=1) / mask.sum(axis=1)
        return output / np.linalg.norm(output, axis=1, keepdims=True) if normalize else output

    data = infer(SENTENCES, 32)
    short = infer([SENTENCES[1]], 32)
    raw = infer([SENTENCES[0]], 32)
    truncated = infer(["hello world " * 64], 32)
    pairs = [("A dog", "outside"), ("", "空"), ("茶", ""), ("hello world " * 64, "Hello"), ("café", "cafe")]
    paired = [infer(pairs[i:i + 2], 32) for i in range(0, len(pairs), 2)]
    unscaled = infer([("red", "blue")], 32)
    rows = []
    for mode in ("mean", "cls", "max"):
        rows.extend([pool(mode, data), pool(mode, short), pool(mode, raw, False), pool(mode, truncated)])
        rows.extend(pool(mode, batch) for batch in paired)
        rows.append(pool(mode, unscaled, False))
        if mode == "mean":
            rows.extend(pool(mode, infer(SENTENCES[i:i + 3], 32)) for i in range(0, len(SENTENCES), 3))
    rows.append(pool("mean", infer(["dog cat " * 256], 256)))
    return np.vstack(rows)


def compare_vectors(output, expected):
    got = np.array([json.loads(line) for line in output.splitlines()], dtype=np.float64)
    if got.shape != expected.shape or not np.isfinite(got).all():
        raise ValueError(f"Expected {expected.shape} finite values, got {got.shape}")
    error = np.max(np.abs(got - expected))
    if error > 1e-5:
        raise ValueError(f"Transformer embeddings differ from the CPU reference: {error}")
    return {"sentences": len(got), "dimensions": got.shape[1], "components": got.size,
            "maxAbsoluteError": float(error)}


def verify_transformer(work, package, args):
    cache = work.parent / "downloads"
    graph, vocabulary = [download(cache / ("all-MiniLM-L6-v2-" + Path(k).name), URL + k, v, args.fetch)
                         for k, v in FILES.items()]
    folder = work / "python"
    for suffix, digest in WHEELS.items():
        path = download(cache / Path(suffix).name, PYPI + suffix, digest, args.fetch)
        with zipfile.ZipFile(path) as z:
            z.extractall(folder)
    sys.path.insert(0, str(folder))
    import onnxruntime as rt
    import tokenizers as tk
    if not all(Path(module.__file__).resolve().is_relative_to(folder) for module in (rt, tk)):
        raise RuntimeError("Expected the pinned external wheels")
    expected = reference(rt, tk, graph, vocabulary)
    tokenizer, digest = dependency(work, args)
    runtime = XL.parent / "extlibs/onnxruntime"
    driver = runtime / "bin/onnxruntime_xlang.dll"
    identity = tree(runtime)
    if not driver.is_file() or not (driver.parent / "onnxruntime.dll").is_file():
        raise ValueError("The local Windows SDK needs onnxruntime and its matching DLLs")
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent), ONNXRUNTIME_XLANG_DLL=str(driver),
               PATH=str(driver.parent) + os.pathsep + os.environ["PATH"])
    # A small, valid Identity model with incompatible float32 ports.
    wrong = work / "echo.onnx"
    wrong.write_bytes(bytes.fromhex(
        "08083a5a0a190a0773616d706c657312046563686f22084964656e74697479120a786c616e675f6563686f"
        "5a190a0773616d706c6573120e0a0c080112080a0208010a020802"
        "62160a046563686f120e0a0c080112080a0208010a0208024202100d"))
    tests, results = [], {}
    for name in ("sentences", "transformer"):
        script = package / "integration" / (name + ".xl")
        case = work / name
        case.mkdir()
        binary = case / "test.exe"
        params = [graph, vocabulary] + ([wrong] if name == "transformer" else [])
        metadata = json.loads(command([XL, "check", script, FLAG, "--json", "--source-report"], case, env))
        report = metadata["sourceReport"]
        paths = {Path(f["path"]).resolve() for f in report["files"]}
        required = [package, package.parent / "tokenizers", runtime]
        if name == "sentences":
            required.append(package.parent / "vectordb")
        if not report["complete"] or any((p / "xlang.package.json") not in paths for p in required):
            raise ValueError(f"Unexpected model dependencies for {name}")
        jit = command([XL, "run", script, FLAG, "--", *params], case, env)
        command([XL, "build", script, FLAG, "-o", binary], case, env)
        shutil.copy2(tokenizer, case)
        aot = command([binary, *params], case, dict(env, XLANG_PACKAGE_PATH=""))
        if name == "sentences":
            if jit != "dog\n" or jit != aot:
                raise ValueError("Expected the puppy query to retrieve the dog sentence")
        else:
            results = {mode: compare_vectors(output, expected) for mode, output in [("JIT", jit), ("AOT", aot)]}
        tests.append({"source": script.name, "sha256": sha(script), "define": FLAG})
        print("PASS check JIT AOT", script.name, flush=True)
    if tree(runtime) != identity:
        raise ValueError("ONNX Runtime changed during verification")
    return tests, {"model": URL, "sha256": FILES, "pythonWheels": WHEELS, "numpy": np.__version__,
                   "tokenizersArchiveSha256": digest, "tokenizersReport": TOKEN_REPORT.name,
                   "runtimeTreeSha256": hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest(),
                   "runtimeDllSha256": {p.name: sha(p) for p in driver.parent.glob("*.dll")},
                   "pooling": ["mean", "cls", "max"], "maxTokens": [32, 256], "atol": 1e-5,
                   "retrieved": "dog", "pairVectors": 18, "batchSizes": [2, 3, 4096], "vectors": results}
