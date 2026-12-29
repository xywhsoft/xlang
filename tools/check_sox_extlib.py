"""Check the SoX extension against generated PCM samples, AIFF, AU, WAV and FLAC."""
import argparse
import json
import math
import os
from pathlib import Path
import platform
import random
import shutil
import struct
import sys
import tempfile
from unittest.mock import patch
import wave
import zipfile

from check_ml_extlibs import (PLATFORM, ROOT, archive_package, command, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/sox"
VERSION = "14.4.2"
NAME = f"sox-{VERSION}-win32.zip"
URL = f"https://downloads.sourceforge.net/project/sox/sox/{VERSION}/{NAME}"
DIGEST = "8072cc147cf1a3b3713b8b97d6844bb9389e211ab9e1101e432193fad6ae6662"


def build(work):
    package = work / "extlibs/sox"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def tool(work, fetch):
    path = work.parent / "downloads" / NAME
    download(path, URL, DIGEST, fetch)
    with zipfile.ZipFile(path) as package:
        for entry in package.namelist():
            if entry == f"sox-{VERSION}/sox.exe" or entry.endswith(".dll"):
                package.extract(entry, work)
    return work / f"sox-{VERSION}/sox.exe"


def samples(case, exe):
    # Deterministic PCM and DC test signals. Keep the reference mix exactly representable.
    rng = random.Random(9175)
    frames = [(4 * rng.randint(-7000, 7000), 4 * rng.randint(-7000, 7000)) for _ in range(8192)]
    raw = b"".join(struct.pack("<hh", *f) for f in frames)
    (case / "source.raw").write_bytes(raw)
    (case / "constant.raw").write_bytes(struct.pack("<h", 4096) * 4000)
    with wave.open(str(case / "双声道.wav"), "wb") as f:
        f.setparams((2, 2, 8000, 0, "NONE", ""))
        f.writeframes(raw)
    big = b"".join(struct.pack(">hh", *f) for f in frames)
    au = struct.pack(">4s5I", b".snd", 24, len(big), 3, 8000, 2)
    (case / "sample.au").write_bytes(au + big)
    common = struct.pack(">4sIHIHHQ", b"COMM", 18, 2, len(frames), 16, 0x400b, 0xfa00000000000000)
    pcm = struct.pack(">4sIII", b"SSND", len(big) + 8, 0, 0) + big
    (case / "sample.aiff").write_bytes(struct.pack(">4sI4s", b"FORM", 4 + len(common) + len(pcm), b"AIFF") + common + pcm)
    command([exe, "--no-dither", "-V1", "-t", "raw", "-r", "8000", "-c", "2", "-e", "signed-integer",
             "-b", "16", "-L", "source.raw", "sample.flac"], case)
    return frames


def compare(case, mode, frames, mixed):
    def pcm(path, rate, channels, count):
        with wave.open(str(path), "rb") as f:
            if f.getparams()[:4] != (channels, 2, rate, count):
                raise ValueError(f"Incorrect WAV parameters: {path}")
            return list(struct.iter_unpack("<" + "h" * channels, f.readframes(count)))

    mix = pcm(mixed, 8000, 1, len(frames))
    mix_error = max(abs(sample[0] - (l + r) / 4) for sample, (l, r) in zip(mix, frames, strict=True))
    trim = pcm(case / f"{mode}-trim.wav", 8000, 2, 2024)
    if trim != [(0, 0)] * 13 + frames[211:2211][::-1] + [(0, 0)] * 11:
        raise ValueError("Trim, reverse or padding differs from independent slice")
    rate = pcm(case / f"{mode}-rate.wav", 16000, 2, 8000)
    if len(rate) != 8000 or any(l != r for l, r in rate):
        raise ValueError("Incorrect resampling size or channel expansion")
    dc_error = max(abs(l - 4096) for l, _ in rate[512:-512])
    normalized = pcm(case / f"{mode}-peak.wav", 8000, 1, 4000)
    peak_error = max(abs(v - 16384) for v, in normalized)
    filtered = pcm(case / f"{mode}-filter.wav", 8000, 1, 4000)
    dc_residual = max(abs(v) for v, in filtered[1024:])
    if len(normalized) != 4000 or len(filtered) != 4000 or max(mix_error, dc_error, peak_error, dc_residual) > 1:
        raise ValueError(f"Excessive PCM deviation: {mix_error}, {dc_error}, {peak_error}, {dc_residual}")
    routed = pcm(case / f"{mode}-routed.wav", 8000, 4, len(frames))
    channels = [((l + r) // 2, (l - r) // 2, -r, 0) for l, r in frames]
    if routed != channels:
        raise ValueError("Matrix routing differs from expected mid, side, inverted right and silent channels")
    mapped = pcm(case / f"{mode}-mapped.wav", 16000, 1, 6000)
    if max(abs(v + 2048) for v, in mapped[512:-512]) > 1:
        raise ValueError("Incorrect channel gain after rate and layout conversion")
    curves = {
        "fade": lambda x: x,
        "quarterSine": lambda x: math.sin(math.pi * x / 2),
        "halfSine": lambda x: (1 - math.cos(math.pi * x)) / 2,
        "logarithmic": lambda x: 10 ** (5 * (x - 1)),
        "parabolic": lambda x: 1 - (1 - x) ** 2,
    }
    fade_errors = {}
    for kind, curve in curves.items():
        start, length, end = (512, 2560, 1024) if kind == "fade" else (256, 1024, 256)
        faded = pcm(case / f"{mode}-{kind}.wav", 8000, 1, length)
        expected = [round(4096 * curve(min(i / start, 1, (length - i) / end))) for i in range(length)]
        error = max(abs(value - target) for (value,), target in zip(faded, expected, strict=True))
        if error > 1:
            raise ValueError(f"Incorrect {kind} fade envelope, max error {error}")
        fade_errors[kind] = error
    return {"routedFrames": len(routed), "fadeErrors": fade_errors, "frames": len(frames), "mixError": mix_error, "dcError": dc_error, "peakError": peak_error,
            "filteredDC": dc_residual, "mixed": sha(mixed),
            "outputs": {name: sha(case / f"{mode}-{name}.wav") for name in ("trim", "rate", "peak", "filter", "routed", "mapped", *curves)}}


def exercise(work, package, exe):
    cases = {}

    def prepare(case, source):
        if source.name in ("mix.xl", "processing.xl"):
            cases[source.name] = case, samples(case, exe)
        if source.name == "mix.xl":
            return lambda mode: ["双声道.wav", mode + "-mix.wav"]
        if source.name == "processing.xl":
            return lambda mode: [mode]
        return []

    with patch.dict(os.environ, PATH=str(exe.parent) + os.pathsep + os.environ["PATH"]):
        os.environ.pop("SOX_OPTS", None)
        if Path(shutil.which("sox")).resolve() != exe.resolve():
            raise ValueError("Unexpected SoX executable on PATH")
        tests = verify(package, None, work, prepare=prepare)
    case, frames = cases["processing.xl"]
    mixed, _ = cases["mix.xl"]
    outputs = {mode: compare(case, mode, frames, mixed / f"{mode}-mix.wav") for mode in ("jit", "aot")}
    if outputs["jit"] != outputs["aot"]:
        raise ValueError("JIT and AOT do not produce identical audio")
    return tests, {"version": VERSION, "executable": sha(exe), "archive": DIGEST, "packaged": False,
                   "input": sha(case / "source.raw"), "results": outputs}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--verify-rebuild", action="store_true")
    parser.add_argument("--fetch", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if platform.system() != "Windows" or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the pinned SoX build")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"sox-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_sox_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, tool(work, args.fetch))
    report = {
        "name": "sox", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "PCM16 WAV, AU, AIFF and FLAC decoding",
                   "stereo mixing, gain, trimming, padding, reverse and normalization vs Python samples",
                   "remix matrix, stereo reconstruction, five fade envelopes and post-resampling gain",
                   "sample-rate and channel conversion, DC filtering, WAV round trip, invalid formats and inputs"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"sox-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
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
