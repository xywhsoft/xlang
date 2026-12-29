"""Build the LMDB package and exchange database directories with mdb_load and mdb_dump."""
import argparse
import json
from pathlib import Path
import platform
import re
import shutil
import tarfile
import tempfile

from check_ml_extlibs import (
    ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
    download, sha, tree, verify,
)

BINDING = ROOT / "lib/bindings/lmdb"
LIBRARY = "xlang_lmdb.dll" if WINDOWS else "libxlang_lmdb.so"
VERSION = "0.9.35"
DIGEST = "18b021fd589d30cc08860a9550a30ae51637117451385e9581616da751326632"
URL = "https://codeload.github.com/LMDB/lmdb/tar.gz/refs/tags/LMDB_" + VERSION
LOAD = "mdb_load.exe" if WINDOWS else "mdb_load"
DUMP = "mdb_dump.exe" if WINDOWS else "mdb_dump"


def build(work, cc, cxx, fetch, tools=True):
    archive = work.parent / "downloads" / f"lmdb-{VERSION}.tar.gz"
    download(archive, URL, DIGEST, fetch)
    with tarfile.open(archive) as tar:
        tar.extractall(work, filter="data")
    source = Path(f"lmdb-LMDB_{VERSION}/libraries/liblmdb")
    package = work / "extlibs/lmdb"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    for notice in ("LICENSE", "COPYRIGHT"):
        shutil.copy2(work / source / notice, package)

    flags = ["-O2", "-DNDEBUG", "-I", source]
    libs = ["-ladvapi32", "-lntdll"] if WINDOWS else ["-pthread"]
    if not WINDOWS:
        flags.extend(["-fPIC", "-pthread"])
    objects = ["mdb.o", "midl.o"]
    for obj in objects:
        command([cc, *flags, "-c", source / Path(obj).with_suffix(".c"), "-o", obj], work)
    if tools:
        for tool in (LOAD, DUMP):
            command([cc, *flags, source / Path(tool).with_suffix(".c"), *objects, *libs, "-o", tool], work)
    link = [*objects, *libs]
    if WINDOWS:
        exports = re.findall(r"\b(xl_lmdb_\w+)\(", (package / "include/xl_lmdb.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_lmdb_*; local: *; };\n", encoding="ascii")
        link.append("-Wl,--version-script=binding.map")
    command([cxx, "-std=c++17", *flags, "-Wall", "-Wextra", "-shared", "-s", "-I", package / "include",
             "-I", XL.parent / "include", BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "lmdb", "version": "2.2.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/lmdb.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def records():
    def key(n):
        return b"k" + n.to_bytes(2, "big")

    initial = {b"\x00k\xff": b"\x00v\xff", b"a\x00": b""}
    initial.update({key(i): key(1023 - i) for i in range(1024)})
    final = initial.copy()
    for i in range(0, 1024, 3):
        del final[key(i)]
    for i in range(1, 1024, 3):
        final[key(i)] = key(i)
    final["中文".encode()] = "值".encode()
    final[b"s" * 511] = b"z" * 32768
    return initial, final


def payload(rows):
    return "".join(f" {k.hex()}\n {v.hex()}\n" for k, v in sorted(rows.items()))


def compare(work, case, mode, expected):
    dump = command([work / DUMP, mode], case)
    header, split, data = dump.partition("HEADER=END\n")
    if not split or "format=bytevalue" not in header or data != payload(expected) + "DATA=END\n":
        raise ValueError(f"{mode} database differs from expected ordered records")
    output = case / f"{mode}.txt"
    output.write_bytes(data.encode("ascii"))
    return sha(output)


def dump_input(rows):
    return "VERSION=3\nformat=bytevalue\ntype=btree\nHEADER=END\n" + payload(rows) + "DATA=END\n"


def named_records():
    stock = {b"k" + i.to_bytes(2, "big"): i.to_bytes(2, "little") for i in range(257)}
    stock[b"a"] = b"old"
    initial = {"stock": stock, "sales": {b"a": b"before"}}
    update = {b"a": b"other process", b"added": b"\x00\xff"}
    changed = {**stock, **update, b"\x00k": b""}
    del changed[b"a"]
    final = {"stock": changed, "sales": {b"a": b"after", b"added": b"\xff\x00"}}
    return initial, update, final


def named_dump(work, case, mode, expected):
    hashes = {}
    for name, records in expected.items():
        text = command([work / DUMP, "-s", name, mode], case)
        header, split, data = text.partition("HEADER=END\n")
        if not split or f"database={name}" not in header or data != payload(records) + "DATA=END\n":
            raise ValueError(f"Unexpected named records in {mode}/{name}")
        output = case / f"{mode}-{name}.txt"
        output.write_bytes(data.encode("ascii"))
        hashes[name] = sha(output)
    return hashes


def prepare_snapshot(work, case):
    initial, update, _ = named_records()
    (case / "update.txt").write_bytes(dump_input(update).encode("ascii"))
    for mode in ("jit", "aot"):
        (case / mode).mkdir()
        for name, entries in initial.items():
            command([work / LOAD, "-s", name, mode], case, stdin=dump_input(entries))
        named_dump(work, case, mode, initial)
        for kind in ("before", "after", "compact", "readonly", "occupied", "unused"):
            (case / f"{mode}-{kind}").mkdir()
        (case / f"{mode}-occupied/keep").write_bytes(b"keep")


def check_backups(work, case, mode, before, after):
    results = {}
    occupied = case / f"{mode}-occupied"
    if list(occupied.iterdir()) != [occupied / "keep"] or (occupied / "keep").read_bytes() != b"keep":
        raise ValueError("Existing files changed during a refused copy")
    if any((case / f"{mode}-unused").iterdir()):
        raise ValueError("Closed environment created a backup")
    for kind in ("before", "after", "compact", "readonly"):
        label = f"{mode}-{kind}"
        folder = case / label
        if list(folder.iterdir()) != [folder / "data.mdb"]:
            raise ValueError(f"Unexpected backup files for {label}")
        expected = before if kind == "before" else after
        results[kind] = {"bytes": (folder / "data.mdb").stat().st_size,
                         "orderedHexDumpSha256": named_dump(work, case, label, expected)}
    if results["compact"]["bytes"] >= results["after"]["bytes"]:
        raise ValueError("Expected the compact copy to omit freed pages in this fixture")
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cc", default="gcc")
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
    work = Path(tempfile.mkdtemp(prefix=f"lmdb-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_lmdb_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work, args.cc, args.cxx, args.fetch)
    initial, final = records()
    exchanges = []
    snapshots = []

    def prepare(case, source):
        if source.name == "snapshot.xl":
            snapshots.append(case)
            prepare_snapshot(work, case)
            return lambda mode: [mode, str(work / LOAD)]
        if source.name == "exchange.xl":
            exchanges.append(case)
            text = dump_input(initial)
            for mode in ("jit", "aot"):
                (case / mode).mkdir()
                command([work / LOAD, mode], case, stdin=text)
                compare(work, case, mode, initial)
            return lambda mode: [mode]
        return []

    native = package / "native"
    tests = verify(package, native / LIBRARY, work, prepare=prepare)
    case, = exchanges
    outputs = {mode: compare(work, case, mode, final) for mode in ("jit", "aot")}
    snapshot, = snapshots
    before, update, after = named_records()
    named = {mode: named_dump(work, snapshot, mode, after) for mode in ("jit", "aot")}
    copies = {mode: check_backups(work, snapshot, mode, before, after) for mode in ("jit", "aot")}
    report = {
        "name": "lmdb", "platform": PLATFORM, "upstreamVersion": VERSION, "upstreamSha256": DIGEST,
        "compiler": compiler, "cc": command([args.cc, "--version"], work).splitlines()[0],
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "tests": tests, "sources": sources, "installed": False,
        "reference": {"inputRecords": len(initial), "outputRecords": len(final),
                      "backups": copies,
                      "named": {"orderedHexDumpSha256": named, "concurrentWrites": len(update),
                                "before": {k: len(v) for k, v in before.items()},
                                "after": {k: len(v) for k, v in after.items()}},
                      "orderedHexDumpSha256": outputs, "tools": {tool: sha(work / tool) for tool in (LOAD, DUMP)}},
        "native": tree(native), "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "builders": builders,
        "checks": ["check", "JIT", "AOT", "mdb_load and mdb_dump binary exchange",
                   "snapshot isolation, forward and reverse cursor, rollback, map full and retry, reopen",
                   "atomic named database setup, cursor switching, cross-database rollback and commit",
                   "separate mdb_load writer during a live two-database snapshot and mdb_dump -s comparison",
                   "full and compact backups during a live old snapshot, read-only source and duplicate target",
                   "legacy records including NULs and invalid lengths"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"lmdb-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, args.cc, args.cxx, False, tools=False)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical rebuild including upstream code in a fresh directory")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
