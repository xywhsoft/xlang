"""Build FlatBuffers and independently exchange tables with the upstream Python API."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import platform
import re
import shutil
import struct
import sys
import tarfile
import tempfile

from check_ml_extlibs import (
    ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
    download, sha, tree, verify,
)

BINDING = ROOT / "lib/bindings/flatbuffers"
LIBRARY = "xlang_flatbuffers.dll" if WINDOWS else "libxlang_flatbuffers.so"
VERSION = "25.12.19"
DIGEST = "f81c3162b1046fe8b84b9a0dbdd383e24fdbcf88583b9cb6028f90d04d90696a"
URL = "https://codeload.github.com/google/flatbuffers/tar.gz/refs/tags/v" + VERSION
SOURCES = ("file_manager", "file_name_manager", "idl_parser", "idl_gen_text", "reflection", "util")
ORDER = {
    "items": [{"name": "红茶", "id": 4294967297}, {"name": "水\0果", "id": 9}],
    "samples": [-19, 0, 2000000000], "location": {"x": 0.5, "y": -3.25},
    "kind": "Priority", "tags": ["北", "南"],
}


def build(work, cxx, fetch):
    archive = work.parent / "downloads" / f"flatbuffers-{VERSION}.tar.gz"
    download(archive, URL, DIGEST, fetch)
    with tarfile.open(archive) as tar:
        tar.extractall(work, filter="data")
    source = Path(f"flatbuffers-{VERSION}")
    package = work / "extlibs/flatbuffers"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    shutil.copy2(work / source / "LICENSE", package)

    flags = ["-std=c++17", "-DNDEBUG", "-O2", "-I", source / "include", "-I", source / "src"]
    if not WINDOWS:
        flags.extend(["-fPIC", "-pthread"])

    def compile_unit(name):
        command([cxx, *flags, "-c", source / "src" / (name + ".cpp"), "-o", name + ".o"], work, timeout=1200)
        return name + ".o"

    with ThreadPoolExecutor(max_workers=3) as pool:
        link = list(pool.map(compile_unit, SOURCES))
    if WINDOWS:
        exports = re.findall(r"\b(xl_fb_\w+)\(", (package / "include/xl_flatbuffers.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_fb_*; local: *; };\n", encoding="ascii")
        link.append("-Wl,--version-script=binding.map")
    command([cxx, *flags, "-Wall", "-Wextra", "-shared", "-s", "-I", package / "include",
             "-I", XL.parent / "include", BINDING / "native/binding.cc", *link, "-o", lib.relative_to(work)], work, timeout=1200)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "flatbuffers", "version": "2.2.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/flatbuffers.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def vector(builder, values, append):
    builder.StartVector(4, len(values), 4)
    for value in reversed(values):
        append(value)
    return builder.EndVector()


def reference(fb, prefixed):
    b = fb.Builder(128)
    items = []
    for item in ORDER["items"]:
        name = b.CreateString(item["name"])
        b.StartObject(2)
        b.PrependUOffsetTRelativeSlot(0, name, 0)
        b.PrependUint64Slot(1, item["id"], 0)
        items.append(b.EndObject())
    entries = vector(b, items, b.PrependUOffsetTRelative)
    samples = vector(b, ORDER["samples"], b.PrependInt32)
    tags = vector(b, [b.CreateString(t) for t in ORDER["tags"]], b.PrependUOffsetTRelative)
    b.StartObject(5)
    b.PrependUOffsetTRelativeSlot(0, entries, 0)
    b.PrependUOffsetTRelativeSlot(1, samples, 0)
    b.Prep(4, 8)
    b.PrependFloat32(ORDER["location"]["y"])
    b.PrependFloat32(ORDER["location"]["x"])
    b.PrependStructSlot(2, b.Offset(), 0)
    b.PrependUint8Slot(3, 1, 0)
    b.PrependUOffsetTRelativeSlot(4, tags, 0)
    root = b.EndObject()
    (b.FinishSizePrefixed if prefixed else b.Finish)(root, b"ORDR")
    return b.Output()


def table(fb, data, prefixed=False, identifier=b"ORDR"):
    pos = 4 if prefixed else 0
    if prefixed and struct.unpack_from("<I", data)[0] != len(data) - 4:
        raise ValueError("Invalid size prefix")
    if data[pos + 4:pos + 8] != identifier:
        raise ValueError("Invalid identifier")
    return fb.table.Table(data, pos + struct.unpack_from("<I", data, pos)[0])


EVENT = {
    "item_type": "Note", "item": {"text": "北\0站"},
    "events_type": ["Reading", "Note", "Label", "Location"],
    "events": [{"value": -7}, {"text": "西"}, "分组", {"x": 3, "y": -5}],
}


def union_reference(fb, prefixed):
    b = fb.Builder(128)

    def note(text):
        name = b.CreateString(text)
        b.StartObject(1)
        b.PrependUOffsetTRelativeSlot(0, name, 0)
        return b.EndObject()

    main = note(EVENT["item"]["text"])
    b.StartObject(1)
    b.PrependInt32Slot(0, -7, 0)
    reading = b.EndObject()
    second = note("西")
    label = b.CreateString("分组")
    b.Prep(4, 8)
    b.PrependInt32(-5)
    b.PrependInt32(3)
    location = b.Offset()
    events = vector(b, [reading, second, label, location], b.PrependUOffsetTRelative)
    tags = b.CreateByteVector(bytes([2, 1, 4, 3]))
    b.StartObject(4)
    b.PrependUint8Slot(0, 1, 0)
    b.PrependUOffsetTRelativeSlot(1, main, 0)
    b.PrependUOffsetTRelativeSlot(2, tags, 0)
    b.PrependUOffsetTRelativeSlot(3, events, 0)
    root = b.EndObject()
    (b.FinishSizePrefixed if prefixed else b.Finish)(root, b"EVNT")
    return b.Output()


def union_members(fb, data, prefixed):
    root = table(fb, data, prefixed, b"EVNT")
    tag = root.GetSlot(4, 0, fb.number_types.Uint8Flags)
    tags = root.Vector(root.Offset(8))
    first = root.Vector(root.Offset(10))
    if (tag != 1 or root.VectorLen(root.Offset(8)) != 4 or root.VectorLen(root.Offset(10)) != 4
            or list(data[tags:tags + 4]) != [2, 1, 4, 3]):
        raise ValueError("Unexpected union types")
    main = fb.table.Table(data, root.Indirect(root.Pos + root.Offset(6)))
    reading = fb.table.Table(data, root.Indirect(first))
    second = fb.table.Table(data, root.Indirect(first + 4))
    if (main.String(main.Pos + main.Offset(4)).decode() != EVENT["item"]["text"]
            or reading.GetSlot(4, 0, fb.number_types.Int32Flags) != -7
            or second.String(second.Pos + second.Offset(4)).decode() != "西"
            or root.String(first + 8).decode() != "分组"
            or struct.unpack_from("<ii", data, root.Indirect(first + 12)) != (3, -5)):
        raise ValueError("Incorrect union member")
    return root, tags, first, main


def prepare_unions(fb, case):
    for prefixed, suffix in [(False, ".bin"), (True, ".size.bin")]:
        data = union_reference(fb, prefixed)
        root, tags, first, main = union_members(fb, data, prefixed)
        (case / ("union" + suffix)).write_bytes(data)
        vtable = root.Pos - struct.unpack_from("<i", data, root.Pos)[0]
        child_vtable = main.Pos - struct.unpack_from("<i", data, main.Pos)[0]
        mutations = {
            "tag": (root.Pos + root.Offset(4), b"\xff"),
            "absent": (vtable + 6, b"\0\0"),
            "orphan": (vtable + 4, b"\0\0"),
            "none": (root.Pos + root.Offset(4), b"\0"),
            "child": (root.Pos + root.Offset(6), b"\0" * 4),
            "required": (child_vtable + 4, b"\0\0"),
            "typeVector": (vtable + 8, b"\0\0"),
            "valueVector": (vtable + 10, b"\0\0"),
            "length": (tags - 4, struct.pack("<I", 3)),
            "member": (tags + 1, b"\xff"),
            "offset": (first, b"\0" * 4),
            "label": (root.Indirect(first + 8), b"\xff" * 4),
            "struct": (first + 12, struct.pack("<I", len(data) - (first + 12) - 4)),
        }
        for name, (pos, replacement) in mutations.items():
            invalid = bytearray(data)
            invalid[pos:pos + len(replacement)] = replacement
            (case / (name + suffix)).write_bytes(invalid)


def compare_unions(fb, case):
    digests = {}
    for prefixed, suffix in [(False, ".bin"), (True, ".size.bin")]:
        for mode in ("jit", "aot"):
            output = case / (mode + suffix)
            union_members(fb, output.read_bytes(), prefixed)
            decoded = case / (mode + suffix + ".json")
            if json.loads(decoded.read_text(encoding="utf-8")) != EVENT:
                raise ValueError(f"Unexpected JSON reply in {decoded.name}")
            for path in (output, decoded):
                digests[path.name] = sha(path)
    return digests


def inspect(fb, data, prefixed):
    t = table(fb, data, prefixed)
    items = []
    for i in range(t.VectorLen(t.Offset(4))):
        child = fb.table.Table(data, t.Indirect(t.Vector(t.Offset(4)) + i * 4))
        items.append({"name": child.String(child.Pos + child.Offset(4)).decode(),
                      "id": child.GetSlot(6, 0, fb.number_types.Uint64Flags)})
    samples = [t.Get(fb.number_types.Int32Flags, t.Vector(t.Offset(6)) + i * 4)
               for i in range(t.VectorLen(t.Offset(6)))]
    x, y = struct.unpack_from("<ff", data, t.Pos + t.Offset(8))
    kind = t.GetSlot(10, 0, fb.number_types.Uint8Flags)
    tags = [t.String(t.Vector(t.Offset(12)) + i * 4).decode() for i in range(t.VectorLen(t.Offset(12)))]
    result = {"items": items, "samples": samples, "location": {"x": x, "y": y},
              "kind": "Priority" if kind == 1 else "Normal", "tags": tags}
    if result != ORDER:
        raise ValueError(f"Decoded table differs: {result}")


def prepare_tables(fb, case):
    for prefix, suffix in [(False, ".bin"), (True, ".size.bin")]:
        data = reference(fb, prefix)
        inspect(fb, data, prefix)
        (case / ("python" + suffix)).write_bytes(data)
        root = table(fb, data, prefix)
        vtable = root.Pos - struct.unpack_from("<i", data, root.Pos)[0]
        child = fb.table.Table(data, root.Indirect(root.Vector(root.Offset(4))))
        first = child.Indirect(child.Pos + child.Offset(4))
        start = 4 if prefix else 0
        mutations = {
            "root": (start, b"\xff" * 4),
            "size": (0, b"\0" * 4) if prefix else (vtable + 2, b"\xff\xff"),
            "id": (start + 4, b"NONE"),
            "string": (first + 4 + len(ORDER["items"][0]["name"].encode()), b"\x01"),
            "required": (vtable + 4, b"\0\0"),
            "vector": (root.Vector(root.Offset(6)) - 4, b"\xff" * 4),
            "table": (root.Pos, b"\xff" * 4),
            "child": (root.Vector(root.Offset(4)), b"\0" * 4),
        }
        for name, (pos, replacement) in mutations.items():
            changed = bytearray(data)
            changed[pos:pos + len(replacement)] = replacement
            (case / (name + suffix)).write_bytes(changed)


def compare(fb, case):
    outputs = {}
    for name in ("jit", "aot"):
        stream = case / (name + ".stream.bin")
        if json.loads((case / (name + ".stream.json")).read_text(encoding="utf-8")) != ORDER:
            raise ValueError(f"Stream JSON differs for {name}")
        inspect(fb, stream.read_bytes(), True)
        outputs[stream.name] = sha(stream)
        for suffix in (".bin", ".size.bin"):
            path = case / (name + suffix)
            if json.loads((case / (path.name + ".json")).read_text(encoding="utf-8")) != ORDER:
                raise ValueError(f"JSON output differs for {path}")
            inspect(fb, path.read_bytes(), suffix == ".size.bin")
            compiled = (case / (path.name + ".bfbs")).read_bytes()
            schema = table(fb, compiled, identifier=b"BFBS")
            root = fb.table.Table(compiled, schema.Indirect(schema.Pos + schema.Offset(12)))
            if (schema.String(schema.Pos + schema.Offset(8)) != b"ORDR" or
                    root.String(root.Pos + root.Offset(4)) != b"Verify.Order"):
                raise ValueError("Unexpected binary schema")
            outputs[path.name] = sha(path)
    return outputs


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
    work = Path(tempfile.mkdtemp(prefix=f"flatbuffers-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    archive, package = build(work, args.cxx, args.fetch)
    reference_dir = work / f"flatbuffers-{VERSION}" / "python"
    sys.path.insert(0, str(reference_dir))
    import flatbuffers as fb
    if not Path(fb.__file__).is_relative_to(reference_dir):
        raise ValueError("Unexpected Python FlatBuffers package")
    exchanges = []
    unions = []

    def prepare(case, source):
        if source.name == "errors.xl":
            (case / "forbidden.fbs").write_text("table External { i:int; }", encoding="ascii")
        if source.name == "unions.xl":
            unions.append(case)
            prepare_unions(fb, case)
            return lambda mode: [mode]
        if source.name == "exchange.xl":
            exchanges.append(case)
            prepare_tables(fb, case)
            return lambda mode: [mode]
        return []

    native = package / "native"
    tests = verify(package, native / LIBRARY, work, prepare=prepare)
    case, = exchanges
    union_case, = unions
    report = {
        "name": "flatbuffers", "platform": PLATFORM, "upstreamVersion": VERSION, "upstreamSha256": DIGEST,
        "compiler": compiler, "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "tests": tests, "sources": sources, "installed": False,
        "reference": {"pythonInputs": {p.name: sha(p) for p in sorted(case.glob("python*.bin"))},
                      "verifiedOutputs": compare(fb, case), "unions": compare_unions(fb, union_case)},
        "native": tree(native), "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "builders": {name: sha(ROOT / "tools" / name)
                     for name in ("check_flatbuffers_extlib.py", "check_ml_extlibs.py")},
        "checks": ["check", "JIT", "AOT", "Python Builder and Table interoperability in both directions",
                   "BFBS identifier and root type", "schema evolution, defaults, JSON controls and retries",
                   "incremental little-endian records from Python and xlang, limits and truncated EOF",
                   "scalar and vector unions of tables, structs and strings, thirteen invalid fixtures per layout",
                   "eight malformed messages for each of standard and size-prefixed layouts"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"flatbuffers-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, args.cxx, False)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical rebuild including upstream code in a fresh directory")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
