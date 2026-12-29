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


# These CPU-only tools build a second graph in the disposable verification directory.
GRAPH_WHEELS = {
    "c7/5e/d1cb16693598a512c2cf9ffe0841d8d8fd2c83ae8e889efd554f5aa427cf/onnx-1.19.1-cp312-cp312-win_amd64.whl":
        "bc7e2e4e163e679721e547958b5a7db875bf822cad371b7c1304aa4401a7c7a4",
    "55/75/bb9bc917d10e9ee13dee8607eb9ab963b7cf8be607c46e7862c748aa2af7/protobuf-6.33.5-cp310-abi3-win_amd64.whl":
        "3093804752167bcab3998bec9f1048baae6e29505adaf1afd14a37bddede533c",
    "f5/f0/0cfadd537c5470378b1b32bd859cf2824972174b51b873c9d95cfd7475a5/ml_dtypes-0.5.4-cp312-cp312-win_amd64.whl":
        "c1a953995cccb9e25a4ae19e34316671e4e2edaebe4cf538229b1fc7109087b7",
    "18/67/36e9267722cc04a6b9f15c7f3441c2363321a3ea07da7ae0c0707beb2a9c/typing_extensions-4.15.0-py3-none-any.whl":
        "f0fa19c6845758ab08074a0cfa8b7aecb71c999ca73d62883bc25cc018c4e548",
}


def sentence_model(graph, output):
    """Move masked pooling into the pinned MiniLM graph, without modifying the input file."""
    import onnx
    from onnx import TensorProto as T, helper as h

    model = onnx.load(graph)
    net = model.graph
    if [v.name for v in net.output] != ["last_hidden_state"] or model.opset_import[0].version != 14:
        raise ValueError("Unexpected MiniLM graph")
    net.initializer.extend([
        h.make_tensor("token_axis", T.INT64, [1], [1]),
        h.make_tensor("last_axis", T.INT64, [1], [2]),
        h.make_tensor("first_token", T.INT64, [], [0]),
        h.make_tensor("columns", T.INT64, [128], list(range(0, 384, 3))),
    ])
    net.node.extend([
        h.make_node("Cast", ["attention_mask"], ["float_mask"], to=T.FLOAT),
        h.make_node("Unsqueeze", ["float_mask", "last_axis"], ["mask3"]),
        h.make_node("Mul", ["last_hidden_state", "mask3"], ["masked_rows"]),
        h.make_node("ReduceSum", ["masked_rows", "token_axis"], ["sum_rows"], keepdims=0),
        h.make_node("ReduceSum", ["mask3", "token_axis"], ["lengths"], keepdims=0),
        h.make_node("Div", ["sum_rows", "lengths"], ["sentence_embedding"]),
        h.make_node("Gather", ["last_hidden_state", "first_token"], ["first_row"], axis=1),
        h.make_node("Gather", ["first_row", "columns"], ["catalog/cls_128"], axis=1),
        h.make_node("Identity", ["input_ids"], ["raw_ids"]),
    ])
    del net.output[:]
    # Put the requested 384-dimensional result last to catch first-output fallbacks.
    net.output.extend([
        h.make_tensor_value_info("catalog/cls_128", T.FLOAT, ["batch_size", 128]),
        h.make_tensor_value_info("raw_ids", T.INT64, ["batch_size", "sequence_length"]),
        h.make_tensor_value_info("sentence_embedding", T.FLOAT, ["batch_size", 384]),
    ])
    onnx.checker.check_model(model)
    onnx.save(model, output)


def compare_model_output(output, expected):
    rows = [json.loads(line) for line in output.splitlines()]
    full, compact = expected
    return {"sentence_embedding": {"vectors": len(full), **component_errors(rows[:len(full)], full)},
            "catalog/cls_128": {"vectors": len(compact), **component_errors(rows[len(full):], compact)}}


def reference(rt, tk, graph, vocabulary):
    """Use the upstream Python wheels for tokenization and CPU inference."""
    settings = rt.SessionOptions()
    settings.intra_op_num_threads = settings.inter_op_num_threads = 1
    session = rt.InferenceSession(str(graph), sess_options=settings, providers=["CPUExecutionProvider"])
    tokenizer = tk.Tokenizer.from_file(str(vocabulary))
    tokenizer.enable_padding(pad_id=tokenizer.token_to_id("[PAD]"), pad_token="[PAD]")

    def infer(texts, limit):
        tokenizer.enable_truncation(max_length=limit)
        return forward(tokenizer.encode_batch(texts))

    def forward(items):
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
    # Python exposes character indices. Convert the covered span to UTF-8
    # offsets independently of the Rust binding and keep original spellings.
    # Compare both exported heads to the original token model and independent NumPy operations.
    direct = [pool("mean", infer(SENTENCES[i:i + 3], 32)) for i in range(0, len(SENTENCES), 3)]
    direct.append(pool("mean", raw, False))
    direct.extend(pool("mean", part) for part in paired)
    direct.append(pool("mean", unscaled, False))
    single = short[0][:, 0, ::3]
    compact = np.vstack([data[0][:, 0, ::3], single / np.linalg.norm(single, axis=1, keepdims=True)])
    tokenizer.no_padding()
    pieces, vectors = [], []
    document = "  Café 北京 🌊! The red train stops near a café. 组合词 and unbreakable happiness, then snow.  "

    def windows(text, mode, overlap, normalize, batch_size):
        tokenizer.enable_truncation(max_length=10, stride=overlap)
        first = tokenizer.encode(text)
        items = [first, *first.overflowing]
        for item in items:
            offsets = [span for span, special in zip(item.offsets, item.special_tokens_mask) if not special]
            start = min(a for a, _ in offsets)
            stop = max(b for _, b in offsets)
            pieces.append({"start": len(text[:start].encode()), "stop": len(text[:stop].encode()),
                           "text": text[start:stop], "tokenCount": len(offsets)})
        for i in range(0, len(items), batch_size):
            batch = items[i:i + batch_size]
            longest = max(len(item.ids) for item in batch)
            for item in batch:
                item.pad(longest, pad_id=tokenizer.token_to_id("[PAD]"), pad_token="[PAD]")
            vectors.append(pool(mode, forward(batch), normalize))

    for mode in ("mean", "cls", "max"):
        windows(document, mode, 2, True, 3)
        if mode == "mean":
            direct.extend(vectors)
        windows(document, mode, 0, False, 2)
        if mode == "mean":
            windows("A baker makes warm bread in the kitchen today", mode, 7, True, 1)
            windows("  你好  ", mode, 0, True, 8)
    return np.vstack(rows), pieces, np.vstack(vectors), (np.vstack(direct), compact)


def component_errors(rows, expected):
    got = np.array(rows, dtype=np.float64)
    if got.shape != expected.shape or not np.isfinite(got).all():
        raise ValueError(f"Expected {expected.shape} finite values, got {got.shape}")
    error = np.max(np.abs(got - expected))
    if error > 1e-5:
        raise ValueError(f"Transformer embeddings differ from the CPU reference: {error}")
    return {"dimensions": got.shape[1], "components": got.size,
            "maxAbsoluteError": float(error)}


def compare_vectors(output, expected):
    rows = [json.loads(line) for line in output.splitlines()]
    return {"sentences": len(rows), **component_errors(rows, expected)}


def compare_windows(output, pieces, vectors):
    records = [json.loads(line) for line in output.splitlines()]
    actual = [item.pop("vector") for item in records]
    if not pieces or pieces != records:
        raise ValueError("Window order, UTF-8 offsets, token counts or source text differ")
    return {"windows": len(pieces), **component_errors(actual, vectors), "overlap": [0, 2, 7], "maxTokens": 10,
            "textAndByteRangesVerified": True}


def verify_transformer(work, package, args):
    cache = work.parent / "downloads"
    graph, vocabulary = [download(cache / ("all-MiniLM-L6-v2-" + Path(k).name), URL + k, v, args.fetch)
                         for k, v in FILES.items()]
    folder = work / "python"
    for suffix, digest in {**WHEELS, **GRAPH_WHEELS}.items():
        path = download(cache / Path(suffix).name, PYPI + suffix, digest, args.fetch)
        with zipfile.ZipFile(path) as z:
            z.extractall(folder)
    sys.path.insert(0, str(folder))
    import onnxruntime as rt
    import tokenizers as tk
    import onnx
    import ml_dtypes
    import google.protobuf
    if not all(Path(module.__file__).resolve().is_relative_to(folder)
               for module in (rt, tk, onnx, ml_dtypes, google.protobuf)):
        raise RuntimeError("Expected the pinned external wheels")
    expected, pieces, vectors, direct = reference(rt, tk, graph, vocabulary)
    pooled = work / "minilm-pooled.onnx"
    sentence_model(graph, pooled)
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
    tests, results, window_results, direct_results = [], {}, {}, {}
    for name in ("sentences", "transformer", "documents", "windows", "model_output"):
        script = package / "integration" / (name + ".xl")
        case = work / name
        case.mkdir()
        binary = case / "test.exe"
        params = [graph, vocabulary] + ([wrong] if name == "transformer" else [])
        if name == "model_output":
            params = [pooled, vocabulary, graph]
        metadata = json.loads(command([XL, "check", script, FLAG, "--json", "--source-report"], case, env))
        report = metadata["sourceReport"]
        paths = {Path(f["path"]).resolve() for f in report["files"]}
        required = [package, package.parent / "tokenizers", runtime]
        if name in ("sentences", "documents"):
            required.append(package.parent / "vectordb")
        if not report["complete"] or any((p / "xlang.package.json") not in paths for p in required):
            raise ValueError(f"Unexpected model dependencies for {name}")
        jit = command([XL, "run", script, FLAG, "--", *params], case, env)
        command([XL, "build", script, FLAG, "-o", binary], case, env)
        shutil.copy2(tokenizer, case)
        deploy = dict(env, XLANG_PACKAGE_PATH="")
        aot = command([binary, *params], case, deploy)
        if name == "sentences":
            if jit != "dog\n" or jit != aot:
                raise ValueError("Expected the puppy query to retrieve the dog sentence")
        elif name == "documents":
            if jit != "A dog is playing outside in the park\n" or jit != aot:
                raise ValueError("Failed to retrieve the final piece of the short article")
            path = case / "article.txt"
            ending = "A dog is playing outside in the park " * 8
            path.write_text("bread " * 102 + ending, encoding="utf-8")
            query = "A puppy plays in the park."
            actual = command([XL, "run", script, FLAG, "--", *params, path, query], case, env)
            if actual != ending.strip() + "\n" or command([binary, *params, path, query], case, deploy) != actual:
                raise ValueError("Unexpected document result across overlapping windows")
        elif name == "model_output":
            direct_results = {mode: compare_model_output(output, direct)
                              for mode, output in [("JIT", jit), ("AOT", aot)]}
        elif name == "windows":
            window_results = {mode: compare_windows(output, pieces, vectors)
                              for mode, output in [("JIT", jit), ("AOT", aot)]}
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
                   "modelOutput": {"graphSha256": sha(pooled), "graphWheels": GRAPH_WHEELS, "results": direct_results},
                   "documentRetrieval": {"lastWindow": True, "fileTokens": 166, "overlap": 24},
                   "windows": window_results, "retrieved": "dog", "pairVectors": 18, "batchSizes": [2, 3, 4096], "vectors": results}
