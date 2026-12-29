"""Build TagLib and verify real metadata edits with Mutagen and FFmpeg."""
import argparse
import base64
import json
from pathlib import Path
import platform
import re
import shutil
import sys
import tempfile
import zipfile

import build_taglib
from check_libsndfile_extlib import prepare_audio, reference_tool, transcode
from check_ml_extlibs import (
    ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
    download, sha, tree, verify,
)

BINDING = ROOT / "lib/bindings/taglib"
LIBRARY = "xlang_taglib.dll" if WINDOWS else "libxlang_taglib.so"
MUTAGEN = "mutagen-1.47.0-py3-none-any.whl"
WHEEL_SHA = "edd96f50c5907a9539d8e5bba7245f62c9f520aef333d13392a79a4f70aca719"
WHEEL_URL = "https://files.pythonhosted.org/packages/b0/7a/620f945b96be1f6ee357d211d5bf74ab1b7fe72a9f1525aafbfe3aee6875/"
FORMATS = ("mp3", "flac", "ogg", "opus", "m4a")
COVER = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=")


def build(work, cxx, sdk):
    package = work / "extlibs/taglib"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    for notice in ("COPYING.LGPL", "COPYING.MPL", "utfcpp-LICENSE"):
        shutil.copy2(sdk / notice, package)
    flags = ["-std=c++17", "-DTAGLIB_STATIC", "-O2", "-Wall", "-Wextra", "-shared", "-s",
             "-I", sdk / "include", "-I", sdk / "include/taglib", "-I", package / "include",
             "-I", XL.parent / "include"]
    link = [sdk / "lib/libtag.a"]
    if WINDOWS:
        exports = re.findall(r"\b(xl_tag_\w+)\(", (package / "include/xl_taglib.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_tag_*; local: *; };\n", encoding="ascii")
        flags.extend(["-fPIC", "-pthread"])
        link.append("-Wl,--version-script=binding.map")
    command([cxx, *flags, BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "taglib", "version": "2.1.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/taglib.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": build_taglib.VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def references(work, ffmpeg, fetch):
    wheel = work.parent / "downloads" / MUTAGEN
    download(wheel, WHEEL_URL + MUTAGEN, WHEEL_SHA, fetch)
    with zipfile.ZipFile(wheel) as archive:
        archive.extractall(work / "reference")
    sys.path.insert(0, str(work / "reference"))
    import mutagen
    if not Path(mutagen.__file__).is_relative_to(work / "reference"):
        raise RuntimeError("Unexpected Mutagen import")
    fixtures = work / "fixtures"
    fixtures.mkdir()
    prepare_audio(ffmpeg, fixtures)
    transcode(ffmpeg, fixtures, "reference.wav", "reference.m4a", "aac")
    for ext in FORMATS:
        tags = mutagen.File(fixtures / f"reference.{ext}", easy=True)
        tags["title"] = ["原题"]
        tags["artist"] = ["Artist"]
        tags["album"] = ["专辑"]
        tags["genre"] = ["Jazz"]
        tags.save()
    return mutagen, fixtures


def compare(mutagen, ffmpeg, fixtures, case):
    def pcm(path):
        decoded = case / (path.name + ".pcm")
        command([ffmpeg, "-nostdin", "-v", "error", "-xerror", "-i", path,
                 "-map", "0:a:0", "-c:a", "pcm_s16le", "-f", "s16le", decoded], case)
        if abs(decoded.stat().st_size - 48000 * 4) > 1152 * 4:
            raise ValueError(f"Unexpected decoded length for {path}")
        return sha(decoded)

    result = {}
    for ext in FORMATS:
        original = fixtures / f"reference.{ext}"
        if sha(case / original.name) != sha(original):
            raise ValueError(f"Modified source {ext}")
        digest = pcm(original)
        expected = dict(mutagen.File(original, easy=True))
        del expected["genre"]
        expected["tracknumber"] = ["7"]
        if ext == "flac":
            expected["artist"] = ["甲", "乙"]
        covers = ext in ("mp3", "flac")
        for mode in ("jit", "aot"):
            suffixes = ["成品", "memory"]
            if covers:
                suffixes.extend(["plain", "memory-plain"])
            for suffix in suffixes:
                output = case / f"{mode}-{suffix}.{ext}"
                title = "内存成品" if suffix.startswith("memory") else "最终标题" if suffix == "成品" else "新标题"
                expected["title"] = [title]
                if dict(mutagen.File(output, easy=True)) != expected:
                    raise ValueError(f"Wrong tags in {output}")
                if pcm(output) != digest:
                    raise ValueError(f"Decoded PCM changed in {output}")
                if covers:
                    media = mutagen.File(output)
                    pictures = media.pictures if ext == "flac" else media.tags.getall("APIC")
                    if suffix.endswith("plain"):
                        if pictures:
                            raise ValueError(f"Picture not removed in {output}")
                    else:
                        picture, = pictures
                        if (picture.mime, picture.desc, picture.type, picture.data) != ("image/png", "正面", 3, COVER):
                            raise ValueError(f"Picture mismatch in {output}")
        result[ext] = {"sourceSha256": sha(original), "decodedPcmSha256": digest,
                       "identicalPcmOutputs": 8 if covers else 4, "checkedPictures": covers, "memory": True}
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Choose a directory outside the repository")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"taglib-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    sdk = build_taglib.sdk(work, args.cxx, args.fetch)
    ffmpeg = reference_tool(work, args.fetch)
    mutagen, fixtures = references(work, ffmpeg, args.fetch)
    archive, package = build(work, args.cxx, sdk)
    exchanges = []

    def prepare(case, source):
        if source.name == "exchange.xl":
            for ext in FORMATS:
                shutil.copy2(fixtures / f"reference.{ext}", case)
            (case / "cover.png").write_bytes(COVER)
            exchanges.append(case)
            return lambda mode: [mode]
        if source.name in ("errors.xl", "inspect.xl", "memory.xl"):
            shutil.copy2(fixtures / "reference.mp3", case)
            if source.name != "errors.xl":
                return ["reference.mp3"]
            shutil.copy2(fixtures / "reference.m4a", case)
        return []

    native = package / "native"
    tests = verify(package, native / LIBRARY, work, prepare=prepare)
    case, = exchanges
    report = {
        "name": "taglib", "platform": PLATFORM, "upstreamVersion": build_taglib.VERSION,
        "upstreamSha256": build_taglib.DIGEST, "staticLibrarySha256": sha(sdk / "lib/libtag.a"),
        "zlib": False, "compiler": compiler, "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "cmake": command(["cmake", "--version"], work).splitlines()[0],
        "ffmpeg": command([ffmpeg, "-version"], work).splitlines()[0], "ffmpegSha256": sha(ffmpeg),
        "mutagen": MUTAGEN, "mutagenSha256": WHEEL_SHA, "tests": tests, "sources": sources,
        "reference": compare(mutagen, ffmpeg, fixtures, case), "installed": False,
        "native": tree(native), "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "builders": {name: sha(ROOT / "tools" / name)
                     for name in ("build_taglib.py", "check_taglib_extlib.py",
                                  "check_libsndfile_extlib.py", "check_ml_extlibs.py")},
        "checks": ["check", "JIT", "AOT", "Mutagen input and output tags, MP3 and FLAC pictures",
                   "file and in-memory edits in five formats, failed memory save recovery",
                   "FFmpeg decoded PCM identity", "invalid input, source changes and failed save recovery"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"taglib-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, args.cxx, sdk)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical package rebuild using the same static SDK")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
