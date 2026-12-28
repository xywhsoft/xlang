"""Build the locked Rust Tokenizers DLL and compare xlang with the official Python wheel."""
import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile
import zipfile

from check_ml_extlibs import (
    ROOT, PLATFORM, WINDOWS, EXPECTED, archive_package, command, compiler_identity,
    download, sha, tree, verify,
)

BINDING = ROOT / "lib/bindings/tokenizers"
VERSION = "0.22.2"
LIBRARY = "xlang_tokenizers.dll" if WINDOWS else "libxlang_tokenizers.so"
WHEEL = (
    ("65/71/0670843133a43d43070abeb1949abfdef12a86d490bea9cd9e18e37c5ff7",
     "win_amd64", "c9ea31edff2968b44a88f97d784c2f16dc0729b8b143ed004699ebca91f05c48")
    if WINDOWS else
    ("2e/76/932be4b50ef6ccedf9d3c6639b056a967a86258c6d9200643f01269211ca",
     "manylinux_2_17_x86_64.manylinux2014_x86_64",
     "369cc9fc8cc10cb24143873a0d95438bb8ee257bb80c71989e3ee290e8d72c67")
)
MODELS = {
    "bert-base-uncased": ("google-bert", "86b5e0934494bd15c9632b12f734a8a67f723594",
                          "ce64fce797c24f68df90b40a3f74f579b336a493db14bd583fd520ea0d8c9a98"),
    "gpt2": ("openai-community", "607a30d783dfa663caf39e06633721c8d4cfcd7e",
             "8414cab924d8b9b33013f0d221c5862f365ee9be39c5c2bfae8a5a9e970478a6"),
}


def cargo(root, env, *args):
    p = subprocess.run(["cargo", *args], cwd=root, env=env, capture_output=True,
                       encoding="utf-8", errors="replace", timeout=1800)
    if p.returncode:
        raise RuntimeError(p.stderr[-4000:] + p.stdout[-1000:])
    return p.stdout


def notices(metadata, package):
    """Retain license text for the complete resolved dependency set on this target."""
    records = []
    for item in sorted(metadata["packages"], key=lambda p: (p["name"], p["version"])):
        if item["name"] == "xlang_tokenizers":
            continue
        root = Path(item["manifest_path"]).parent
        files = sorted(p for p in root.iterdir() if p.is_file() and
                       p.name.upper().startswith(("LICENSE", "LICENCE", "COPYING", "NOTICE", "UNLICENSE")))
        if item["name"] == "onig_sys":
            files.append(root / "oniguruma/COPYING")
        if not files:
            raise ValueError(f"Missing notice for {item['name']}")
        for f in files:
            records.append(f"{item['name']} {item['version']} / {f.relative_to(root).as_posix()}\n")
            records.append(f.read_text(encoding="utf-8").rstrip() + "\n\n")
        if item["name"] == "tokenizers":
            if item["version"] != VERSION:
                raise ValueError("Unexpected Rust Tokenizers version")
            shutil.copy2(root / "LICENSE", package)
    (package / "THIRD_PARTY_NOTICES.txt").write_text("".join(records), encoding="utf-8", newline="\n")


def build(work, fetch):
    native = shutil.copytree(BINDING / "native", work / "rust")
    package = work / "extlibs/tokenizers"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    target = "x86_64-pc-windows-gnu" if WINDOWS else "x86_64-unknown-linux-gnu"
    env = dict(os.environ)
    env.setdefault("CARGO_HOME", str(work.parent / "cargo-home"))
    env.setdefault("CARGO_TARGET_DIR", str(work.parent / "tokenizers-target"))
    for key in ("CARGO_HOME", "CARGO_TARGET_DIR"):
        path = Path(env[key]).resolve()
        if path.is_relative_to(ROOT):
            raise ValueError(f"Keep {key} outside the repository")
        env[key] = str(path)
    env.setdefault("CARGO_BUILD_JOBS", "3")
    flags = (env["CARGO_ENCODED_RUSTFLAGS"].split("\x1f") if env.get("CARGO_ENCODED_RUSTFLAGS")
             else env.get("RUSTFLAGS", "").split())
    flags.extend([f"--remap-path-prefix={env['CARGO_HOME']}=cargo",
                  f"--remap-path-prefix={env['CARGO_TARGET_DIR']}=target"])
    if WINDOWS:
        flags.extend(["-C", "link-self-contained=yes", "-C", "link-arg=-Wl,--no-insert-timestamp"])
    env["CARGO_ENCODED_RUSTFLAGS"] = "\x1f".join(flags)
    rust = command(["rustc", "-vV"], native, env)
    if "host: " + target not in rust:
        raise ValueError(f"Expected a native {target} toolchain")
    if fetch:
        cargo(native, env, "fetch", "--locked", "--target", target)
    metadata = json.loads(cargo(native, env, "metadata", "--frozen", "--format-version", "1",
                                "--filter-platform", target))
    notices(metadata, package)
    output = cargo(native, env, "rustc", "--release", "--frozen", "--message-format=json-render-diagnostics",
                   "--", f"--remap-path-prefix={native}=tokenizers")
    built = [Path(f) for record in map(json.loads, output.splitlines())
             if record["reason"] == "compiler-artifact" and record["target"]["name"] == "xlang_tokenizers"
             for f in record["filenames"] if Path(f).name == LIBRARY]
    if len(built) != 1:
        raise ValueError(f"Unexpected Rust output: {built}")
    shutil.copy2(built[0], lib)
    image = lib.read_bytes()
    for folder in (native, env["CARGO_HOME"], env["CARGO_TARGET_DIR"]):
        if str(folder).encode() in image or Path(folder).as_posix().encode() in image:
            raise ValueError(f"Build path leaked into {lib.name}")
    spec = "native/" + lib.name
    manifest = {
        "name": "tokenizers", "version": "2.1.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/tokenizers.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def references(work, fetch):
    cache = work.parent / "downloads"
    folder, tag, expected = WHEEL
    filename = f"tokenizers-{VERSION}-cp39-abi3-{tag}.whl"
    wheel = cache / filename
    download(wheel, f"https://files.pythonhosted.org/packages/{folder}/{filename}", expected, fetch)
    with zipfile.ZipFile(wheel) as z:
        z.extractall(work / "reference")
    sys.path.insert(0, str(work / "reference"))
    import tokenizers as tok
    if not Path(tok.__file__).resolve().is_relative_to(work / "reference") or tok.__version__ != VERSION:
        raise RuntimeError("Reference wheel was not loaded")
    models = {}
    for name, (org, revision, digest) in MODELS.items():
        path = cache / f"{name}-tokenizer.json"
        url = f"https://huggingface.co/{org}/{name}/resolve/{revision}/tokenizer.json"
        download(path, url, digest, fetch)
        models[name] = path
    # Small additional fixtures exercise the other two model formats.
    for name, model in (
        ("wordlevel", tok.models.WordLevel({"[UNK]": 0, "Hello": 1, "world": 2, "!": 3}, unk_token="[UNK]")),
        ("unigram", tok.models.Unigram([("<unk>", 0.), ("Hello", -1.), (" ", -2.),
                                        ("world", -1.), ("!", -2.), ("你", -1.), ("好", -1.)], 0)),
    ):
        tokenizer = tok.Tokenizer(model)
        if name == "wordlevel":
            tokenizer.pre_tokenizer = tok.pre_tokenizers.Whitespace()
        path = work / f"{name}-tokenizer.json"
        tokenizer.save(str(path))
        models[name] = path
    return tok, models


SAMPLES = [
    ("Hello world!", None, True), ("Hello world!", None, False), ("", None, True),
    ("你好 café!", None, True), ("🙂 and 茶", None, True), ("ＡＢＣ  e\u0301\t123", None, True),
    ("[CLS] Hello [SEP]", None, True), ("Hello", "你好!", True), ("one", "", True),
    ("foo", "bar", False),
]
PRELUDE = """import tokenizers

func numbers(array<int> values)
    array<string> parts = []
    for value in values
        parts.push(string(value))
    end
    println(string.join(parts, ","))
end

func emit(tokenizers.Tokenizer model, tokenizers.Encoding output)
    numbers(output.ids)
    println(string.join(output.tokens, "|"))
    numbers(output.typeIds)
    numbers(output.attentionMask)
    numbers(output.specialTokensMask)
    numbers(output.wordIds)
    numbers(output.sequenceIds)
    numbers(output.beginBytes)
    numbers(output.endBytes)
    println(model.decode(output.ids))
    println(model.decode(output.ids, false))
end

func main(...) as int
    auto model = tokenizers.Tokenizer("tokenizer.json")
"""


def describe(model, output, first, second):
    def numbers(values):
        return ",".join(str(v if v is not None else -1) for v in values)

    # The Python API returns code point offsets. The Rust and xlang APIs use bytes.
    spans = []
    for (a, b), sequence in zip(output.offsets, output.sequence_ids):
        original = second if sequence == 1 else first
        spans.append((len(original[:a].encode()), len(original[:b].encode())))
    return [numbers(output.ids), "|".join(output.tokens), numbers(output.type_ids),
            numbers(output.attention_mask), numbers(output.special_tokens_mask),
            numbers(output.word_ids), numbers(output.sequence_ids),
            numbers(a for a, _ in spans), numbers(b for _, b in spans),
            model.decode(output.ids), model.decode(output.ids, skip_special_tokens=False)]


def batch_cases(model, name, lines, expected):
    singles = ["Hello world!", "", "🙂 and 茶", "ＡＢＣ  e\u0301", "你好 café!", "hello world again"]
    pairs = [("Hello", "你好!"), ("one", ""), ("", "world"), ("🙂 and 茶", "Hello world!")]
    overflow = ["one two three four five six seven eight nine ten", "two", ""]

    def append(texts, pairs, special):
        encoded = model.encode_batch(texts, add_special_tokens=special)
        if len(encoded) != len(texts):
            raise ValueError("Unexpected reference batch length")
        columns = list(zip(*texts)) if pairs else [texts]
        args = ", ".join(json.dumps(column, ensure_ascii=False) for column in columns)
        method = "encodePairBatch" if pairs else "encodeBatch"
        lines.append(f"    for row in model.{method}({args}, {str(special).lower()})")
        lines.extend(["        emit(model, row)", "        println(row.overflowing.length)",
                      "        for window in row.overflowing", "            emit(model, window)",
                      "        end", "    end"])
        for sample, row in zip(texts, encoded):
            first, second = sample if pairs else (sample, None)
            expected.extend(describe(model, row, first, second))
            expected.append(str(len(row.overflowing)))
            for window in row.overflowing:
                expected.extend(describe(model, window, first, second))

    append(singles, False, False)
    for direction, multiple in (("right", None), ("left", 4)):
        model.enable_padding(direction=direction, pad_id=0, pad_token=model.id_to_token(0), pad_type_id=7,
                             pad_to_multiple_of=multiple)
        lines.append(f'    model.setBatchPadding(0, "{direction}", 7, {multiple or 0})')
        append(singles, False, True)
        append(pairs, True, True)
    if name == "bert-base-uncased":
        model.enable_truncation(max_length=7, stride=2)
        lines.append("    model.setTruncation(7, 2)")
        append(overflow, False, True)


def compare(tok, work, name, path):
    model = tok.Tokenizer.from_file(str(path))
    lines = [PRELUDE]
    expected = []
    for first, second, special in SAMPLES:
        out = model.encode(first, second, add_special_tokens=special)
        expected.extend(describe(model, out, first, second))
        args = [first] if second is None else [first, second]
        method = "encode" if second is None else "encodePair"
        values = ", ".join(json.dumps(v, ensure_ascii=False) for v in args + [special])
        lines.append(f"    emit(model, model.{method}({values}))")
    batch_cases(model, name, lines, expected)
    if name == "bert-base-uncased":
        model.enable_truncation(max_length=7, stride=2)
        model.enable_padding(length=8, pad_id=0, pad_token="[PAD]", direction="left")
        sample = "one two three four five six seven eight nine ten"
        out = model.encode(sample)
        for window in [out, *out.overflowing]:
            expected.extend(describe(model, window, sample, None))
        lines += ["    model.setTruncation(7, 2)", '    model.setPadding(8, 0, "left")',
                  f'    auto split = model.encode("{sample}")', "    emit(model, split)",
                  "    for window in split.overflowing", "        emit(model, window)", "    end"]
    lines += ["    model.save(string(arg[1]))", "    model.close()", "    return 0", "end"]
    source = work / f"compare_{name}.xl"
    source.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return source, "\n".join(expected) + "\n", model


def validate(tok, models, package, work):
    EXPECTED["tokenizers"]["examples/padded.xl"] = "[CLS] hello read ##ing ! [SEP]\n[CLS] 你 好 [SEP] [PAD] [PAD]\n"
    comparisons = {}
    exports = []
    for name, path in models.items():
        source, expected, model = compare(tok, work, name, path)
        comparisons[source] = (expected, model, path)

    def prepare(case, source):
        if source in comparisons:
            _, model, path = comparisons[source]
            shutil.copy2(path, case / "tokenizer.json")
            exports.append((case, model))
            return lambda mode: [f"{mode}.json"]
        if source.name in ("encode.xl", "errors.xl", "model.xl", "persistence.xl", "padded.xl", "batch.xl"):
            shutil.copy2(package / "examples/wordpiece.json", case)
        if source.name == "padded.xl":
            return ["wordpiece.json"]
        return ["wordpiece.json", "Hello reading!"] if source.name == "encode.xl" else []

    extra = [(file, case[0]) for file, case in comparisons.items()]
    results = verify(package, package / "native" / LIBRARY, work, extra=extra, prepare=prepare)
    for case, original in exports:
        for mode in ("jit", "aot"):
            restored = tok.Tokenizer.from_file(str(case / f"{mode}.json"))
            if original.get_vocab() != restored.get_vocab():
                raise ValueError(f"Vocabulary mismatch in {case} {mode}")
            if original.padding != restored.padding or original.truncation != restored.truncation:
                raise ValueError(f"Restored padding/truncation mismatch in {case} {mode}")
            for sample in ("Hello world!", "one two three four five six seven eight nine ten"):
                a, b = original.encode(sample), restored.encode(sample)
                before = [describe(original, w, sample, None) for w in [a, *a.overflowing]]
                after = [describe(restored, w, sample, None) for w in [b, *b.overflowing]]
                if before != after:
                    raise ValueError(f"Restored model mismatch in {case} {mode}")
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Use an external work directory")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use a Windows or Linux x64 host")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"tokenizers-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, inputs = compiler_identity(), tree(BINDING)
    tok, models = references(work, args.fetch)
    archive, package = build(work, args.fetch)
    tests = validate(tok, models, package, work)
    report = {
        "name": "tokenizers", "platform": PLATFORM, "upstreamVersion": VERSION,
        "rustc": command(["rustc", "--version"], work).strip(), "python": sys.version.split()[0],
        "cargo": command(["cargo", "--version"], work).strip(),
        "builders": {name: sha(ROOT / "tools" / name)
                     for name in ("check_tokenizers_extlib.py", "check_ml_extlibs.py")},
        "wheelSha256": WHEEL[2], "models": {k: sha(p) for k, p in models.items()},
        "compiler": compiler, "sources": inputs, "tests": tests, "installed": False,
        "nativeSha256": sha(package / "native" / LIBRARY),
        "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "checks": ["check", "JIT", "AOT", "no native source, Cargo home or target paths in library",
                   "Python reference for 4 model formats and 10 inputs each",
                   "107 batch rows including pairs, dynamic left/right padding, multiples and overflow",
                   "tokens, IDs, masks, byte offsets, word/sequence IDs, both decodes and BERT overflow",
                   "load all 8 xlang exports in the official Python binding and compare vocabulary and encodings"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"tokenizers-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, False)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical rebuild with shared Cargo dependency cache")
    if compiler_identity() != compiler or tree(BINDING) != inputs:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
