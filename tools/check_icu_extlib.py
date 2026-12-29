"""Verify ICU against Unicode data, Node Intl and optionally the HarfBuzz package."""
import argparse
import json
from pathlib import Path
import platform
import re
import shlex
import shutil
import tarfile
import tempfile
import unicodedata
import zipfile

from check_ml_extlibs import (
    ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
    download, sha, tree, verify,
)

BINDING = ROOT / "lib/bindings/icu"
LIBRARY = "xlang_icu.dll" if WINDOWS else "libxlang_icu.so"
VERSION = "77.1"
DIST = "icu4c-77_1-Win64-MSVC2022.zip"
URL = f"https://github.com/unicode-org/icu/releases/download/release-77-1/{DIST}"
DIGEST = "6b62471ed2895959d6a85c64c58572ac677734547fe8383e6e3fd706a06dc3fa"
DLLS = ("icudt77.dll", "icuuc77.dll", "icuin77.dll") if WINDOWS else ()


def build(work, cxx, fetch):
    package = work / "extlibs/icu"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test", "integration"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    flags = ["-std=c++17", "-O2", "-Wall", "-Wextra", "-shared", "-s", "-DU_SHOW_CPLUSPLUS_API=0",
             "-I", package / "include", "-I", XL.parent / "include"]
    if WINDOWS:
        sdk = work.parent / "downloads" / DIST
        download(sdk, URL, DIGEST, fetch)
        with zipfile.ZipFile(sdk) as archive:
            for name in archive.namelist():
                if name.startswith("include/unicode/"):
                    archive.extract(name, work)
            (package / "LICENSE").write_bytes(archive.read("LICENSE"))
            for name in DLLS:
                (lib.parent / name).write_bytes(archive.read("bin64/" + name))
        exports = re.findall(r"\b(xl_icu_\w+)\(", (package / "include/xl_icu.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        flags.extend(["-I", "include"])
        link = [(lib.parent / name).relative_to(work) for name in DLLS[1:]]
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        if command(["pkg-config", "--modversion", "icu-i18n"], work).strip() != VERSION:
            raise ValueError(f"Expected ICU {VERSION} development files")
        prefix = command(["pkg-config", "--variable=prefix", "icu-i18n"], work).strip()
        shutil.copy2(Path(prefix) / "share/icu" / VERSION / "LICENSE", package)
        flags.extend(["-fPIC", *shlex.split(command(["pkg-config", "--cflags", "icu-i18n"], work))])
        (work / "binding.map").write_text("{ global: xl_icu_*; local: *; };\n", encoding="ascii")
        link = [*shlex.split(command(["pkg-config", "--libs", "icu-i18n"], work)), "-Wl,--version-script=binding.map"]
    command([cxx, *flags, BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "icu", "version": "2.1.0", "format": "xlang-package-1", "kind": "demo6-extlib",
        "abiVersion": "1", "dependencies": [], "links": [spec],
        "loadlibs": ["native/" + name for name in DLLS] + [spec],
        "artifact": {"kind": "source", "xlSources": ["src/icu.xl"], "includeDirs": ["include"]},
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


INTL = r"""
const inputs = JSON.parse(require("node:fs").readFileSync(0, "utf8"));
const result = [];
for (const [type, locale, ...args] of inputs) {
    const [a, b, c, d] = args;
    if (type === "segment") {
        const segments = new Intl.Segmenter(locale, {granularity: a}).segment(b);
        result.push([...segments].map(({segment, index}) => {
            const start = Buffer.byteLength(b.slice(0, index));
            return [start, start + Buffer.byteLength(segment), segment];
        }));
    } else if (type === "compare") {
        result.push(Math.sign(new Intl.Collator(locale, {numeric: c}).compare(a, b)));
    } else if (type === "number") {
        result.push(new Intl.NumberFormat(locale, b).format(a));
    } else if (type === "date") {
        const parts = new Intl.DateTimeFormat(locale, {timeZone: b, hourCycle: "h23",
            year: "numeric", month: "2-digit", day: "2-digit", hour: "2-digit",
            minute: "2-digit", second: "2-digit"}).formatToParts(a);
        const fields = Object.fromEntries(parts.map(({type, value}) => [type, value]));
        result.push(fields.year + "-" + fields.month + "-" + fields.day + " " +
                    fields.hour + ":" + fields.minute + ":" + fields.second);
    } else if (type === "upper") {
        result.push(a.toLocaleUpperCase(locale));
    } else {
        result.push(a.toLocaleLowerCase(locale));
    }
}
console.log(JSON.stringify({result, node: process.versions.node, icu: process.versions.icu}));
"""


def reference(work, node):
    samples = [
        ["segment", "en", "grapheme", "A🇨🇳👩‍💻é\r\n文"],
        ["segment", "zh-CN", "grapheme", "👨‍👩‍👧‍👦测试👍🏽"],
        ["segment", "en", "word", "Café 12.35 can't stop."],
        ["segment", "th", "word", "ภาษาไทย"],
        ["segment", "ja", "sentence", "今日は晴れ。明日は？"],
        ["segment", "en", "sentence", "Next! New? Yes."],
        ["compare", "sv-SE", "z", "ä", False], ["compare", "de-DE", "z", "ä", False],
        ["compare", "en-US", "page2", "page10", True], ["compare", "en-US", "page2", "page10", False],
        ["compare", "fr", "é", "é", False],
        ["number", "de-DE", 1234567.875, {"style": "decimal"}],
        ["number", "en-IN", 1234567.75, {"style": "decimal"}],
        ["number", "en-US", 19.5, {"style": "currency", "currency": "USD"}],
        ["number", "fr-FR", 19.5, {"style": "currency", "currency": "EUR"}],
        ["number", "ja-JP", 1234.0, {"style": "currency", "currency": "JPY"}],
        ["number", "en-US", 0.42, {"style": "percent"}],
        ["date", "en-US", 0, "Asia/Shanghai"],
        ["date", "en-US", 1704067200000, "America/New_York"],
        ["date", "en-US", 1719792000000, "America/New_York"],
        ["lower", "tr", "İIıi"], ["upper", "de", "Grüße"], ["lower", "el", "ΟΣ"],
    ]
    data = json.loads(command([node, "-e", INTL], work, stdin=json.dumps(samples)))
    lines = ["import icu"]
    expected = []

    def quoted(text):
        return json.dumps(text, ensure_ascii=False)

    def output(expr, value):
        lines.append(f"println(codec.hexEncode({expr}))")
        expected.append(value.encode().hex())

    for i, ((kind, locale, *args), result) in enumerate(zip(samples, data.pop("result"), strict=True)):
        if kind == "segment":
            unit, text = args
            lines.append(f'for part in icu.segments({quoted(text)}, "{unit}", "{locale}")')
            lines.append('    println(f"{part.start} {part.stop} " + codec.hexEncode(part.text))')
            lines.append("end")
            expected.extend(f"{start} {stop} {s.encode().hex()}" for start, stop, s in result)
        elif kind == "compare":
            a, b, numeric = args
            lines.append(f'auto c{i} = icu.Collator("{locale}", numeric = {json.dumps(numeric)})')
            lines.append(f"println(c{i}.compare({quoted(a)}, {quoted(b)}))")
            lines.append(f"c{i}.close()")
            expected.append(str(result))
        elif kind == "number":
            value, opts = args
            output(f'icu.formatNumber({value}, "{locale}", "{opts["style"]}", "{opts.get("currency", "")}")', result)
        elif kind == "date":
            output(f'icu.formatDateTime({args[0]}, locale = "{locale}", zone = "{args[1]}")', result)
        else:
            output(f'icu.{kind}({quoted(args[0])}, "{locale}")', result)

    strings = ["café", "①ＦＩﬁ", "각각", "İStraßeς", "Ạ̊", "ぐるま", "𝔸Ⅳ㎏"]
    for text in strings:
        for form in ("NFC", "NFD", "NFKC", "NFKD"):
            output(f'icu.normalize({quoted(text)}, "{form}")', unicodedata.normalize(form, text))
        output(f"icu.foldCase({quoted(text)})", text.casefold())
    script = work / "reference.xl"
    script.write_text("\n".join(lines) + "\n", encoding="utf-8")
    text = "\n".join(expected) + "\n"
    (work / "expected.txt").write_bytes(text.encode("ascii"))
    data.update({"intlCases": len(samples), "pythonUnicodeVersion": unicodedata.unidata_version,
                 "unicodeCases": 5 * len(strings), "expectedSha256": sha(work / "expected.txt")})
    return (script, text), data


def paired(work, package, report, fetch, archive=None):
    import build_harfbuzz as hb

    info = json.loads(report.read_text(encoding="utf-8"))
    archive = archive or Path(info.get("retainedArchive") or info["archive"])
    if info["name"] != "harfbuzz" or info["platform"] != PLATFORM or sha(archive) != info["archiveSha256"]:
        raise ValueError("Unexpected HarfBuzz archive")
    with zipfile.ZipFile(archive) as z:
        z.extractall(work / "unpacked")
    other = package.parent / "harfbuzz"
    if tree(other / "native") != info["native"]:
        raise ValueError("Unexpected HarfBuzz library")
    source = work.parent / "downloads" / f"harfbuzz-{hb.VERSION}.tar.xz"
    download(source, hb.BASE_URL + source.name, hb.DIGEST, fetch)
    with tarfile.open(source) as tar:
        for name in ("roboto.ttf", "arabic.ttf"):
            (work / name).write_bytes(tar.extractfile(f"harfbuzz-{hb.VERSION}/{hb.FONTS[name]}").read())
            if sha(work / name) != info["reference"]["fonts"][name]:
                raise ValueError(f"Invalid integration font: {name}")
    return [other / "native" / f for f in info["native"]], info["archiveSha256"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--node", default="node")
    parser.add_argument("--harfbuzz-report", type=Path)
    parser.add_argument("--harfbuzz-archive", type=Path)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    if args.harfbuzz_archive and not args.harfbuzz_report:
        parser.error("--harfbuzz-archive needs --harfbuzz-report")
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Choose a directory outside the repository")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"icu-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    archive, package = build(work, args.cxx, args.fetch)
    example, data = reference(work, args.node)
    extra = [example]
    native = package / "native"
    dependencies = [native / name for name in DLLS]
    scripts = ["check_icu_extlib.py", "check_ml_extlibs.py"]
    if args.harfbuzz_report:
        companion, digest = paired(work, package, args.harfbuzz_report, args.fetch, args.harfbuzz_archive)
        dependencies.extend(companion)
        data["harfbuzzArchiveSha256"] = digest
        extra.append((package / "integration/layout.xl", ""))
        scripts.append("build_harfbuzz.py")

    def fixtures(case, source):
        if source.name == "layout.xl":
            for name in ("roboto.ttf", "arabic.ttf"):
                shutil.copy2(work / name, case)
        return []

    tests = verify(package, native / LIBRARY, work, prepare=fixtures, extra=extra, companions=dependencies)
    report = {
        "name": "icu", "platform": PLATFORM, "upstreamVersion": VERSION, "compiler": compiler,
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "tests": tests, "sources": sources, "installed": False, "reference": data,
        "native": tree(native), "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "builders": {name: sha(ROOT / "tools" / name) for name in scripts},
        "checks": ["check", "JIT", "AOT", "Intl segment boundaries, collation, date, number and locale casing",
                   "collation search: accents, canonical equivalents, Turkish case, overlap, limits and UTF-8 offsets",
                   "Python Unicode normalization and case folding", "UTF-8 offsets, visual runs, invalid options"],
    }
    if WINDOWS:
        report["upstreamSha256"] = DIGEST
    if args.harfbuzz_report:
        report["checks"].append("HarfBuzz visual run shaping and UTF-8 cluster positions")
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"icu-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, args.cxx, False)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical package rebuild in another directory")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
