"""Build the HarfBuzz package and compare positioned glyphs with upstream hb-shape."""
import argparse
import json
from pathlib import Path
import platform
import re
import shutil
import tempfile
import zipfile

from build_harfbuzz import BASE_URL, DIGEST, FONTS, VERSION, prepare
from check_ml_extlibs import (
    ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
    download, sha, tree, verify,
)

BINDING = ROOT / "lib/bindings/harfbuzz"
LIBRARY = "xlang_harfbuzz.dll" if WINDOWS else "libxlang_harfbuzz.so"
CLI_SHA = "74cb07d47138f99ac62527e272c952f95c1efe75af602f79f9a21b48d6b73fb1"
CASES = [
    ("ligatures", "roboto.ttf", "office AV", {}),
    ("features", "roboto.ttf", "office AV", {"features": "liga=0,kern=0"}),
    ("range", "roboto.ttf", "office office", {"features": "liga[0:6]=0"}),
    ("combining", "roboto.ttf", "x\u0301 café", {"scale": (768, 960)}),
    ("arabic", "arabic.ttf", "السَّلَامُ", {"language": "ar"}),
    ("arabic-rtl", "arabic.ttf", "الكتاب", {"direction": "rtl", "script": "Arab", "language": "ar"}),
    ("vertical", "japanese.ttf", "日本語", {"direction": "ttb", "script": "Hani", "language": "ja"}),
    ("horizontal", "japanese.ttf", "日本語", {"language": "ja"}),
    ("light", "variable.ttf", "Hello", {"axes": "wght=300"}),
    ("bold", "variable.ttf", "Hello", {"axes": "wght=700"}),
]


def build(work, cxx, source, core):
    package = work / "extlibs/harfbuzz"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    shutil.copy2(source / "COPYING", package)
    shutil.copy2(source / "src/ms-use/COPYING", package / "COPYING.ms-use")
    flags = ["-std=c++17", "-O2", "-Wall", "-Wextra", "-shared", "-s", "-I", source / "src",
             "-I", package / "include", "-I", XL.parent / "include"]
    link = [core, "-Wl,--gc-sections"]
    if WINDOWS:
        exports = re.findall(r"\b(xl_hb_\w+)\(", (package / "include/xl_harfbuzz.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_hb_*; local: *; };\n", encoding="ascii")
        flags.extend(["-fPIC", "-pthread"])
        link.append("-Wl,--version-script=binding.map")
    command([cxx, *flags, BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "harfbuzz", "version": "2.0.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/harfbuzz.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def reference_tool(work, fetch):
    if WINDOWS:
        archive = work.parent / "downloads" / f"harfbuzz-win64-{VERSION}.zip"
        download(archive, BASE_URL + archive.name, CLI_SHA, fetch)
        with zipfile.ZipFile(archive) as z:
            z.extractall(work / "reference")
        tool = work / "reference/harfbuzz-win64/hb-shape.exe"
    else:
        found = shutil.which("hb-shape")
        if not found:
            raise ValueError("Install hb-shape for the interoperability test")
        tool = Path(found)
    if not command([tool, "--version"], work).splitlines()[0].endswith(" " + VERSION):
        raise ValueError(f"Expected hb-shape {VERSION}")
    return tool


def comparison(work, source, tool):
    lines = [
        "import harfbuzz",
        "func show(harfbuzz.Font font, harfbuzz.Run run)",
        "    for glyph in run.glyphs",
        '        string item = f"{glyph.id} {glyph.cluster} {glyph.xAdvance} {glyph.yAdvance} {glyph.xOffset} {glyph.yOffset} {glyph.flags}"',
        "        auto box = font.extents(glyph.id)",
        "        if box != null",
        '            println(item + f" {box.xBearing} {box.yBearing} {box.width} {box.height}")',
        "        else",
        '            println(item + " 0 0 0 0")',
        "        end",
        "    end",
        "    font.close()",
        "end",
    ]
    expected = []
    counts = {}
    for i, (name, filename, text, config) in enumerate(CASES):
        font = f"font{i}"
        lines.append(f'auto {font} = harfbuzz.Font("{filename}")')
        lines.append(f'println("{name}")')
        expected.append(name)
        path = work / f"{name}.txt"
        path.write_text(text + "\n", encoding="utf-8", newline="\n")
        opts = {key: config.get(key, "") for key in ("direction", "script", "features")}
        opts["language"] = config.get("language", "und")
        args = [tool, source / FONTS[filename], "--text-file=" + path.name, "--output-format=json",
                "--utf8-clusters", "--no-glyph-names", "--show-flags", "--show-extents", "--shapers=ot"]
        args.extend(f"--{key}={value}" for key, value in opts.items() if value)
        if "scale" in config:
            x, y = config["scale"]
            args.append(f"--font-size={x},{y}")
            lines.append(f"{font}.setScale({x}, {y})")
        if "axes" in config:
            axes = config["axes"]
            args.append("--variations=" + axes)
            lines.append(f'{font}.setVariations("{axes}")')
        parameters = ", ".join(f'{key} = "{value}"' for key, value in opts.items())
        lines.append(f'show({font}, {font}.shape("{text}", {parameters}))')
        glyphs = json.loads(command(args, work))
        if not glyphs or any(g["g"] == 0 for g in glyphs):
            raise ValueError(f"Missing reference glyphs in {name}")
        counts[name] = len(glyphs)
        fields = ("g", "cl", "ax", "ay", "dx", "dy", "fl", "xb", "yb", "w", "h")
        for glyph in glyphs:
            expected.append(" ".join(str(glyph.get(key, 0)) for key in fields))
    script = work / "reference.xl"
    script.write_text("\n".join(lines) + "\n", encoding="utf-8")
    output = "\n".join(expected) + "\n"
    (work / "expected.txt").write_bytes(output.encode("ascii"))
    return (script, output), counts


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
    work = Path(tempfile.mkdtemp(prefix=f"harfbuzz-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    source, core = prepare(work, args.cxx, args.fetch)
    tool = reference_tool(work, args.fetch)
    archive, package = build(work, args.cxx, source, core)
    extra, counts = comparison(work, source, tool)

    def fixtures(case, script):
        if script.name in ("shape.xl", "errors.xl", "positions.xl", "reference.xl"):
            for filename, path in FONTS.items():
                shutil.copy2(source / path, case / filename)
        return ["roboto.ttf"] if script.name == "shape.xl" else []

    native = package / "native"
    tests = verify(package, native / LIBRARY, work, prepare=fixtures, extra=[extra])
    report = {
        "name": "harfbuzz", "platform": PLATFORM, "upstreamVersion": VERSION, "upstreamSha256": DIGEST,
        "compiler": compiler, "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "tests": tests, "sources": sources, "installed": False, "coreObjectSha256": sha(core),
        "reference": {"hbShapeSha256": sha(tool), "glyphCounts": counts,
                      "expectedSha256": sha(work / "expected.txt"),
                      "fonts": {name: sha(source / path) for name, path in FONTS.items()}},
        "native": tree(native), "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "builders": {name: sha(ROOT / "tools" / name)
                     for name in ("build_harfbuzz.py", "check_harfbuzz_extlib.py", "check_ml_extlibs.py")},
        "checks": ["check", "JIT", "AOT", "hb-shape glyph IDs, UTF-8 clusters, offsets, advances, flags and extents",
                   "font collection, variable axis validation, feature ranges, vertical and right-to-left runs"],
    }
    if WINDOWS:
        report["reference"]["cliArchiveSha256"] = CLI_SHA
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"harfbuzz-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, args.cxx, source, core)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical package rebuild reusing the same HarfBuzz object")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
