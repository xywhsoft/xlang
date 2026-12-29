"""Build the PPTX extension and inspect JIT and AOT output with XSD and python-pptx."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import platform
import posixpath
import shutil
import struct
import sys
import tempfile
import zipfile
import zlib

import lxml
import pptx
from lxml import etree
from pptx.enum.shapes import MSO_SHAPE
from pptx.enum.text import PP_ALIGN

from check_ml_extlibs import (PLATFORM, ROOT, XL, archive_package, compiler_identity, download,
                              sha, tree, verify)


BINDING = ROOT / "lib/bindings/pptx"
SCHEMA = "ECMA-376-4_5th_edition_december_2016.zip"
DIGEST = "bd25da1109f73762356596918bf5ff8b74a1331642dba5f1c1d1dfc6bed34ecd"


def schemas(work, fetch):
    url = "https://ecma-international.org/wp-content/uploads/" + SCHEMA
    path = work.parent / "downloads" / SCHEMA
    download(path, url, DIGEST, fetch)
    target = work / "schemas"
    target.mkdir(exist_ok=True)
    with zipfile.ZipFile(path) as z:
        raw = z.read("OfficeOpenXML-XMLSchema-Transitional.zip")
    with zipfile.ZipFile(io.BytesIO(raw)) as z:
        for entry in z.namelist():
            if entry.endswith(".xsd"):
                (target / Path(entry).name).write_bytes(z.read(entry))
    return {name: etree.XMLSchema(etree.parse(str(target / f"{name}.xsd"))) for name in ("pml", "dml-main")}


def sample_png():
    def chunk(kind, data):
        size = struct.pack(">I", len(data))
        return size + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", 3, 2, 8, 2, 0, 0, 0)
    pixels = b"\0\x12\x53\x42\x22\x65\x51\x41\x76\x62" * 2
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(pixels))
            + chunk(b"IEND", b""))


def check_parts(path, validators):
    relns = "{http://schemas.openxmlformats.org/officeDocument/2006/relationships}"
    with zipfile.ZipFile(path) as archive:
        names = set(archive.namelist())
        if archive.testzip() or len(archive.namelist()) != len(names):
            raise ValueError("Bad ZIP or duplicate part names")
        xml = {n: etree.fromstring(archive.read(n)) for n in names if n.endswith((".xml", ".rels"))}
        types = xml["[Content_Types].xml"]
        overrides = {el.get("PartName")[1:] for el in types if "PartName" in el.attrib}
        if overrides != {n for n in names if n.startswith("ppt/") and n.endswith(".xml")}:
            raise ValueError("Invalid content type overrides")
        rels = {}
        for name, part in xml.items():
            if not name.endswith(".rels"):
                continue
            parent, leaf = posixpath.split(name)
            folder = posixpath.dirname(parent)
            owner = posixpath.join(folder, leaf[:-5])
            targets = rels[owner] = {}
            for link in part:
                rid = link.get("Id")
                target = posixpath.normpath(posixpath.join(folder, link.get("Target")))
                if target not in names or rid in targets or link.get("TargetMode") == "External":
                    raise ValueError(f"Invalid relationship in {name}: {target}")
                targets[rid] = target
        reached = {""}
        pending = [""]
        while pending:
            for target in rels.get(pending.pop(), {}).values():
                if target not in reached:
                    pending.append(target)
                    reached.add(target)
        if reached - {""} != {n for n in names if n.startswith("ppt/") and not n.endswith(".rels")}:
            raise ValueError("Orphaned parts")
        for name in sorted(overrides):
            part = xml[name]
            validators["dml-main" if name.startswith("ppt/theme/") else "pml"].assertValid(part)
            for element in part.iter():
                for attr, value in element.items():
                    if attr.startswith(relns) and value not in rels.get(name, {}):
                        raise ValueError(f"Missing {value} in {name}")
        return len(overrides)


def inspect(path, validators, example):
    count = check_parts(path, validators)
    deck = pptx.Presentation(path)
    if len(deck.slides) != (1 if example else 3) or len(deck.slide_masters) != 1 or len(deck.slide_layouts) != 1:
        raise ValueError("Unexpected slide, master or layout count")
    if (deck.slide_width, deck.slide_height) != ((960 if example else 720) * 12700, 540 * 12700):
        raise ValueError("Unexpected page dimensions")
    for slide in deck.slides:
        ids = [s.shape_id for s in slide.shapes]
        if len(ids) != len(set(ids)):
            raise ValueError("Duplicate shape ID")
        for s in slide.shapes:
            if (min(s.left, s.top) < 0 or s.left + s.width > deck.slide_width
                    or s.top + s.height > deck.slide_height):
                raise ValueError("Shape outside page")
    shapes = deck.slides[0].shapes
    if example:
        if [s.text for s in shapes] != ["秋茶采收记录", "北坡茶园", "十月共采收 120 公斤鲜叶"]:
            raise ValueError("Unexpected example text")
    else:
        title, circle, label = shapes
        if title.text != "北坡 & 南坡\n茶园 <秋季> \"记录\"" or label.text != "120 kg":
            raise ValueError("Line breaks or XML escaping lost")
        para = title.text_frame.paragraphs[0]
        font = para.runs[0].font
        if not font.bold or font.size.pt != 30 or str(font.color.rgb) != "205147" or para.alignment != PP_ALIGN.CENTER:
            raise ValueError("Unexpected text style")
        if circle.auto_shape_type != MSO_SHAPE.OVAL or str(circle.fill.fore_color.rgb) != "18695C":
            raise ValueError("Unexpected geometry or fill")
        for i, expected in [(1, 2), (2, 1)]:
            pictures = list(deck.slides[i].shapes)[1:]
            if len(pictures) != expected or any(pic.image.blob != sample_png() for pic in pictures):
                raise ValueError("Unexpected embedded PNG")
        if deck.slides[2].shapes[0].text != "记录完毕":
            raise ValueError("Slide order changed")
    return {"sha256": sha(path), "slides": len(deck.slides), "validatedXmlParts": count}


def inspect_tables(path, validators):
    count = check_parts(path, validators)
    deck = pptx.Presentation(path)
    slide, = deck.slides
    title, ledger, totals = slide.shapes
    if title.text != "秋茶分拣记录" or not ledger.has_table or not totals.has_table:
        raise ValueError("Expected two editable table objects after the title")
    if len({s.shape_id for s in slide.shapes}) != 3:
        raise ValueError("Duplicate shape ID")
    body, summary = ledger.table, totals.table
    if not body.first_row or summary.first_row:
        raise ValueError("Header setting lost")
    expected = [["产地", "批次", "鲜叶（公斤）"], ["北坡 & 南坡", "秋茶 <一号>", "120"], ["溪畔", "二号\n已复核", "85"]]
    for shape, bounds, rows in [(ledger, (54, 132, 852, 215), expected),
                                (totals, (54, 367, 851, 62), [["合计", "", "205"]])]:
        if (shape.left, shape.top, shape.width, shape.height) != tuple(p * 12700 for p in bounds):
            raise ValueError("Unexpected table dimensions")
        table = shape.table
        if [[cell.text for cell in r.cells] for r in table.rows] != rows:
            raise ValueError("Incorrect table contents")
        if sum(c.width for c in table.columns) != shape.width or sum(r.height for r in table.rows) != shape.height:
            raise ValueError("Table grid and bounds differ")
    if [c.width for c in body.columns] != [n * 12700 for n in (320, 282, 250)]:
        raise ValueError("Lost explicit column widths")
    widths = [c.width for c in summary.columns]
    if max(widths) - min(widths) > 1:
        raise ValueError("Unexpected automatic widths")
    header = body.cell(0, 1)
    para = header.text_frame.paragraphs[0]
    font = para.runs[0].font
    if (str(header.fill.fore_color.rgb) != "205147" or not font.bold or font.size.pt != 19
            or str(font.color.rgb) != "FFFFFF" or para.alignment != PP_ALIGN.CENTER
            or body.cell(1, 2).text_frame.paragraphs[0].alignment != PP_ALIGN.RIGHT
            or str(body.cell(2, 0).fill.fore_color.rgb) != "EFF5F3"):
        raise ValueError("Missing table styles")
    # Edit a native cell and save again with an independent writer.
    body.cell(2, 2).text = "87"
    stream = io.BytesIO()
    deck.save(stream)
    stream.seek(0)
    modified = pptx.Presentation(stream)
    if modified.slides[0].shapes[1].table.cell(2, 2).text != "87":
        raise ValueError("Table was not editable")
    return {"sha256": sha(path), "slides": 1, "validatedXmlParts": count, "editableTables": 2, "cells": 12}


def runtime_identity():
    results = {}
    for name in ("zip", "_libzip", "_zlib"):
        folder = XL.parent / "extlibs" / name
        spec = json.loads((folder / "xlang.package.json").read_text(encoding="utf-8-sig"))
        encoded = json.dumps(tree(folder), sort_keys=True).encode()
        results[name] = {"version": spec["version"], "treeSha256": hashlib.sha256(encoded).hexdigest()}
    return results


def build(work):
    package = work / "extlibs/pptx"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def exercise(work, package, validators):
    outputs = {}

    def prepare(case, source):
        if source.name not in ("harvest.xl", "roundtrip.xl", "table.xl"):
            return []
        example = source.name != "roundtrip.xl"
        if not example:
            (case / "sample.png").write_bytes(sample_png())

        def arguments(mode):
            target = case / f"{mode}.pptx"
            outputs[source.name + "/" + mode] = (target, example)
            return [str(target)] + ([] if example else ["sample.png"])
        return arguments

    tests = verify(package, None, work, prepare=prepare)
    if len(outputs) != 6:
        raise ValueError("Missing JIT or AOT outputs")
    return tests, {key: inspect_tables(p, validators) if key.startswith("table.xl/") else inspect(p, validators, ex)
                   for key, (p, ex) in outputs.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"pptx-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_pptx_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    runtime = runtime_identity()
    validators = schemas(work, args.fetch)
    tests, outputs = exercise(work, package, validators)
    if runtime_identity() != runtime:
        raise RuntimeError("Runtime dependency changed during verification")
    report = {
        "name": "pptx", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": {"python-pptx": pptx.__version__, "lxml": lxml.__version__, "outputs": outputs,
                      "schema": SCHEMA, "sha256": DIGEST},
        "builders": builders, "runtime": runtime,
        "checks": ["check", "JIT", "AOT", "ZIP integrity, part reachability, XML schema and relationship references",
                   "independent readback of Unicode paragraphs, colors, font, geometry, positions and image bytes",
                   "editable DrawingML tables, header and cell styles, exact grid dimensions and independent editing",
                   "invalid content and bounds, default overwrite prevention and explicit replacement"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"pptx-{PLATFORM}-repeat-", dir=base))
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
