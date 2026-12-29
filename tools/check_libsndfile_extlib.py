"""Build libsndfile outside release and check both directions against FFmpeg and wave."""
import argparse
import json
import math
from pathlib import Path
import platform
import re
import shutil
import struct
import tempfile
import wave
import zipfile

from check_ml_extlibs import (
    ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
    download, sha, tree, verify,
)

BINDING = ROOT / "lib/bindings/libsndfile"
LIBRARY = "xlang_libsndfile.dll" if WINDOWS else "libxlang_libsndfile.so"
VERSION = "1.2.2"
DIST = f"libsndfile-{VERSION}-win64"
DIST_SHA = "2173935c0c1ed13cf627951d34483f9d405ead2eb473190461c42ba220643a3f"
NOTICE_SHA = "ad01ea5cd2755f6048383c8d54c88459cd6fcb17757c5c8892f8c5ea060f6140"
FF_WHEEL = "imageio_ffmpeg-0.6.0-py3-none-win_amd64.whl"
FF_SHA = "02fa47c83703c37df6bfe4896aab339013f62bf02c5ebf2dce6da56af04ffc0a"
FF_URL = "https://files.pythonhosted.org/packages/2c/c6/fa760e12a2483469e2bf5058c5faff664acf66cadb4df2ad6205b016a73d/"
CODECS = {"flac": "flac", "aiff": "pcm_s16be", "au": "pcm_s16be", "caf": "pcm_s16le",
          "ogg": "libvorbis", "opus": "libopus", "mp3": "libmp3lame"}
LOSSY = ("ogg", "opus", "mp3")


def build(work, cc, fetch):
    cache = work.parent / "downloads"
    package = work / "extlibs/libsndfile"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    license_file = cache / f"libsndfile-{VERSION}-COPYING"
    download(license_file, f"https://raw.githubusercontent.com/libsndfile/libsndfile/{VERSION}/COPYING",
             NOTICE_SHA, fetch)
    shutil.copy2(license_file, package / "COPYING")
    flags = ["-std=c11", "-O2", "-Wall", "-Wextra", "-shared", "-s", "-I", package / "include",
             "-I", XL.parent / "include"]
    dependencies = []
    if WINDOWS:
        archive = cache / f"{DIST}.zip"
        download(archive, f"https://github.com/libsndfile/libsndfile/releases/download/{VERSION}/{DIST}.zip",
                 DIST_SHA, fetch)
        dep = lib.parent / "sndfile.dll"
        with zipfile.ZipFile(archive) as sdk:
            (work / "sndfile.h").write_bytes(sdk.read(f"{DIST}/include/sndfile.h"))
            dep.write_bytes(sdk.read(f"{DIST}/bin/sndfile.dll"))
        dependencies.append("native/sndfile.dll")
        exports = re.findall(r"\b(xl_snd_\w+)\(", (package / "include/xl_sndfile.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        flags.extend(["-I.", "-static", "-Wl,--no-insert-timestamp"])
        link = [dep.relative_to(work), "binding.def"]
    else:
        if command(["pkg-config", "--modversion", "sndfile"], work).strip() != VERSION:
            raise ValueError(f"Expected the libsndfile {VERSION} development package")
        (work / "binding.map").write_text("{ global: xl_snd_*; local: *; };\n", encoding="ascii")
        flags.append("-fPIC")
        link = ["-lsndfile", "-Wl,--version-script=binding.map"]
    command([cc, *flags, BINDING / "native/binding.c", *link, "-lm", "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "libsndfile", "version": "2.1.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/libsndfile.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [*dependencies, spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def reference_tool(work, fetch):
    if WINDOWS:
        wheel = work.parent / "downloads" / FF_WHEEL
        download(wheel, FF_URL + FF_WHEEL, FF_SHA, fetch)
        exe = work / "ffmpeg.exe"
        with zipfile.ZipFile(wheel) as archive:
            exe.write_bytes(archive.read("imageio_ffmpeg/binaries/ffmpeg-win-x86_64-v7.1.exe"))
        return exe
    path = shutil.which("ffmpeg")
    if not path:
        raise ValueError("Install FFmpeg with Vorbis, Opus and MP3 encoders")
    return Path(path)


def transcode(ffmpeg, case, source, target, codec):
    command([ffmpeg, "-nostdin", "-v", "error", "-threads", "1", "-i", source, "-c:a", codec, target], case)


def prepare_audio(ffmpeg, case):
    signal = bytearray()
    for i in range(48000):
        t = i / 48000
        left = round(12000 * math.sin(math.tau * (173 * t + 311 * t * t)))
        right = round(9200 * math.sin(math.tau * (1569 * t - 320 * t * t)))
        signal.extend(struct.pack("<hh", left, right))
    with wave.open(str(case / "reference.wav"), "wb") as dest:
        dest.setparams((2, 2, 48000, 0, "NONE", "not compressed"))
        dest.writeframes(signal)
    for extension, codec in CODECS.items():
        transcode(ffmpeg, case, "reference.wav", "reference." + extension, codec)
    return bytes(signal)


def check_wav(path, original, lossy):
    with wave.open(str(path)) as src:
        if (src.getnchannels(), src.getsampwidth(), src.getframerate()) != (2, 2, 48000):
            raise ValueError(f"Unexpected decoded audio parameters: {path}")
        result = src.readframes(src.getnframes())
    if not lossy:
        if original != result:
            raise ValueError(f"PCM does not match: {path}")
        return {"frames": len(result) // 4, "pcmIdentical": True}
    if abs(len(original) - len(result)) > 4 * 1152:
        raise ValueError(f"Duration differs by more than one MP3 frame: {path}")
    samples = list(zip(struct.iter_unpack("<hh", original), struct.iter_unpack("<hh", result)))
    scores = []
    for channel in (0, 1):
        power = sum(a[channel] ** 2 for a, b in samples)
        error = sum((a[channel] - b[channel]) ** 2 for a, b in samples)
        scores.append(round(10 * math.log10(power / max(1, error)), 3))
    if min(scores) < 12:
        raise ValueError(f"Unexpected loss of signal {scores} in {path}")
    return {"frames": len(result) // 4, "signalToNoiseDb": scores}


def compare(ffmpeg, case, signal, mode):
    result = {}
    for extension in ("wav", *CODECS):
        decoded = f"{mode}-check-{extension}.wav"
        transcode(ffmpeg, case, f"{mode}-out.{extension}", decoded, "pcm_s16le")
        mem_decoded = f"{mode}-mem-check-{extension}.wav"
        transcode(ffmpeg, case, f"{mode}-mem-out.{extension}", mem_decoded, "pcm_s16le")
        result[extension] = {
            "write": check_wav(case / decoded, signal, extension in LOSSY),
            "read": check_wav(case / f"{mode}-from-{extension}.wav", signal, extension in LOSSY),
            "memoryWrite": check_wav(case / mem_decoded, signal, extension in LOSSY),
            "memoryRead": check_wav(case / f"{mode}-mem-from-{extension}.wav", signal, extension in LOSSY),
        }
        for disk, memory in [(decoded, mem_decoded), (f"{mode}-from-{extension}.wav",
                                                       f"{mode}-mem-from-{extension}.wav")]:
            with wave.open(str(case / disk), "rb") as a, wave.open(str(case / memory), "rb") as b:
                if a.readframes(a.getnframes()) != b.readframes(b.getnframes()):
                    raise ValueError(f"Memory and disk PCM differ for {memory}")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Choose a directory outside the repository")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"libsndfile-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    ffmpeg = reference_tool(work, args.fetch)
    archive, package = build(work, args.cc, args.fetch)
    exchanges = []

    def prepare(case, source):
        if source.name == "exchange.xl":
            exchanges.append((case, prepare_audio(ffmpeg, case)))
            return lambda mode: [mode]
        return []

    native = package / "native"
    tests = verify(package, native / LIBRARY, work, prepare=prepare,
                   companions=[native / "sndfile.dll"] if WINDOWS else [])
    (case, signal), = exchanges
    results = {mode: compare(ffmpeg, case, signal, mode) for mode in ("jit", "aot")}
    report = {
        "name": "libsndfile", "platform": PLATFORM, "upstreamVersion": VERSION,
        "compiler": compiler, "cc": command([args.cc, "--version"], work).splitlines()[0],
        "ffmpeg": command([ffmpeg, "-version"], work).splitlines()[0], "ffmpegSha256": sha(ffmpeg),
        "tests": tests, "sources": sources, "reference": results, "installed": False,
        "native": tree(native), "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "builders": {name: sha(ROOT / "tools" / name)
                     for name in ("check_libsndfile_extlib.py", "check_ml_extlibs.py")},
        "checks": ["check", "JIT", "AOT", "memory and disk paths return identical PCM for all eight formats",
                   "memory size failures during writing and finalization", "FFmpeg and Python wave interoperability in both directions",
                   "PCM and float levels, metadata, seeks, invalid input and atomic output"],
    }
    if WINDOWS:
        report["upstreamSha256"] = DIST_SHA
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"libsndfile-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, args.cc, False)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical rebuild in another directory")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
