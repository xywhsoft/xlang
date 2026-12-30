"""Build and verify pinned native ML packages outside the installed runtime."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import random
import shutil
import subprocess
import tarfile
import tempfile
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
WINDOWS = os.name == "nt"
PLATFORM = "win_x64" if WINDOWS else "linux_x64"
XL = ROOT / "release" / PLATFORM / ("xl.exe" if WINDOWS else "xl")
SOURCES = {
    "libsvm": ("cjlin1/libsvm", "v336", "3.36", "COPYRIGHT",
               "fb90fe1cfa257af59d24cb96c4c033e4541d384952227faa4fbe014eb7e0ac9f"),
    "hnswlib": ("nmslib/hnswlib", "v0.8.0", "0.8.0", "LICENSE",
                "cf61d7dd8dc9bfba7f4abe0ed26698e90ac9f49a0badb2e1b0f3ba89b72cf3bb"),
    "faiss": ("facebookresearch/faiss", "v1.10.0", "1.10.0", "LICENSE",
              "65b5493d6b8cb992f104677cab255a9b71ef1e1d2ea3b1500dc995c68b429949"),
    "sentencepiece": ("google/sentencepiece", "v0.2.1", "0.2.1", "LICENSE",
                      "c1a59e9259c9653ad0ade653dadff074cd31f0a6ff2a11316f67bee4189a8f1b"),
}
OPENBLAS = "OpenBLAS-0.3.29_x64.zip"
BLAS_SHA = "b42a74d1c9c77bdab2cf2688031b9bc4a322ade71c549427f4950d85fd590fca"
BLAS_NOTICE_SHA = "190b5a9c8d9723fe958ad33916bd7346d96fab3c5ea90832bb02d854f620fcff"
EXPECTED = {
    "gpio": {"examples/demo.xl": "1\n"},
    "canbus": {"examples/demo.xl": "fe00cafe\n"},
    "passkey": {"examples/options.xl": "example.test\n"},
    "upnp": {"examples/name.xl": "测试 & Lamp\n"},
    "socks": {"examples/echo.xl": "ping\n"},
    "snmp": {"examples/read.xl": "42\n"},
    "mdns": {"examples/resolve.xl": "127.0.0.1:17653\n"},
    "rtmp": {"examples/inspect.xl": "20\n"},
    "ldap": {"examples/name.xl": "Example\n"},
    "kubernetes": {"examples/names.xl": "hello\n"},
    "docker": {"examples/ping.xl": "OK\n"},
    "tdengine": {"examples/count.xl": "2\n"},
    "clickhouse": {"examples/sum.xl": "66\n"},
    "vault": {"examples/version.xl": "1\n"},
    "clip": {"examples/classify.xl": "cat\n"},
    "llama": {"examples/story.xl": "Once upon a time, there was a little girl named Lily. She loved to play\n"},
    "neo4j": {"examples/station.xl": "南站\n2\n"},
    "minio": {"examples/fingerprint.xl": "a2c5159f5880c6f23cf35aa70ce750b1033f804821d0124fb7e4591d0eb46c6b\n"},
    "mnn": {"examples/relu.xl": "0.0\n0.5\n3.0\n"},
    "sox": {"examples/mix.xl": "8192\n"},
    "portaudio": {"examples/devices.xl": "4096\n"},
    "ratatui": {"examples/choose.xl": (
        "╭ Tea picker ──────────────────╮\n"
        "│ > Jasmine                    │\n"
        "│   Sencha                     │\n"
        "│   Oolong                     │\n"
        "│ █████████   33%              │\n"
        "│                              │\n"
        "│ j/k move  Enter select       │\n"
        "╰──────────────────────────────╯\n")},
    "whisper": {"examples/transcribe.xl": "00:00:00.000  And so my fellow Americans ask not what your country can do for you\n"
                                         "00:00:07.740  ask what you can do for your country.\n"},
    "pdfium": {"examples/preview.xl": "3\n576 x 360\n"},
    # The released git 1.0 lesson compares a demonstration fingerprint with a real blob ID.
    "git": {"examples/history.xl": "main\n保存第一份笔记\ntea\n",
            "extlibs/git/02_compare_demonstration_hash.xl": "6\n40\ntrue\n"},
    "openvino": {"examples/relu.xl": "0.0\n0.5\n3.0\n"},
    "libsvm": {"examples/classify.xl": "-1\n1\n", "examples/probability.xl": "1\n",
               "examples/reload.xl": "1\n", "test/model_export.xl": "0\n1\n1\n0\n"},
    "hnswlib": {"examples/nearby.xl": "101 1.0\n103 4.0\n", "examples/snapshot.xl": "10\n"},
    "faiss": {"examples/nearest.xl": "102 0.0\n103 1.0\n"},
    "sentencepiece": {"examples/tokenize.xl": "151 ▁He\n88 ll\n21 o\n887 ▁world\n147 !\nHello world!\n",
                      "examples/train.xl": "绿茶 milk tea\n"},
    "tokenizers": {"examples/encode.xl": "2 [CLS]\n5 hello\n8 read\n9 ##ing\n7 !\n3 [SEP]\nhello reading!\n"},
    "opus": {"examples/roundtrip.xl": "60\n320\n640\n"},
    "libsndfile": {"examples/blocks.xl": "WAV PCM_16\n16000\n4\n0.50 -0.50\n"},
    "taglib": {"examples/inspect.xl": "原题\nArtist\n48000\n2\n"},
    "lmdb": {"examples/ledger.xl": "2\n80\n20\n"},
    "treesitter": {"examples/rename.xl": "square\nsquared\n"},
    "html5": {"examples/links.xl": "茶 & 水\n/a\n"},
    "pptx": {"examples/harvest.xl": "1\n"},
    "pkg.math": {"examples/measurements.xl": "4.00\n3.50\n1.414214\n0.333333\n"},
    "ggml": {"examples/classifier.xl": "0.8808\n0.1192\n"},
    "ncnn": {"examples/probabilities.xl": "0.0900\n0.2447\n0.6652\n"},
    "flatbuffers": {"examples/order.xl": "ORDR\ntrue\n"},
    "pcap": {"examples/records.xl": "ETHERNET\n125000000\n14\n60\n"},
    "harfbuzz": {"examples/shape.xl": "ltr Latn\n7\n8135\n"},
    "icu": {"examples/locales.xl": "Café\n3\n1.234,5\n1970-01-01 08:00:00\n"},
    "nanomsg": {"examples/request.xl": "nanomsg request OK\n"},
    "zeromq": {"examples/echo.xl": "ZeroMQ echo OK\n"},
    "nsq": {"examples/delivery.xl": "NSQ delivery OK\n"},
    "ntp": {"examples/query.xl": "125000000\n250000000\n"},
    "coap": {"examples/temperature.xl": "420112346162b773656e736f72730474656d70\n2.05 Content\n25.5\n"},
    "enet": {"examples/echo.xl": "ENet echo OK\n"},
    "ftp": {"examples/download.xl": "reference.bin\n1048579\n"},
    "etcd": {"examples/register.xl": "ready\n"},
    "influxdb": {"examples/readings.xl": "机房\\ 温度,位置=东区\\,1 摄氏度=21.25,在线=true 1704067200000000001\n"},
    "vectordb": {"examples/search.xl": "tea 0.949\nblend 0.894\n",
                 "examples/catalog.xl": "juice 果汁\ntea 茶\ntea\n"},
    "embeddings": {
        "examples/drinks.xl": "茶 牛奶 -> 奶茶\n咖啡 牛奶 -> 拿铁\n茶 -> 绿茶\n",
        "examples/index.xl": "奶茶\n牛奶\n",
    },
    "dataframe": {
        "examples/orders.xl": "tea 2 40.00\ncoffee 1 23.00\n",
        "examples/inventory.xl": "| A | tea | 10 |\n| B | coffee |  |\n| C | milk | 无库存记录 |\n| 无订单 | lemon | 3 |\n",
    },
    "opentelemetry": {"examples/tracing.xl": "2\n1\ntrue\n"},
    "prometheus": {"examples/metrics.xl": (
        "# HELP shop_requests_total Completed requests.\n# TYPE shop_requests_total counter\n"
        'shop_requests_total{method="GET"} 3\n'
        "# HELP shop_duration_seconds Request duration.\n# TYPE shop_duration_seconds histogram\n"
        'shop_duration_seconds_bucket{le="0.1"} 1\nshop_duration_seconds_bucket{le="1"} 2\n'
        'shop_duration_seconds_bucket{le="+Inf"} 2\nshop_duration_seconds_sum 0.3\n'
        "shop_duration_seconds_count 2\n"
    )},
}
EXPORTS = {
    "libsvm": ("xl_svm_", "create add close train predict support_count export load "
                           "train_probability has_probability predict_probability probability_count "
                           "probability_label probability_value probability_free"),
    "hnswlib": ("xl_hnsw_", "create close count contains put remove grow ef query batch batch_row batch_free size label distance free load save"),
    "faiss": ("xl_faiss_", "create close load save width lists inner trained probes count contains "
                           "remove train add search subset stride id score free"),
    "sentencepiece": ("xl_spm_", "load close size special lookup piece encode normalize decode "
                                   "buffer append decode_pieces count field text free "
                                   "kind nbest choices take score sample train model"),
}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def tree(path):
    return {file.relative_to(path).as_posix(): sha(file)
            for file in sorted(path.rglob("*")) if file.is_file()}


def archive_package(package, work):
    archive = work / f"{package.name}-{PLATFORM}.zip"
    with zipfile.ZipFile(archive, "x", compression=zipfile.ZIP_DEFLATED) as writer:
        for file in sorted(package.rglob("*")):
            if file.is_file():
                # Fix ZIP timestamps and permissions across copies of the source tree.
                entry = zipfile.ZipInfo(file.relative_to(work).as_posix(), date_time=(1980, 1, 1, 0, 0, 0))
                entry.create_system = 3
                entry.external_attr = 0o100644 << 16
                writer.writestr(entry, file.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
    extracted = work / "unpacked"
    with zipfile.ZipFile(archive) as reader:
        reader.extractall(extracted)
    copy = extracted / package.relative_to(work)
    if tree(copy) != tree(package):
        raise ValueError("Archive did not preserve the package")
    return archive, copy


def compiler_identity():
    libraries = ("xl.dll", "xlc.dll") if WINDOWS else ("libxl.so", "libxlc.so")
    return {f.name: sha(f) for f in [XL, *(XL.parent / name for name in libraries)]}


def command(args, cwd, env=None, stdin=None, *, timeout=240):
    p = subprocess.run(args, cwd=cwd, env=env, capture_output=True, encoding="utf-8",
                       errors="replace", timeout=timeout, input=stdin)
    if p.returncode:
        raise RuntimeError(f"{args} exited {p.returncode}\n{p.stdout}{p.stderr}")
    return p.stdout


def download(archive, url, expected, fetch):
    if not archive.exists() and fetch:
        archive.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=60) as response:
            data = response.read(64 * 1024 * 1024)
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError(f"Unexpected download from {url}")
        with archive.open("xb") as file:
            file.write(data)
    if not archive.is_file() or sha(archive) != expected:
        raise ValueError(f"Need {archive} with SHA-256 {expected} from {url}")


def upstream(name, cache, work, fetch):
    repo, tag, _, notice, expected = SOURCES[name]
    archive = cache / f"{name}-{tag}.tar.gz"
    url = f"https://codeload.github.com/{repo}/tar.gz/refs/tags/{tag}"
    download(archive, url, expected, fetch)
    source = work / "upstream"
    source.mkdir()
    with tarfile.open(archive) as package:
        for entry in package:
            relative = entry.name.partition("/")[2]
            is_header = (name == "hnswlib" and relative.startswith("hnswlib/") and
                         relative == "hnswlib/" + Path(relative).name and relative.endswith(".h"))
            is_faiss = (name == "faiss" and relative.startswith("faiss/") and entry.isfile() and
                        Path(relative).suffix in (".h", ".cpp", ".txt", ".inl", ".cuh"))
            is_spm = (name == "sentencepiece" and entry.isfile() and
                      (relative.startswith(("src/", "third_party/")) or relative in (
                          "config.h.in", "python/test/test_model.model", "python/test/test_ja_model.model")))
            if not is_header and not is_faiss and not is_spm and relative not in (
                    notice, "svm.cpp", "svm.h", "svm-predict.c", "svm-train.c"):
                continue
            if not entry.isfile() or not (source / relative).resolve().is_relative_to(source):
                raise ValueError(entry.name)
            (source / relative).parent.mkdir(parents=True, exist_ok=True)
            (source / relative).write_bytes(package.extractfile(entry).read())
    return source


def faiss_inputs(source, package, cxx, fetch):
    from build_faiss_cpu import build_cpu
    base = source.parent.parent
    cache = base / "downloads"
    archive, flags = build_cpu(source, base / "faiss-cache", cxx)
    deps = [archive]
    if WINDOWS:
        url = "https://github.com/OpenMathLib/OpenBLAS/releases/download/v0.3.29/"
        download(cache / OPENBLAS, url + OPENBLAS, BLAS_SHA, fetch)
        notice = cache / "OpenBLAS-0.3.29-LICENSE"
        download(notice, "https://raw.githubusercontent.com/OpenMathLib/OpenBLAS/v0.3.29/LICENSE",
                 BLAS_NOTICE_SHA, fetch)
        shutil.copy2(notice, package)
        blas = source.parent / "libopenblas.a"
        with zipfile.ZipFile(cache / OPENBLAS) as inputs:
            blas.write_bytes(inputs.read("lib/libopenblas.a"))
        deps.extend([blas, "-lgfortran", "-lquadmath"])
    else:
        deps.append("-lopenblas")
    return flags, deps


def hnsw_io(source):
    """Adapt I/O only in the disposable copy of the pinned 0.8.0 headers."""
    header = source / "hnswlib/hnswalg.h"
    contents = header.read_text(encoding="utf-8")
    changes = (
        ("std::ofstream output(location, std::ios::binary);",
         "std::ofstream output(std::filesystem::u8path(location), std::ios::binary);"),
        ("output.close();", 'output.close(); if (!output) throw std::runtime_error("write failed");'),
        # The wrapper has already read and checked a bounded immutable snapshot.
        # Loading the same bytes prevents a second path lookup during deserialization.
        ("std::ifstream input(location, std::ios::binary);",
         "std::istringstream input(location, std::ios::binary);"),
        ("if (!input.is_open())", "if (!input)"),
        ("input.close();", 'if (!input) throw std::runtime_error("read failed");'),
    )
    for before, after in changes:
        if contents.count(before) != 1:
            raise ValueError(f"Unexpected hnswlib header for {before!r}")
        contents = contents.replace(before, after)
    header.write_text("#define XL_HNSW_SNAPSHOT_IO 1\n" + contents, encoding="utf-8", newline="\n")


def build(name, source, work, cxx, fetch):
    binding = ROOT / "lib/bindings" / name
    package = work / "extlibs" / name
    native = package / "native"
    native.mkdir(parents=True)
    for part in ("include", "src", "examples", "test"):
        if (binding / part).is_dir():
            shutil.copytree(binding / part, package / part)
    shutil.copy2(binding / "README.md", package)
    _, _, version, notice, _ = SOURCES[name]
    shutil.copy2(source / notice, package)
    library = native / (f"xlang_{name}.dll" if WINDOWS else f"libxlang_{name}.so")
    flags = ["-std=c++17", "-O2", "-I.", "-I", package / "include"]
    link = ["-static", "-Wl,--no-insert-timestamp"] if WINDOWS else ["-fPIC", "-pthread"]
    prefix, functions = EXPORTS[name]
    if WINDOWS:
        exports = work / "bridge.def"
        exports.write_text("EXPORTS\n" + "".join(f"  {prefix}{key}\n" for key in functions.split()),
                           encoding="ascii")
        link.append(exports)
    else:
        exports = work / "bridge.map"
        exports.write_text("{ global: " + prefix + "*; local: *; };\n", encoding="ascii")
        link.append(f"-Wl,--version-script={exports}")
    units = [source / "svm.cpp"] if name == "libsvm" else []
    if name == "hnswlib":
        # Compile the independent reader/writer against the unchanged upstream source.
        command([cxx, *flags, "-s", binding / "native/interop.cc", *(["-static"] if WINDOWS else []),
                 "-o", work / ("interop.exe" if WINDOWS else "interop")], source)
        hnsw_io(source)
    if name == "faiss":
        flags, units = faiss_inputs(source, package, cxx, fetch)
        flags.extend(["-I", package / "include"])
        command([cxx, *flags, "-s", binding / "native/interop.cc", *units,
                 *(["-static"] if WINDOWS else []),
                 "-o", work / ("interop.exe" if WINDOWS else "interop")], source)
    if name == "sentencepiece":
        from build_sentencepiece import build_processor, build_references, build_trainer
        archive, flags = build_processor(source, work.parent / "sentencepiece-cache", cxx)
        trainer = build_trainer(source, work.parent / "sentencepiece-cache", cxx, flags)
        build_references(source, work, cxx, flags, archive)
        for license_file in (source / "third_party").glob("*/LICENSE"):
            shutil.copy2(license_file, package / (license_file.parent.name + "-LICENSE"))
        flags.extend(["-I", package / "include", "-I", XL.parent / "include"])
        units = [trainer, archive]
    # MinGW derives the preferred DLL image base from the output path. Use only
    # a stable relative path here, and keep __FILE__ independent of temp paths.
    command([cxx, *flags, f"-ffile-prefix-map={source}=.", f"-ffile-prefix-map={binding}=binding",
             "-shared", "-s", binding / "native/binding.cc", *units, *link,
             "-o", os.path.relpath(library, source)], source)
    if name == "libsvm":
        for cli in ("predict", "train"):
            command([cxx, *flags, source / "svm.cpp", source / f"svm-{cli}.c",
                     "-o", work / (cli + ".exe" if WINDOWS else cli)], work)
    spec = "native/" + library.name
    versions = {"libsvm": "2.2.0", "hnswlib": "2.2.0", "sentencepiece": "2.1.0", "faiss": "2.1.0"}
    manifest = {
        "name": name, "version": versions.get(name, "2.0.0"), "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": [f"src/{name}.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": library.name, "version": version,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(library)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return package, library


def reference_svm(work):
    """Generate models and reference predictions with the unmodified LIBSVM CLIs."""
    rng = random.Random(5529)
    rows = [[rng.randrange(-30, 31) / 10 for _ in range(4)] for _ in range(128)]
    queries = [[rng.randrange(-30, 31) / 10 for _ in range(4)] for _ in range(32)]

    def sparse(y, row):
        return str(y) + "".join(f" {i}:{v}" for i, v in enumerate(row, 1) if v) + "\n"

    (work / "predict.txt").write_text("".join(sparse(0, x) for x in queries), encoding="ascii")
    lines = r"""import libsvm

func probabilities(libsvm.Model model, array<array<float>> queries, string filename)
    assert model.supportsProbability()
    string output = ""
    for row in queries
        auto scores = model.predictProbability(row)
        auto best = scores[0]
        string values = ""
        for item in scores
            if item.probability > best.probability then best = item end
            values += " " + string(item.label) + " " + string(item.probability)
        end
        output += string(best.label) + values + "\n"
    end
    assert file.writeBytes(filename,string.bytes(output))
end

func main(...) as int
    string mode = string(arg[1])
    auto trained = libsvm.Model(4)
    for i in range(20)
        float x = float(i) / 10.0
        trained.add(11.0,[x,1.0,2.0,0.0])
        trained.add(-7.0,[-2.0,x,0.0,0.0])
        trained.add(3.0,[1.0,-2.0,x,0.0])
    end
    trained.train(probability=true)
    trained.save(mode + "-trained.model")""".splitlines()
    lines.append(f"    array<array<float>> queries = {json.dumps(queries)}")
    lines.append('    probabilities(trained,queries,mode + "-trained.scores")')
    lines.append("    trained.close()")
    for task in ("svc", "svr"):
        def label(x):
            if task == "svc":
                return (-7, 3, 11)[x[:3].index(max(x[:3]))]
            return 1.7 * x[0] - x[1] + x[2] * x[3]
        train = "".join(sparse(label(x), x) for x in rows)
        (work / "train.txt").write_text(train, encoding="ascii")
        for kernel in ("linear", "rbf"):
            key = task + "_" + kernel
            args = ["-s", "0" if task == "svc" else "3", "-t", "0" if kernel == "linear" else "2"]
            command([work / ("train.exe" if WINDOWS else "train"), "-q", "-b", "1", *args,
                     "train.txt", key + ".model"], work)
            command([work / ("predict.exe" if WINDOWS else "predict"), "-q", "predict.txt",
                     key + ".model", key + ".txt"], work)
            expected = list(map(float, (work / (key + ".txt")).read_text(encoding="ascii").splitlines()))
            if len(expected) != len(queries) or not all(map(math.isfinite, expected)):
                raise ValueError("Unexpected LIBSVM reference output")
            lines.append(f'    auto {key} = libsvm.load("../{key}.model",4)')
            if task == "svc":
                command([work / ("predict.exe" if WINDOWS else "predict"), "-q", "-b", "1",
                         "predict.txt", key + ".model", key + ".reference"], work)
                lines.append(f'    probabilities({key},queries,mode + "-{key}.scores")')
            else:
                lines.append(f"    assert not {key}.supportsProbability()")
            for row, y in zip(queries, expected):
                prediction = f"{key}.predict({json.dumps(row)})"
                if task == "svc":
                    lines.append(f"    assert {prediction} == {y!r}")
                else:
                    lines.append(f"    assert math.abs({prediction} - ({y!r})) < 1e-10")
            lines.extend([f'    {key}.save(mode + "-{key}.model")', f"    {key}.close()"])
    lines.extend(["    return 0", "end"])
    source = work / "reference_import.xl"
    source.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return source, ""


def compare_probabilities(work, case, mode, key):
    """Compare class order, argmax label and each score with upstream's %g output."""
    prefix = mode + "-" + key
    command([work / ("predict.exe" if WINDOWS else "predict"), "-q", "-b", "1",
             work / "predict.txt", prefix + ".model", prefix + ".reference"], case)
    output = (case / (prefix + ".reference")).read_bytes()
    if key != "trained" and output != (work / (key + ".reference")).read_bytes():
        raise ValueError(f"Probability predictions changed after {mode} re-export of {key}")
    header, *rows = output.decode("ascii").splitlines()
    name, *labels = header.split()
    actual = (case / (prefix + ".scores")).read_text(encoding="ascii").splitlines()
    if name != "labels" or sorted(labels) != ["-7", "11", "3"] or len(rows) != 32 or len(actual) != 32:
        raise ValueError(f"Unexpected probability output for {prefix}")
    for i, (reference, line) in enumerate(zip(rows, actual)):
        best, *values = reference.split()
        winner, *pairs = line.split()
        if (winner != best or len(values) != len(labels) or len(pairs) != 2 * len(labels)
                or pairs[::2] != labels):
            raise ValueError(f"Wrong probability labels for {prefix} row {i}")
        for observed, expected in zip(pairs[1::2], values):
            if not math.isclose(float(observed), float(expected), rel_tol=0, abs_tol=1e-6):
                raise ValueError(f"Probability mismatch for {prefix} row {i}")


def compare_import(work, case, mode):
    for key in ("svc_linear", "svc_rbf", "trained"):
        compare_probabilities(work, case, mode, key)
    for key in ("svc_linear", "svc_rbf", "svr_linear", "svr_rbf"):
        reference = work / (key + ".txt")
        output = case / (mode + "-" + key + ".txt")
        command([work / ("predict.exe" if WINDOWS else "predict"), "-q", work / "predict.txt",
                 mode + "-" + key + ".model", output.name], case)
        if output.read_bytes() != reference.read_bytes():
            raise ValueError(f"Predictions changed after {mode} re-export of {key}")


def reference_search(work):
    """Check a high-ef small graph against a separate exhaustive Python search."""
    rng = random.Random(618)
    rows = [[rng.randint(-100, 100) for _ in range(8)] for _ in range(96)]
    queries = [[rng.randint(-100, 100) for _ in range(8)] for _ in range(4)]

    def literal(row):
        return json.dumps(list(map(float, row)))

    def distance(metric, row, query):
        if metric == "l2":
            return sum((a - b) ** 2 for a, b in zip(row, query))
        product = sum(a * b for a, b in zip(row, query))
        if metric == "ip":
            return 1 - product
        return 1 - product / (math.hypot(*row) * math.hypot(*query))

    lines = ["import hnswlib", "func populate(hnswlib.Index index)"]
    lines.extend(f"    index.upsert({i}, {literal(row)})" for i, row in enumerate(rows))
    matrix = "[" + ",".join(literal(query) for query in queries) + "]"
    lines.extend(["end", "func checkBatch(array<array<hnswlib.Hit>> rows, array<array<float>> distances)",
                  "    assert rows.length == distances.length", "    for i, hits in rows",
                  "        assert hits.length == distances[i].length", "        for j, hit in hits",
                  "            assert math.abs(hit.distance - distances[i][j]) < 0.000003",
                  "            println(hit.id)", "        end", "    end", "end",
                  f"array<array<float>> queries = {matrix}"])
    expected = []
    for metric in ("l2", "ip", "cosine"):
        lines.extend([f'auto {metric} = hnswlib.Index(8, 96, "{metric}", ef = 96)',
                      f"populate({metric})", f"assert {metric}.remove(9)"])
        for query in queries:
            ranking = sorted((distance(metric, row, query), i)
                             for i, row in enumerate(rows) if i != 9)
            lines.extend([f"for hit in {metric}.search({literal(query)}, 5)",
                          "    println(hit.id)", "end"])
            expected.extend(str(i) for _, i in ranking[:5])
        selected = [*range(1, 96, 4), 1, 5000000000]
        skipped = [*range(0, 96, 3), 0, 5000000000]
        # The final selection leaves two active labels. Cover duplicates,
        # unknown labels and the deleted label after a native round trip.
        profiles = [(None, None), (selected, None), (None, skipped),
                    (selected, skipped), ([9, 20, 20, 80, 5000000000], None)]
        lines.extend([f'{metric}.save("{metric}.hnsw")',
                      f'auto graph_{metric} = hnswlib.load("{metric}.hnsw",8,"{metric}",ef=96)'])
        for allowed, excluded in profiles:
            distances = []
            for query in queries:
                ranking = sorted((distance(metric, row, query), i) for i, row in enumerate(rows)
                                 if i != 9 and (allowed is None or i in allowed) and i not in (excluded or []))
                distances.append([float(score) for score, _ in ranking[:5]])
                expected.extend(str(i) for _, i in ranking[:5])
            lines.append(f"checkBatch(graph_{metric}.searchBatch(queries,5,"
                         f"{json.dumps(allowed)},{json.dumps(excluded)}),{json.dumps(distances)})")
        lines.extend([f"graph_{metric}.close()", f"{metric}.close()"])
    source = work / "exhaustive.xl"
    source.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return source, "\n".join(expected) + "\n"


def reference_faiss(work):
    """Use exact integer scores, including a batch large enough for the BLAS path."""
    rng = random.Random(371)
    rows = [[rng.randint(-256, 256) for _ in range(8)] for _ in range(96)]
    queries = [[rng.randint(-256, 256) for _ in range(8)] for _ in range(24)]
    lines = ["import faiss", "array<array<float>> data = []", "array<array<float>> queries = []"]
    for variable, matrix in [("data", rows), ("queries", queries)]:
        lines.extend(f"{variable}.push({json.dumps(list(map(float, row)))})" for row in matrix)
    lines.append(f"array<int> ids = {json.dumps(list(range(len(rows))))}")
    expected = []
    for metric in ("l2", "ip"):
        for lists in (0, 2):
            index = f"index_{metric}_{lists}"
            lines.append(f'auto {index} = faiss.Index(8, "{metric}", {lists})')
            if lists:
                lines.extend([f"{index}.train(data)", f"{index}.setProbes({lists})"])
            lines.extend([f"{index}.addBatch(ids, data)", f"assert {index}.remove(9)"])
            allow = [i for i in range(len(rows)) if i % 3 == 0] + [9, 999]
            exclude = [i for i in range(len(rows)) if i % 5 == 0] + [5, 999]
            for allowed, excluded in ((None, None), (allow, None), (None, exclude), (allow, exclude)):
                args = ""
                if allowed is not None:
                    args += f", allow={json.dumps(allowed)}"
                if excluded is not None:
                    args += f", exclude={json.dumps(excluded)}"
                lines.extend([f"for hits in {index}.searchBatch(queries, 5{args})", "    assert hits.length == 5",
                              "    for hit in hits", '        println(string(hit.id) + " " + string(int(hit.score)))',
                              "        assert float(int(hit.score)) == hit.score", "    end", "end"])
                candidates = set(range(len(rows))) - {9}
                if allowed is not None:
                    candidates.intersection_update(allowed)
                candidates.difference_update(excluded or ())
                for query in queries:
                    scores = [(sum((x - y) ** 2 if metric == "l2" else x * y
                                   for x, y in zip(rows[i], query)), i) for i in candidates]
                    scores.sort(reverse=metric == "ip")
                    if len({score for score, _ in scores[:6]}) != 6:
                        raise ValueError("Ambiguous ranking in Faiss reference data")
                    expected.extend(f"{i} {score}" for score, i in scores[:5])
            lines.append(f"{index}.close()")
    source = work / "exact_batch.xl"
    source.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return source, "\n".join(expected) + "\n"


SPM_MODELS = ("test_model.model", "test_ja_model.model")
SPM_TEXTS = ("Hello world!", "  One   two    three ", "ＡＢＣ", "中文分词和空格。",
             "東京の天気は晴れです。", "🙂", "café déjà vu", "")


def compare_trained(work, case, mode, actual):
    samples = ["绿茶 milk tea", "奶茶和绿茶", "tea with milk", "red tea and green tea"]
    text = "\n".join(samples) + "\n"
    expected = ""
    for kind in ("unigram", "bpe"):
        model = f"{mode}-{kind}.model"
        encode = work / ("spm_encode.exe" if WINDOWS else "spm_encode")
        decode = work / ("spm_decode.exe" if WINDOWS else "spm_decode")
        ids = command([encode, f"--model={model}", "--output_format=id"], case, stdin=text)
        restored = command([decode, f"--model={model}", "--input_format=id"], case, stdin=ids)
        if restored != text:
            raise ValueError(f"{mode}: cannot round-trip xlang trained {kind} with upstream tools")
        expected += ids
    if expected != actual:
        raise ValueError(f"{mode}: encoded IDs differ from upstream with xlang trained models")


def reference_sentencepiece(work, filename):
    """Compare IDs and pieces with spm_encode, then decode IDs with spm_decode."""
    model = work / "upstream/python/test" / filename

    def cli(action, fmt, lines, nbest=1):
        program = work / (f"spm_{action}.exe" if WINDOWS else f"spm_{action}")
        option = "output" if action == "encode" else "input"
        result = command([program, f"--model={model.relative_to(work).as_posix()}",
                          f"--{option}_format={fmt}", *([f"--nbest_size={nbest}"] if nbest > 1 else [])],
                         work, stdin="\n".join(lines) + "\n")
        values = result.splitlines()
        if len(values) != nbest * len(lines):
            raise ValueError(f"Unexpected line count from {program}")
        return values

    ids = cli("encode", "id", SPM_TEXTS)
    pieces = cli("encode", "piece", SPM_TEXTS)
    decoded = cli("decode", "id", ids)
    restored = cli("decode", "piece", pieces)
    expected = "".join(f"{i}\n{p}\n{d}\n{r}\n" for i, p, d, r in zip(ids, pieces, decoded, restored))
    ranked = "Hello world!" if filename == SPM_MODELS[0] else "東京に住んでいます。"
    for fmt in ("nbest_id", "nbest_piece"):
        expected += "\n".join(cli("encode", fmt, [ranked], 4)) + "\n"
    source = work / ("compare_" + model.stem + ".xl")
    source.write_text(f'''import sentencepiece
auto processor = sentencepiece.Processor("{filename}")
array<string> samples = {json.dumps(SPM_TEXTS, ensure_ascii=False)}
for text in samples
    auto ids = processor.encode(text)
    array<string> numbers = []
    for id in ids
        numbers.push(string(id))
    end
    auto pieces = processor.encodePieces(text)
    int i = 0
    for token in processor.tokenize(text)
        assert ids[i] == token.id and pieces[i] == token.piece
        i += 1
    end
    assert pieces.length == ids.length and i == ids.length
    println(string.join(numbers, " "))
    println(string.join(pieces, " "))
    println(processor.decode(ids))
    println(processor.decodePieces(pieces))
end
auto choices = processor.nbest({json.dumps(ranked, ensure_ascii=False)},4)
for choice in choices
    array<string> numbers = []
    for id in choice.ids
        numbers.push(string(id))
    end
    println(string.join(numbers," "))
end
for choice in choices
    println(string.join(choice.pieces," "))
end
processor.close()
''', encoding="utf-8")
    return source, expected


def fixtures(package, work):
    case_name = package.name.replace(".", "_")
    yield ROOT / f"test/cases/extlib_{case_name}.xl", ""
    for part in ("examples", "test"):
        for source in sorted((package / part).glob("*.xl")):
            key = source.relative_to(package).as_posix()
            yield source, EXPECTED[package.name].get(key, "")
    catalog = ROOT / "examples/learn/catalog.json"
    for lesson in json.loads(catalog.read_text(encoding="utf-8"))["lessons"]:
        if lesson["path"].startswith(f"extlibs/{package.name}/"):
            expected = EXPECTED.get(package.name, {}).get(lesson["path"], lesson["stdout"])
            yield catalog.parent / lesson["path"], expected
    if package.name == "libsvm":
        yield reference_svm(work)
    if package.name == "hnswlib":
        yield reference_search(work)
    if package.name == "faiss":
        yield reference_faiss(work)
    if package.name == "sentencepiece":
        for filename in SPM_MODELS:
            yield reference_sentencepiece(work, filename)


def compare_export(work, case, mode, output):
    data = case / "queries.txt"
    data.write_text("0 1:0.1 2:0.1\n1 1:0.9 2:0.1\n1 1:0.1 2:0.9\n0 1:0.9 2:0.9\n", encoding="ascii")
    reference = case / f"{mode}.txt"
    command([work / ("predict.exe" if WINDOWS else "predict"), "-q", data.name,
             f"{mode}.model", reference.name], case)
    if reference.read_text(encoding="ascii") != output:
        raise RuntimeError(f"{mode} differs from upstream svm-predict")


def verify(package, library, work, *, extra=(), prepare=None, companions=(), run_timeout=240):
    """Apply the case execution budget to JIT and AOT only, keeping compilation bounded separately."""
    if type(run_timeout) is not int or not 1 <= run_timeout <= 3600:
        raise ValueError("Expected an execution timeout in seconds between 1 and 3600")
    from check_core_extlibs import require_typed_catches
    from itertools import chain

    for section in ("src", "test", "examples", "integration"):
        for script in sorted((package / section).rglob("*.xl")):
            require_typed_catches(script)

    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent))
    results = []
    for i, (source, expected) in enumerate(chain(fixtures(package, work), extra)):
        case = work / f"case-{i}"
        case.mkdir()
        case_args = prepare(case, source) if prepare else []
        binary = case / ("test.exe" if WINDOWS else "test")
        command([XL, "check", source], case, env)
        training = package.name == "sentencepiece" and source.name == "train_export.xl"
        imported = source.name == "reference_import.xl"
        export = source.name == "model_export.xl"
        exchange = source.name == "interop.xl"
        if exchange:
            probe = work / ("interop.exe" if WINDOWS else "interop")
            # Keep the probe's thread limits local to the independent reader/writer.
            probe_env = dict(os.environ, OMP_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1")
            extension = "hnsw" if package.name == "hnswlib" else "faiss"
            command([probe, "produce", f"input.{extension}"], case, probe_env)

        def arguments(mode):
            if imported or training:
                return [mode]
            if export:
                return [f"{mode}.model"]
            if exchange:
                return [f"input.{extension}", f"{mode}.{extension}"]
            if package.name == "sentencepiece" and source.name == "tokenize.xl":
                return [SPM_MODELS[0], "Hello world!"]
            return case_args(mode) if callable(case_args) else case_args

        if package.name == "sentencepiece":
            for filename in SPM_MODELS:
                shutil.copy2(work / "upstream/python/test" / filename, case)
        jit_args = arguments("jit")
        jit = command([XL, "run", source, *(["--", *jit_args] if jit_args else [])], case, env, timeout=run_timeout)
        command([XL, "build", source, "-o", binary], case, env)
        if library is not None:
            shutil.copy2(library, case)
        for dependency in companions:
            shutil.copy2(dependency, case)
        deploy = dict(os.environ)
        if not WINDOWS:
            deploy["LD_LIBRARY_PATH"] = str(case)
        aot = command([binary, *arguments("aot")], case, deploy, timeout=run_timeout)
        if exchange:
            for mode in ("jit", "aot"):
                command([probe, "inspect", f"{mode}.{extension}"], case, probe_env)
        if imported:
            compare_import(work, case, "jit")
            compare_import(work, case, "aot")
        if export:
            compare_export(work, case, "jit", jit)
            compare_export(work, case, "aot", aot)
        if training:
            compare_trained(work, case, "jit", jit)
            compare_trained(work, case, "aot", aot)
        elif jit != expected or aot != expected:
            raise RuntimeError(f"{source} expected {expected!r} JIT {jit!r} AOT {aot!r}")
        results.append({"source": source.name, "sha256": sha(source)})
        print("PASS check JIT AOT", source.name, flush=True)
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name", choices=SOURCES)
    parser.add_argument("--work", type=Path, required=True, help="External build and cache directory")
    parser.add_argument("--fetch", action="store_true", help="Download the pinned archive if missing")
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--verify-rebuild", action="store_true",
                        help="Rebuild in another directory using the same dependency cache and compare bytes")
    args = parser.parse_args()
    base = args.work.resolve()
    if ROOT in base.parents or base == ROOT:
        parser.error("Select an external work directory")
    if platform.machine().lower() not in ("amd64", "x86_64") or platform.system() not in ("Linux", "Windows"):
        parser.error("Use a Windows or Linux x64 host")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"{args.name}-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler = compiler_identity()
    inputs = ROOT / "lib/bindings" / args.name
    binding = tree(inputs)
    source = upstream(args.name, base / "downloads", work, args.fetch)
    package, library = build(args.name, source, work, args.cxx, args.fetch)
    archive, package = archive_package(package, work)
    library = package / "native" / library.name
    tests = verify(package, library, work)
    if args.verify_rebuild:
        repeat = Path(tempfile.mkdtemp(prefix=f"{args.name}-{PLATFORM}-repeat-", dir=base))
        second_source = upstream(args.name, base / "downloads", repeat, False)
        second_package, _ = build(args.name, second_source, repeat, args.cxx, False)
        second_archive, second_copy = archive_package(second_package, repeat)
        if sha(archive) != sha(second_archive):
            a, b = tree(package), tree(second_copy)
            different = sorted(key for key in a.keys() | b.keys() if a.get(key) != b.get(key))
            raise RuntimeError(f"Rebuild differs at {second_archive}: {different or ['ZIP metadata']}")
        print("PASS identical rebuild", second_archive, flush=True)
    if compiler_identity() != compiler or tree(inputs) != binding:
        raise RuntimeError("Compiler or binding changed during validation")
    report = {"name": args.name, "platform": PLATFORM, "upstreamSha256": SOURCES[args.name][-1],
              "upstreamVersion": SOURCES[args.name][2], "nativeSha256": sha(library),
              "archive": archive.as_posix(), "archiveSha256": sha(archive),
              "compiler": compiler, "sources": binding, "tests": tests,
              "checks": ["check", "JIT", "AOT"], "installed": False}
    if args.name == "libsvm":
        report["checks"].extend(["svm-predict",
                                 "svm-train: 4 probability-enabled models, C-SVC and epsilon-SVR, linear and RBF",
                                 "128 svm-predict comparisons per mode, exact labels and SVR tolerance 1e-10",
                                 "svm-predict -b 1: 2 imported and 1 locally trained classifier per mode",
                                 "96 probability argmax labels and 288 ordered scores per mode, tolerance 1e-6",
                                 "identical svm-predict output after JIT and AOT re-export of all four models"])
    if args.name in ("libsvm", "hnswlib"):
        report["builders"] = {name: sha(ROOT / "tools" / name) for name in
                              ("check_ml_extlibs.py", "check_core_extlibs.py")}
    if args.name == "hnswlib":
        report["checks"].extend(["exhaustive top-5 comparison after deletion: 3 spaces, 4 queries",
                                 "60 batched queries after reload, five label filters per space vs Python: 264 IDs and distances",
                                 "unmodified hnswlib v0.8.0 reads and writes native indexes in both directions",
                                 "257-point byte-identical graph round trip, deletion labels, growth and updates",
                                 "three metrics, empty graphs, bounded load, Unicode paths and invalid files"])
    if args.name == "faiss":
        report["checks"].extend(["native Faiss index exchange in both directions",
                                 "Flat and full-probe IVFFlat, L2 and IP, 24 inputs after deletion",
                                 "unfiltered, allow, exclude and both vs Python: 384 top-5 queries, 1920 IDs and scores per mode"])
        report["blas"] = ({"archive": OPENBLAS, "sha256": BLAS_SHA, "licenseSha256": BLAS_NOTICE_SHA}
                          if WINDOWS else {"system": "openblas"})
    if args.name == "sentencepiece":
        report["checks"].extend(["spm_encode and spm_decode in both ID and piece modes: 2 models, 8 inputs each",
                                 "four best segmentations vs nbest_id and nbest_piece on both upstream models",
                                 "unigram ranked and lattice sampling, BPE dropout and invalid inputs",
                                 "xlang trained unigram and BPE: upstream encode and decode 4 samples per model and mode"])
        report["models"] = {f: sha(source / "python/test" / f) for f in SPM_MODELS}
    if args.name in ("faiss", "sentencepiece"):
        builder = "build_faiss_cpu.py" if args.name == "faiss" else "build_sentencepiece.py"
        report["builders"] = {f: sha(ROOT / "tools" / f) for f in ("build_native_archive.py", builder)}
        if args.name == "sentencepiece":
            report["builders"].update({f: sha(ROOT / "tools" / f) for f in
                                       ("check_ml_extlibs.py", "check_core_extlibs.py")})
    if args.verify_rebuild:
        report["checks"].append("byte-identical package in second directory with shared dependency cache")
        report["rebuild"] = {"archive": second_archive.as_posix(), "archiveSha256": sha(second_archive)}
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
