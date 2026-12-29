"""Build PortAudio for Windows, exercise output with PCM silence and verify its stream clock."""
import argparse
import json
from pathlib import Path
import math
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile

from check_ml_extlibs import (ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/portaudio"
LIBRARY = "xlang_portaudio.dll"
VERSION = "19.7.0"
DIGEST = "5af29ba58bbdbb7bbcefaaecc77ec8fc413f0db6f4c4e286c40c3e1b83174fa0"


def link_package(work, cxx):
    package = work / "extlibs/portaudio"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    shutil.copy2(work / f"portaudio-{VERSION}/LICENSE.txt", package)
    link = [work / "build/libportaudio.a", "-lwinmm", "-lole32", "-luuid"]
    exports = re.findall(r"\b(xl_pa_\w+)\(", (package / "include/xl_portaudio.h").read_text())
    (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
    link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    command([cxx, "-std=c++17", "-O2", "-DNDEBUG", "-Wall", "-Wextra", "-shared", "-s",
             "-I", package / "include", "-I", XL.parent / "include", "-I", f"portaudio-{VERSION}/include",
             BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "portaudio", "version": "2.1.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/audio.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def build(work, args):
    path = work.parent / "downloads" / f"portaudio-{VERSION}.tar.gz"
    url = f"https://codeload.github.com/PortAudio/portaudio/tar.gz/refs/tags/v{VERSION}"
    download(path, url, DIGEST, args.fetch)
    with tarfile.open(path) as tar:
        tar.extractall(work, filter="data")
    configure = ["cmake", "-S", f"portaudio-{VERSION}", "-B", "build", "-G", "MinGW Makefiles",
                 "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_C_STANDARD=11", "-DPA_USE_ASIO=OFF",
                 "-DPA_USE_DS=OFF", "-DPA_USE_WDMKS=OFF", "-DPA_USE_WDMKS_DEVICE_INFO=OFF",
                 "-DPA_USE_WMME=ON", "-DPA_USE_WASAPI=ON", "-DPA_BUILD_STATIC=ON",
                 "-DPA_BUILD_SHARED=OFF", "-DPA_BUILD_TESTS=OFF", "-DPA_BUILD_EXAMPLES=OFF",
                 f"-DCMAKE_C_COMPILER={args.cc}", f"-DCMAKE_CXX_COMPILER={args.cxx}",
                 "-DPA_UNICODE_BUILD=ON", f"-DCMAKE_C_FLAGS=-ffile-prefix-map={work.as_posix()}=."]
    for step in [configure, ["cmake", "--build", "build", "--parallel", str(args.jobs)]]:
        with (work / "compile.log").open("ab") as log:
            result = subprocess.run(step, cwd=work, stdout=log, stderr=subprocess.STDOUT, timeout=900,
                                    env=dict(os.environ, SOURCE_DATE_EPOCH="946684800"))
        if result.returncode:
            tail = Path(log.name).read_text(encoding="utf-8", errors="replace")[-2000:]
            raise RuntimeError(f"PortAudio build failed: {tail}")
    return link_package(work, args.cxx)


def measured(case, mode, optional=False):
    line = (case / f"{mode}.txt").read_text(encoding="utf-8").strip()
    if optional and not line:
        return None
    api, rate, frames, seconds, interruptions = line.split()
    api, rate, frames, interruptions = map(int, (api, rate, frames, interruptions))
    seconds = float(seconds)
    if (api not in (2, 13) or rate < 1000 or frames != 16384 or interruptions < 0 or
            not math.isfinite(seconds) or seconds <= 0):
        raise ValueError("Invalid audio stream observation")
    if optional and api != 13:
        raise ValueError("Expected Windows WASAPI")
    return {"hostApi": api, "rate": rate, "frames": frames, "seconds": seconds, "interruptions": interruptions}


def exercise(work, package):
    cases = {}

    def prepare(case, source):
        if source.name == "devices.xl":
            return ["--silent"]
        if source.name in ("output.xl", "wasapi.xl", "queue.xl"):
            cases[source.name] = case
            (case / "silence.s16le").write_bytes(bytes(2048))
            return lambda mode: [mode + ".txt"]
        return []

    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare)
    results = {}
    for mode in ("jit", "aot"):
        info = (cases["queue.xl"] / f"{mode}.txt").read_text(encoding="utf-8")
        api, rate, consumed, silence = map(int, info.split())
        if api not in (2, 13) or rate < 1000 or consumed != 2563 or silence < 509:
            raise ValueError("Incorrect callback consumption or silence padding")
        results[mode] = {"queued": {"hostApi": api, "rate": rate, "consumed": consumed, "silenceFrames": silence},
                         "default": measured(cases["output.xl"], mode),
                         "wasapi": measured(cases["wasapi.xl"], mode, optional=True)}
    return tests, results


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
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"portaudio-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_portaudio_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    if not 1 <= args.jobs <= 32:
        parser.error("Choose 1 to 32 compiler jobs")
    cmake = command(["cmake", "--version"], work).splitlines()[0]
    command([args.cxx, "-std=c++17", "-O2", "-static", "-Wall", "-Wextra", "-Werror",
             BINDING / "native/test_ring.cc", "-o", "test-ring.exe"], work)
    command([work / "test-ring.exe"], work)
    print("PASS native FIFO and two-thread stereo queue", flush=True)
    archive, package = build(work, args)
    tests, reference = exercise(work, package)
    report = {
        "name": "portaudio", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": VERSION, "sha256": DIGEST},
        "cc": command([args.cc, "--version"], work).splitlines()[0],
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "cmake": cmake,
        "native": tree(package / "native"), "builders": builders,
        "reference": reference,
        "checks": ["check", "JIT", "AOT", "device enumeration, output format, actual PCM16 silence and stream time",
                   "stop and drain, restart and abort, stream survives context close, optional WASAPI output",
                   "native 4096-step FIFO comparison and 100003 stereo frames across two threads",
                   "callback output, queue backpressure, silence padding, drain, restart and discard",
                   "invalid device, partial frame, wrong direction, stopped write and closed handles"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"portaudio-{PLATFORM}-repeat-", dir=base))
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
