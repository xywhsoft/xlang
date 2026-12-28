"""Build a CPU libopus package and exchange raw frames with Xiph's opus_demo."""
import argparse
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
import struct
import tarfile
import tempfile

from build_native_archive import build_archive
from check_ml_extlibs import (
    ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
    download, sha, tree, verify,
)

VERSION = "1.5.2"
DIGEST = "9480e329e989f70d69886ded470c7f8cfe6c0667cc4196d4837ac9e668fb7404"
BINDING = ROOT / "lib/bindings/opus"
LIBRARY = "xlang_opus.dll" if WINDOWS else "libxlang_opus.so"
DEMO = "opus_demo.exe" if WINDOWS else "opus_demo"


def build_codec(work, cc, fetch):
    tarball = work.parent / "downloads" / f"opus-v{VERSION}.tar.gz"
    download(tarball, f"https://codeload.github.com/xiph/opus/tar.gz/refs/tags/v{VERSION}", DIGEST, fetch)
    root = work / "upstream"
    root.mkdir()
    with tarfile.open(tarball) as source:
        for entry in source:
            relative = entry.name.partition("/")[2]
            if not entry.isfile() or not (relative.endswith((".mk", ".h", ".c")) or
                                          relative in ("COPYING", "LICENSE_PLEASE_READ.txt")):
                continue
            path = root / relative
            if not path.resolve().is_relative_to(root):
                raise ValueError(entry.name)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(source.extractfile(entry).read())
    files = []
    for part in ("opus", "silk", "celt"):
        manifest = (root / f"{part}_sources.mk").read_text(encoding="utf-8")
        for key, body in re.findall(r"^([A-Z_0-9]+)\s*=([^=]+?)(?=\n\n|\Z)", manifest, re.M):
            if key in (part.upper() + "_SOURCES", part.upper() + "_SOURCES_FLOAT"):
                files.extend(re.findall(r"[\w/]+\.c\b", body))
    if len(set(files)) != 137:
        raise ValueError("Unexpected Opus portable source list")
    flags = ["-std=c99", "-O2", "-fPIC", "-DOPUS_BUILD", "-DVAR_ARRAYS", "-DHAVE_LRINTF",
             "-DHAVE_LRINT", f'-DPACKAGE_VERSION="{VERSION}"',
             "-Iinclude", "-Isrc", "-Icelt", "-Isilk", "-Isilk/float"]
    archive, flags = build_archive(root, work.parent / "opus-cache", cc, flags, files, "libopus.a")
    command([cc, *flags, "src/opus_demo.c", archive, "-lm", "-o", work / DEMO], root)
    return root, archive


def build(work, cc, fetch):
    root, archive = build_codec(work, cc, fetch)
    package = work / "extlibs/opus"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    for notice in ("COPYING", "LICENSE_PLEASE_READ.txt"):
        shutil.copy2(root / notice, package)
    if WINDOWS:
        names = re.findall(r"\b(xl_opus_\w+)\(", (package / "include/xl_opus.h").read_text())
        exports = work / "binding.def"
        exports.write_text("EXPORTS\n" + "\n".join(names) + "\n", encoding="ascii")
        link = ["-static", "-Wl,--no-insert-timestamp", exports]
    else:
        exports = work / "binding.map"
        exports.write_text("{ global: xl_opus_*; local: *; };\n", encoding="ascii")
        link = ["-fPIC", f"-Wl,--version-script={exports}"]
    command([cc, "-O2", "-std=c99", "-shared", "-s", "-Iinclude", "-I", package / "include",
             "-I", XL.parent / "include", BINDING / "native/binding.c", archive, *link, "-lm",
             "-o", os.path.relpath(lib, root)], root)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "opus", "version": "2.1.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/opus.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": LIBRARY, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


FRAMES = 12
SAMPLES = 960
BLOCK = SAMPLES * 2 * 2


def prepare_exchange(work, case):
    # Two independent frequency sweeps, interleaved signed little-endian samples.
    pcm = bytearray()
    for i in range(FRAMES * SAMPLES):
        t = i / 48000
        pcm.extend(struct.pack("<hh", round(13000 * math.sin(math.tau * (221 * t + 911 * t * t))),
                                round(9500 * math.sin(math.tau * (1569 * t - 1320 * t * t)))))
    (case / "input.pcm").write_bytes(pcm)
    command([work / DEMO, "-e", "audio", "48000", "2", "128000", "-cbr",
             "input.pcm", "reference.bit"], case)
    stream = (case / "reference.bit").read_bytes()
    cursor = 0
    for i in range(FRAMES):
        size, _ = struct.unpack_from(">II", stream, cursor)
        if size != 320 or cursor + 8 + size > len(stream):
            raise ValueError("Invalid opus_demo test stream")
        (case / f"{i}.pcm").write_bytes(pcm[i * BLOCK:(i + 1) * BLOCK])
        (case / f"{i}.packet").write_bytes(stream[cursor + 8:cursor + 8 + size])
        cursor += 8 + size
    return stream[:cursor]


def compare_exchange(work, case, expected, mode):
    stream = bytearray()
    pcm = bytearray()
    for i in range(FRAMES):
        packet = (case / f"{mode}{i}.packet").read_bytes()
        final_range = int((case / f"{mode}{i}.range").read_text())
        stream.extend(struct.pack(">II", len(packet), final_range))
        stream.extend(packet)
        pcm.extend((case / f"{mode}{i}.pcm").read_bytes())
    if stream != expected:
        raise ValueError(f"{mode} packet or final range differs from opus_demo")
    (case / f"{mode}.bit").write_bytes(stream)
    command([work / DEMO, "-d", "48000", "2", f"{mode}.bit", f"{mode}.pcm"], case)
    if len(pcm) != FRAMES * BLOCK or pcm != (case / f"{mode}.pcm").read_bytes():
        raise ValueError(f"{mode} decoder differs from opus_demo")
    # Rebuild the expected CBR sequence directly from opus_demo (six frames
    # per 120 ms packet). Decode the padded wire stream with the standalone tool.
    grouped = bytearray()
    grouped_pcm = bytearray()
    for start in range(0, FRAMES, 6):
        stem = f"{mode}-joined-{start}"
        frames = [(case / f"{i}.packet").read_bytes() for i in range(start, start + 6)]
        if any(p[0] != frames[0][0] or p[0] & 3 for p in frames):
            raise ValueError("Expected compatible single-frame reference packets")
        expected_packet = bytes((frames[0][0] | 3, 6)) + b"".join(p[1:] for p in frames)
        if (case / f"{stem}.packet").read_bytes() != expected_packet:
            raise ValueError("Merged packet differs from reference CBR layout")
        # opus_demo caps an input packet at 1500 bytes and returns success
        # even when rejecting a longer packet. Give it two adjacent halves.
        for suffix, last in (("first", start + 2), ("last", start + 5)):
            padded = (case / f"{stem}.{suffix}").read_bytes()
            if len(padded) != 1280:
                raise ValueError("Wrong transmission length")
            final_range = int((case / f"{mode}{last}.range").read_text())
            grouped.extend(struct.pack(">II", len(padded), final_range))
            grouped.extend(padded)
        grouped_pcm.extend((case / f"{stem}.pcm").read_bytes())
    (case / f"{mode}-joined.bit").write_bytes(grouped)
    command([work / DEMO, "-d", "48000", "2", f"{mode}-joined.bit", f"{mode}-joined.pcm"], case)
    decoded = (case / f"{mode}-joined.pcm").read_bytes()
    if len(decoded) != FRAMES * BLOCK:
        raise ValueError(f"opus_demo produced {len(decoded)} bytes after regrouping")
    if grouped_pcm != pcm or decoded != pcm:
        raise ValueError("Decoded audio changed after regrouping")
    delay = int((case / f"{mode}-delay.txt").read_text())
    if not 0 < delay < SAMPLES:
        raise ValueError("Unexpected encoder lookahead")
    signal = list(struct.iter_unpack("<hh", (case / "input.pcm").read_bytes()))[:-delay]
    restored = list(struct.iter_unpack("<hh", pcm))[delay:]
    scores = []
    for channel in range(2):
        power = sum(a[channel] ** 2 for a in signal)
        error = sum((a[channel] - b[channel]) ** 2 for a, b in zip(signal, restored))
        scores.append(round(10 * math.log10(power / error), 3))
    if min(scores) < 10:
        raise ValueError(f"Unexpected signal degradation in test sweeps: {scores}")
    return {"frames": FRAMES, "sampleRate": 48000, "samplesPerFrame": SAMPLES, "bitrate": 128000,
            "delaySamples": delay, "signalToNoiseDb": scores, "streamSha256": sha(case / f"{mode}.bit"),
            "decodedSha256": sha(case / f"{mode}.pcm"), "mergedPackets": FRAMES // 6,
            "referencePackets": FRAMES // 3, "referencePacketBytes": 1280, "mergedStreamSha256": sha(case / f"{mode}-joined.bit"),
            "mergedDecodedSha256": sha(case / f"{mode}-joined.pcm")}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Choose a work directory outside the repository")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use a Windows or Linux x64 host")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"opus-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, inputs = compiler_identity(), tree(BINDING)
    archive, package = build(work, args.cc, args.fetch)
    exchanges = []

    def prepare(case, source):
        if source.name == "exchange.xl":
            exchanges.append((case, prepare_exchange(work, case)))
            return lambda mode: [mode]
        return []

    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare)
    (case, expected), = exchanges
    results = {mode: compare_exchange(work, case, expected, mode) for mode in ("jit", "aot")}
    report = {
        "name": "opus", "platform": PLATFORM, "upstreamVersion": VERSION, "upstreamSha256": DIGEST,
        "compiler": compiler, "cc": command([args.cc, "--version"], work).splitlines()[0],
        "sources": inputs, "tests": tests, "installed": False, "reference": results,
        "builders": {name: sha(ROOT / "tools" / name) for name in
                     ("check_opus_extlib.py", "build_native_archive.py", "check_ml_extlibs.py")},
        "nativeSha256": sha(package / "native" / LIBRARY),
        "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "checks": ["check", "JIT", "AOT", "5 sample rates x 2 channel layouts x 6 durations",
                   "detected LBRR and recovered audio differs from concealment for identical history",
                   "split and regroup 12 reference packets, decode four padded 60 ms packets with opus_demo",
                   "48 frames, VBR lengths, padding, incompatible packets and reset",
                   "opus_demo packet, final range and PCM comparisons", "delay-aligned stereo sweeps"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"opus-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, args.cc, False)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical rebuild with shared dependency cache")
    if compiler_identity() != compiler or tree(BINDING) != inputs:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
