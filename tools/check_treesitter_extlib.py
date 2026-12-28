"""Build the Tree-sitter package and compare incremental parsing with fresh upstream trees."""
import argparse
import json
from pathlib import Path
import platform
import re
import shutil
import sys
import tarfile
import tempfile

from check_ml_extlibs import (EXPECTED, ROOT, PLATFORM, WINDOWS, archive_package, command, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/treesitter"
LIBRARY = "xlang_treesitter.dll" if WINDOWS else "libxlang_treesitter.so"
ORACLE = "reference.exe" if WINDOWS else "reference"
SOURCES = {
    "tree-sitter": ("0.25.10", "ad5040537537012b16ef6e1210a572b927c7cdc2b99d1ee88d44a7dcdc3ff44c"),
    "tree-sitter-c": ("0.24.1", "25dd4bb3dec770769a407e0fc803f424ce02c494a56ce95fedc525316dcf9b48"),
    "tree-sitter-json": ("0.24.8", "acf6e8362457e819ed8b613f2ad9a0e1b621a77556c296f3abea58f7880a9213"),
}
CORE = Path("tree-sitter-" + SOURCES["tree-sitter"][0]) / "lib"


def compile_sources(work, cc, flags):
    sources = {"runtime": CORE / "src/lib.c"}
    for grammar in ("c", "json"):
        name = "tree-sitter-" + grammar
        sources[grammar] = Path(name + "-" + SOURCES[name][0]) / "src/parser.c"
    objects = []
    for name, source in sources.items():
        obj = name + ".o"
        command([cc, "-std=gnu11", *flags, "-I", source.parent, "-I", CORE / "include",
                 "-c", source, "-o", obj], work)
        objects.append(obj)
    return objects


def link_package(work, cxx, flags, objects):
    package = work / "extlibs/treesitter"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    for name, (version, _) in SOURCES.items():
        shutil.copy2(work / f"{name}-{version}/LICENSE", package / f"LICENSE-{name}")
    shutil.copy2(work / CORE / "src/unicode/LICENSE", package / "LICENSE-unicode")
    link = list(objects)
    if WINDOWS:
        exports = re.findall(r"\b(xl_ts_\w+)\(", (package / "include/xl_treesitter.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_ts_*; local: *; };\n", encoding="ascii")
        link.append("-Wl,--version-script=binding.map")
    command([cxx, "-std=c++17", *flags, "-Wall", "-Wextra", "-shared", "-s", "-I", package / "include",
             "-I", CORE / "include", BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "treesitter", "version": "2.1.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/tree.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": SOURCES["tree-sitter"][0],
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def build(work, args, reference=False):
    for name, (version, digest) in SOURCES.items():
        path = work.parent / "downloads" / f"{name}-{version}.tar.gz"
        url = f"https://codeload.github.com/tree-sitter/{name}/tar.gz/refs/tags/v{version}"
        download(path, url, digest, args.fetch)
        with tarfile.open(path) as tar:
            tar.extractall(work, filter="data")
    flags = ["-O2", "-DNDEBUG"]
    if not WINDOWS:
        flags.append("-fPIC")
    objects = compile_sources(work, args.cc, flags)
    if reference:
        command([args.cc, *flags, "-I", CORE / "include", BINDING / "native/reference.c",
                 *objects, "-o", ORACLE], work)
    return link_package(work, args.cxx, flags, objects)


def revisions(grammar):
    if grammar == "json":
        text = '{"点":[1,2],"id":42}'
        edits = [("1,2", "1,\n  2.125,3"), ("42", '{"中文": -42}'), ("-42", "null"),
                 ("null", "3e+6"), ("2.125", ""), (",\n  ,", ",\n  20,"), ("点", "点位")]
        edits += [("20,", f"20,{i},") for i in range(30, 40)]
        edits += [("1,\n", ""), ("]", ""), (',"id"', '],"id"')]
    else:
        text = "int add(int a, int b) { return a + b; }\n"
        edits = [("add", "sum"), ("int a", "int input"), ("a + b", "input + b"),
                 ("return", "/* 茶叶 */\r\n  return"), (";", ""), (" }", "; }"),
                 ("sum", "combine"), ("b;", "b * 2;")]
        edits += [("int combine", f"int value_{i} = {i};\nint combine") for i in range(12)]
    yield text, None
    for old, new in edits:
        offset = text.index(old)
        start = len(text[:offset].encode())
        text = text[:offset] + new + text[offset + len(old):]
        yield text, (start, start + len(old.encode()), new)


def fixtures(case, oracle):
    counts = {}
    for grammar in ("json", "c"):
        count = 0
        for index, (text, edit) in enumerate(revisions(grammar)):
            prefix = case / f"{grammar}{index}"
            source = prefix.with_suffix(".src")
            source.write_bytes(text.encode())
            if edit:
                start, stop, patch = edit
                prefix.with_suffix(".patch").write_bytes(patch.encode())
                prefix.with_suffix(".range").write_text(f"{start},{stop}", encoding="ascii")
            expected = command([oracle, grammar, source], case)
            prefix.with_suffix(".ref").write_bytes(expected.encode())
            count += 1
        (case / f"{grammar}.count").write_text(str(count), encoding="ascii")
        counts[grammar] = count
    return counts


def predicate_fixture(work):
    # Compute UTF-8 spans from the exact JSON fragments before passing them to the parser.
    source = work / "filtered.xl"
    source.write_text(r'''import treesitter

func main(...) as int
    auto t = treesitter.Tree("json", file.readText("records.json"))
    try
        assert not t.hasError()
        string pattern = "((pair key: (string (string_content) @k) value: (number) @v) (#any-of? @k \"id\" \"茶\" \"杯数\") (#not-eq? @v \"3\"))"
        for hit in t.query(pattern)
            println(hit.capture + " " + hit.text + " " + string(hit.span.startByte) + " " + string(hit.span.endByte))
        end
    finally
        t.close()
    end
    return 0
end
''', encoding="utf-8", newline="\n")
    data = bytearray(b"[")
    expected = []
    count = 257
    for i in range(count):
        key = ("id", "茶", "ID", "杯数", "sku", "编号")[i % 6]
        value = (i * 17) % 101 - 50
        record = json.dumps({key: value}, ensure_ascii=False, separators=(",", ":")).encode()
        if i:
            data.extend(b",\r\n")
        key_start = len(data) + 2
        key_end = key_start + len(key.encode())
        data.extend(record)
        if key in {"id", "茶", "杯数"} and value != 3:
            expected.extend([f"k {key} {key_start} {key_end}\n",
                             f"v {value} {key_end + 2} {len(data) - 1}\n"])
    data.extend(b"]")
    path = work / "records.json"
    path.write_bytes(data)
    return (source, "".join(expected)), {"records": count, "capturesPerMode": len(expected),
                                         "jsonSha256": sha(path)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"treesitter-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_treesitter_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work, args, reference=True)
    counts = {}

    EXPECTED["treesitter"]["examples/filter.xl"] = "key 茶\nvalue 8\nkey id\nvalue 27\n"
    filtered, reference = predicate_fixture(work)

    def prepare(case, source):
        if source.name == "replay.xl":
            counts.update(fixtures(case, work / ORACLE))
        elif source == filtered[0]:
            shutil.copy2(work / "records.json", case)
        return []

    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare, extra=[filtered])
    if counts != {"json": 21, "c": 21}:
        raise RuntimeError(f"Missing reference versions: {counts}")
    report = {
        "name": "treesitter", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {k: {"version": v, "sha256": h} for k, (v, h) in SOURCES.items()},
        "cc": command([args.cc, "--version"], work).splitlines()[0],
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "native": tree(package / "native"), "builders": builders,
        "reference": {"versionsPerMode": counts, "oracleSha256": sha(work / ORACLE),
                      "filteredJson": reference},
        "checks": ["check", "JIT", "AOT", "incremental parses vs independent full parses and tree cursor traversal",
                   "JSON and C captures, byte ranges and points, missing nodes, error recovery and snapshot lifetime",
                   "six text predicates, repeated captures, mixed patterns and independent JSON spans",
                   "UTF-8 boundaries, invalid queries, unsupported predicates and capture limits"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"treesitter-{PLATFORM}-repeat-", dir=base))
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
