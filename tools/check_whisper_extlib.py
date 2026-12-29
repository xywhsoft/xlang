"""Build whisper.cpp and verify English WAV and PCM recognition and timed subtitles."""
import argparse
import json
import math
from pathlib import Path
import wave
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


BINDING = ROOT / "lib/bindings/whisper"
LIBRARY = "xlang_whisper.dll" if WINDOWS else "libxlang_whisper.so"
VERSION = "1.9.6"
DIGEST = "7ab15dc88022d2425ad94dcffd8abbf1b6d7018089b4e48d6b40780738e0b445"
MODEL = "ggml-tiny.en-q5_1.bin"
MODEL_URL = ("https://huggingface.co/ggerganov/whisper.cpp/resolve/"
             "5359861c739e955e79d9a303bcbc70fb988958b1/" + MODEL)
MODEL_SHA = "c77c5766f1cef09b6b7d47f21b546cbddd4157886b3b5d6d4f709e91e66c7c2b"
AUDIO_SHA = "59dfb9a4acb36fe2a2affc14bacbee2920ff435cb13cc314a08c13f66ba7860e"


def compile_whisper(work, args):
    src = Path(f"whisper.cpp-{VERSION}")
    cmd = ["cmake", "-S", src, "-B", "build", "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_SHARED_LIBS=OFF",
           "-DCMAKE_POSITION_INDEPENDENT_CODE=ON", f"-DCMAKE_C_COMPILER={args.cc}",
           f"-DCMAKE_CXX_COMPILER={args.cxx}", "-DGGML_NATIVE=OFF", "-DGGML_OPENMP=OFF",
           "-DGGML_BUILD_EXAMPLES=OFF", "-DGGML_BUILD_TESTS=OFF", "-DGGML_LLAMAFILE=OFF",
           "-DGGML_AVX=OFF", "-DGGML_AVX2=OFF", "-DGGML_FMA=OFF", "-DGGML_F16C=OFF",
           "-DGGML_BMI2=OFF", "-DGGML_SSE42=OFF", "-DGGML_BLAS=OFF", "-DGGML_BACKEND_DL=OFF",
           "-DGGML_CCACHE=OFF", "-DWHISPER_BUILD_TESTS=OFF", "-DWHISPER_BUILD_EXAMPLES=OFF",
           "-DWHISPER_BUILD_SERVER=OFF", "-DWHISPER_CURL=OFF", "-DWHISPER_BUILD_IS_DEV=OFF"]
    remap = f"-ffile-prefix-map={work.as_posix()}=."
    cmd.extend(["-DCMAKE_C_FLAGS=" + remap, "-DCMAKE_CXX_FLAGS=" + remap])
    if WINDOWS:
        cmd += ["-G", "MinGW Makefiles"]
    for step in [cmd, ["cmake", "--build", "build", "--target", "whisper", "--parallel", str(args.jobs)]]:
        with (work / "compile.log").open("ab") as log:
            result = subprocess.run(step, cwd=work, stdout=log, stderr=subprocess.STDOUT, timeout=5400,
                                    env=dict(os.environ, SOURCE_DATE_EPOCH="946684800"))
        if result.returncode:
            raise RuntimeError(f"whisper.cpp build failed. See {log.name}")
    archives = []
    for name in ("whisper", "ggml", "ggml-cpu", "ggml-base"):
        archives.append(next(p for p in (work / "build").rglob("*.a") if p.name in (f"lib{name}.a", f"{name}.a")))
    return archives


def link_package(work, cxx, archives):
    package = work / "extlibs/whisper"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    for name in ("LICENSE", "AUTHORS"):
        shutil.copy2(work / f"whisper.cpp-{VERSION}" / name, package)
    link = ["-Wl,--start-group", *archives, "-Wl,--end-group"]
    if WINDOWS:
        exports = re.findall(r"\b(xl_whisper_\w+)\(", (package / "include/xl_whisper.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_whisper_*; local: *; };\n", encoding="ascii")
        link.extend(["-Wl,--version-script=binding.map", "-ldl", "-pthread"])
    command([cxx, "-std=c++17", "-O2", "-DNDEBUG", "-Wall", "-Wextra", "-shared", "-s",
             "-I", package / "include", "-I", XL.parent / "include", "-I", f"whisper.cpp-{VERSION}/include",
             "-I", f"whisper.cpp-{VERSION}/ggml/include",
             BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "whisper", "version": "2.2.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/pcm.xl", "src/model.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def build(work, args):
    path = work.parent / "downloads" / f"whisper-{VERSION}.tar.gz"
    url = f"https://codeload.github.com/ggml-org/whisper.cpp/tar.gz/refs/tags/v{VERSION}"
    download(path, url, DIGEST, args.fetch)
    with tarfile.open(path) as tar:
        tar.extractall(work, filter="data")
    archive = compile_whisper(work, args)
    return link_package(work, args.cxx, archive)


def check_resampling(work, cxx):
    """Compare the same converter used by the binding to analytic audio signals."""
    probe = work / "resample.cc"
    probe.write_text(r"""
#include "audio.h"
#include <fstream>
#include <iterator>

int main(int argc, char **argv) {
    std::ofstream output("resampled.f32", std::ios::binary);
    for (int i = 1; i < argc; ++i) {
        std::ifstream input(argv[i], std::ios::binary);
        std::vector<char> data(std::istreambuf_iterator<char>(input), {});
        auto samples = whisper_audio::convert(data.data(), data.size(), true, 0, 0);
        if (samples.empty()) return 1;
        output.write(reinterpret_cast<const char *>(samples.data()), samples.size() * sizeof(float));
    }
    return output.flush() ? 0 : 2;
}
""", encoding="ascii")
    binary = work / ("resample.exe" if WINDOWS else "resample")
    command([cxx, "-std=c++17", "-O2", "-I", BINDING / "native", probe, "-o", binary], work)
    tests = []
    for rate in (8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000, 88200, 96000):
        # The second channel reverses the DC offset. High tones should be
        # rejected before decimation rather than aliasing into the passband.
        for freq in ([997, 9750] if rate >= 22050 else [997]):
            path = work / f"tone-{rate}-{freq}.wav"
            frames = rate // 5 + 7
            pcm = bytearray()
            for i in range(frames):
                value = round(16384 * math.sin(math.tau * freq * i / rate))
                pcm.extend(struct.pack("<hh", value + 4000, value - 4000))
            with wave.open(str(path), "wb") as wav:
                wav.setparams((2, 2, rate, 0, "NONE", ""))
                wav.writeframes(pcm)
            tests.append((path, freq, math.ceil(frames * 16000 / rate)))
    command([binary, *(p for p, _, _ in tests)], work)
    actual = (work / "resampled.f32").read_bytes()
    offset = 0
    maximum = {"passband": 0, "stopband": 0}
    for path, freq, count in tests:
        samples = struct.unpack_from(f"<{count}f", actual, offset)
        offset += count * 4
        if not all(math.isfinite(v) for v in samples):
            raise ValueError(f"Non-finite samples in {path}")
        band = "passband" if freq < 8000 else "stopband"
        # Exclude just the edge region influenced by the endpoint extension.
        for i in range(48, count - 48):
            expected = 0.5 * math.sin(math.tau * freq * i / 16000) if freq < 8000 else 0
            maximum[band] = max(maximum[band], abs(samples[i] - expected))
    if offset != len(actual) or max(maximum.values()) > 0.0002:
        raise ValueError(f"Wrong output length, gain, phase or aliasing: {maximum}")
    return {"rates": 11, "tones": len(tests), "samples": offset // 4, "maxAbsoluteError": maximum}


def fixtures(case, model, audio, errors=False):
    if errors:
        # A complete vocabulary without any tensor records is an upstream test stub.
        data = model.read_bytes()
        offset = 56 + 4 * 80 * 201
        count, = struct.unpack_from("<I", data, offset)
        offset += 4
        for _ in range(count):
            offset += 4 + struct.unpack_from("<I", data, offset)[0]
        (case / "empty.bin").write_bytes(data[:offset])
        (case / "truncated.bin").write_bytes(data[:-1])
        return
    with wave.open(str(audio), "rb") as sample:
        if (sample.getnchannels(), sample.getframerate(), sample.getsampwidth()) != (1, 16000, 2):
            raise ValueError("Expected mono 16 kHz PCM16")
        (case / "sample.pcm").write_bytes(sample.readframes(sample.getnframes()))
    # Convert each mono frame to three stereo frames at 48 kHz. Different
    # channels exercise averaging while retaining the original sample mean.
    stereo = bytearray()
    for value, in struct.iter_unpack("<h", (case / "sample.pcm").read_bytes()):
        delta = min(3000, 32767 - value, value + 32768)
        stereo.extend(struct.pack("<hh", value - delta, value + delta) * 3)
    (case / "paired.pcm").write_bytes(stereo)
    with wave.open(str(case / "paired.wav"), "wb") as wav:
        wav.setparams((2, 2, 48000, 0, "NONE", ""))
        wav.writeframes(stereo)
    for name, rate, channels, width, length in (
            ("unlisted", 16001, 1, 2, 4000), ("three", 16000, 3, 2, 12000),
            ("half-frame", 16000, 2, 2, 8002), ("short", 48000, 2, 2, 4799 * 4),
            ("unsigned", 8000, 1, 1, 4000)):
        with wave.open(str(case / f"{name}.wav"), "wb") as wav:
            wav.setparams((channels, width, rate, 0, "NONE", ""))
            wav.writeframes(bytes(length))
    data = audio.read_bytes()
    (case / "语音.wav").write_bytes(data)
    (case / "truncated.wav").write_bytes(data[:-1])
    for name, offset, value in [("rate", 24, 8000), ("stereo", 22, 2), ("bad-size", 16, 0xffffffff)]:
        invalid = bytearray(data)
        struct.pack_into("<H" if name == "stereo" else "<I", invalid, offset, value)
        (case / f"{name}.wav").write_bytes(invalid)


REFERENCE = ("and so my fellow americans ask not what your country can do for you "
             "ask what you can do for your country").split()


def words(text):
    return re.findall("[a-z]+", text.lower())


def compare(case, mode, repeats=1):
    plain = case / (mode + ".txt")
    srt = case / (mode + ".srt")
    text = plain.read_text(encoding="utf-8")
    if words(text) != REFERENCE * repeats:
        raise ValueError(f"Transcript differs from reference: {text!r}")
    segments, contents = [], []

    def milliseconds(stamp):
        h, m, s, fraction = map(int, re.split("[:,]", stamp))
        return ((h * 60 + m) * 60 + s) * 1000 + fraction

    for i, block in enumerate(srt.read_text(encoding="utf-8").strip().split("\n\n"), 1):
        number, interval, content = block.split("\n", 2)
        if str(i) != number or not re.fullmatch(r"\d\d:\d\d:\d\d,\d{3} --> \d\d:\d\d:\d\d,\d{3}", interval):
            raise ValueError(f"Malformed SRT entry {block!r}")
        start, end = map(milliseconds, interval.split(" --> "))
        if not (segments[-1][1] if segments else 0) <= start < end <= 11000 * repeats or not content.strip():
            raise ValueError("Invalid speech segment")
        segments.append([start, end])
        contents.extend(words(content))
    if contents != REFERENCE * repeats or segments[0][0] > 1000 or segments[-1][1] < 11000 * repeats - 2000:
        raise ValueError("Missing speech or incorrect timing")
    return {"text": sha(plain), "srt": sha(srt), "words": len(contents), "segmentsMs": segments}


def exercise(work, package, model):
    audio = work / f"whisper.cpp-{VERSION}/samples/jfk.wav"
    if sha(audio) != AUDIO_SHA:
        raise ValueError("Unexpected upstream speech sample")
    cases = {}

    def prepare(case, source):
        if source.name == "transcribe.xl":
            return [str(model), str(audio)]
        if source.name == "errors.xl":
            fixtures(case, model, audio, errors=True)
        if source.name in ("speech.xl", "stereo.xl", "long_audio.xl"):
            fixtures(case, model, audio)
            if source.name == "long_audio.xl":
                (case / "重复.pcm").write_bytes((case / "sample.pcm").read_bytes() * 2)
            cases[source.stem] = case
            return lambda mode: [str(model), mode]
        return []

    # Each equivalence test performs two complete CPU transcriptions. Keep
    # both in one process to verify model reuse and previous result lifetime.
    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare, run_timeout=900)
    case = cases["speech"]
    stereo = cases["stereo"]
    results = {mode: compare(case, mode) for mode in ("jit", "aot")}
    paired = {mode: compare(stereo, mode + "-paired") for mode in ("jit", "aot")}
    if results["jit"] != results["aot"] or paired["jit"] != paired["aot"] or sha(model) != MODEL_SHA:
        raise ValueError("Transcription or weights changed")
    recording = cases["long_audio"]
    repeated = {mode: compare(recording, mode, 2) for mode in ("jit", "aot")}
    for mode, output in repeated.items():
        single = results[mode]["segmentsMs"]
        if output["segmentsMs"] != single + [[a + 11000, b + 11000] for a, b in single]:
            raise ValueError("PCM file block timestamps differ from independent 11-second transcription")
    if repeated["jit"] != repeated["aot"]:
        raise ValueError("PCM file results differ between JIT and AOT")
    return tests, {"audio": AUDIO_SHA, "pcm": sha(case / "sample.pcm"), "results": results,
                   "twoBlocks": repeated, "twoBlocksPCM": sha(recording / "重复.pcm"),
                   "stereo48k": paired, "stereoPCM": sha(stereo / "paired.pcm")}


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
    work = Path(tempfile.mkdtemp(prefix=f"whisper-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_whisper_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    if not 1 <= args.jobs <= 32:
        parser.error("Choose 1 to 32 compiler jobs")
    model = base / "downloads" / MODEL
    download(model, MODEL_URL, MODEL_SHA, args.fetch)
    resampling = check_resampling(work, args.cxx)
    archive, package = build(work, args)
    tests, reference = exercise(work, package, model)
    report = {
        "name": "whisper", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": VERSION, "sha256": DIGEST},
        "cc": command([args.cc, "--version"], work).splitlines()[0],
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "cmake": command(["cmake", "--version"], work).splitlines()[0],
        "native": tree(package / "native"), "builders": builders,
        "model": {"name": MODEL, "url": MODEL_URL, "sha256": MODEL_SHA, "packaged": False},
        "reference": {**reference, "resampling": resampling}, "runTimeoutSeconds": 900,
        "checks": ["check", "JIT", "AOT", "CPU English recognition of 11 seconds of upstream speech",
                   "all words vs reference, segment order, millisecond bounds, SRT and WAV vs PCM",
                   "48 kHz stereo speech from WAVE and raw PCM, downmix and filtered conversion at 11 rates",
                   "PCM file in two 11-second blocks, 44 reference words and exact SRT time offsets",
                   "truncated weights, missing tensors, invalid WAV and unsupported language, model lifetime"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"whisper-{PLATFORM}-repeat-", dir=base))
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
