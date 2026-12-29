"""Create and verify an isolated Windows preview from the locally audited core package archives."""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import stat
import tempfile
import zipfile
from xml.etree import ElementTree as ET

from check_core_progress import inventory, reports, require, retained_zip, verify
from check_ml_extlibs import ROOT, WINDOWS, XL, command, compiler_identity, sha, tree


WORKFLOW = ROOT / "tools/fixtures/core_workflow.xl"
MEASUREMENTS = ROOT / "tools/fixtures/core_measurements.xl"
ARTICLES = ROOT / "tools/fixtures/core_articles.xl"
AUDIO = ROOT / "tools/fixtures/core_audio.xl"
QUEUES = ROOT / "tools/fixtures/core_queues.xl"
DIAGNOSTICS = ROOT / "tools/fixtures/core_diagnostics.xl"
READING_PACK = ROOT / "tools/fixtures/core_reading_pack.xl"
OBSERVABILITY = ROOT / "tools/fixtures/core_observability.xl"
CALIBRATION = ROOT / "tools/fixtures/core_calibration.xl"
MANIFEST = "xlang.package.json"


def unpack(archive, digest, name, destination):
    """Extract only this package into a new directory and preserve all its metadata."""
    seen = set()
    with archive.open("rb") as stream:
        checksum = hashlib.sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            checksum.update(block)
        require(checksum.hexdigest() == digest, f"{name}: changed archive")
        stream.seek(0)
        with zipfile.ZipFile(stream) as z:
            for entry in z.infolist():
                path = PurePosixPath(entry.filename)
                require(path.parts[:2] == ("extlibs", name) and len(path.parts) > 2 and
                        path.as_posix() == entry.filename and "\\" not in entry.filename and
                        not stat.S_ISLNK(entry.external_attr >> 16) and
                        not any(part in (".", "..") or ":" in part or part.endswith((".", " "))
                                for part in path.parts), f"{name}: invalid archive entry {entry.filename}")
                target = destination.joinpath(*path.parts)
                key = entry.filename.casefold()
                require(key not in seen and target.resolve().is_relative_to(destination),
                        f"{name}: invalid destination {target}")
                seen.add(key)
                target.parent.mkdir(parents=True, exist_ok=True)
                with z.open(entry) as source, target.open("xb") as output:
                    shutil.copyfileobj(source, output)
    return destination / "extlibs" / name


def snapshot(folder):
    hashes = json.dumps(tree(folder), sort_keys=True).encode()
    return hashlib.sha256(hashes).hexdigest()


def stage(work, store=None):
    counts, entries, pending = verify(archives=store is None, store=store)
    require(not pending, f"Missing package evidence: {pending}")
    text = (ROOT / "docs/extlib-core-progress.md").read_text(encoding="utf-8-sig")
    names, _ = inventory(text)
    index = reports(ROOT, text)
    packages, manifests, hashes = {}, {}, {}
    for name in names:
        sources = tree(ROOT / "lib/bindings" / name)
        matches = [(link, data) for link, _, data in index[name] if data["sources"] == sources]
        require(len(matches) == 1, f"{name}: expected one source-matched record")
        link, data = matches[0]
        archive = Path(data["archive"]) if store is None else retained_zip(store, data)
        folder = unpack(archive, data["archiveSha256"], name, work)
        spec = json.loads((folder / MANIFEST).read_text(encoding="utf-8-sig"))
        require(spec["name"] == name, f"Unexpected package {spec['name']}")
        manifests[name] = spec
        hashes[name] = snapshot(folder)
        packages[name] = {"version": spec["version"], "archiveSha256": data["archiveSha256"],
                          "provenance": link}
    require(counts[0] == len(packages), "Candidate set changed while staging")
    return packages, manifests, hashes, entries


def resolve_dependencies(extlibs, manifests, runtime):
    """Resolve only declared dependencies outside this set from the existing SDK."""
    dependencies = {}
    pending = list(manifests.values())
    while pending:
        spec = pending.pop()
        for dep in spec.get("dependencies", []):
            name = dep["name"]
            if name in manifests:
                found = manifests[name]
            else:
                folder = (runtime / name).resolve()
                require(folder.parent == runtime and not (extlibs / name).exists(),
                        f"Unexpected runtime dependency path {folder}")
                if name not in dependencies:
                    found = json.loads((folder / MANIFEST).read_text(encoding="utf-8-sig"))
                    require(found["name"] == name, f"Wrong runtime dependency {name}")
                    dependencies[name] = {"version": found["version"], "abiVersion": found["abiVersion"],
                                          "snapshotSha256": snapshot(folder)}
                    pending.append(found)
                found = dependencies[name]
            require(all(found[key] == dep[key] for key in ("version", "abiVersion") if key in dep),
                    f"{spec['name']}: incompatible dependency {name}")
    return dependencies


def check_sources(script, work, env, expected, candidates, dependencies, *, cwd=None):
    output = command([XL, "check", script, "--json", "--source-report"], cwd or work, env)
    result = json.loads(output)
    report = result["sourceReport"]
    require(result["ok"] and report["complete"], f"{script.name}: incomplete source report")
    loaded = set()
    for item in report["files"]:
        path = Path(item["path"]).resolve()
        if path.name != MANIFEST:
            continue
        name = path.parent.name
        if name in candidates:
            root = work / "extlibs"
        else:
            require(name in dependencies, f"Unexpected external package {name}")
            root = XL.parent / "extlibs"
        require(path == root / name / MANIFEST and item["rawSha256"] == sha(path),
                f"{script.name}: wrong package selected for {name}: {path}")
        loaded.add(name)
    require(set(expected) <= loaded, f"Missing imports: {sorted(set(expected) - loaded)}")
    return loaded


def check_groups(work, env, packages, dependencies):
    # Keep semantic analysis bounded on low-memory development hosts.
    names = sorted(packages)
    used = set()
    for i in range(0, len(names), 5):
        group = names[i:i + 5]
        script = work / f"imports-{i // 5}.xl"
        script.write_text("".join(f"import {name}\n" for name in group) + 'println("ok")\n',
                          encoding="utf-8", newline="\n")
        used.update(check_sources(script, work, env, group, packages, dependencies))
        print("PASS imports", *group, flush=True)
    require(used == set(packages) | set(dependencies), "Declared and loaded package sets differ")


def read_diagnostics(path):
    """Check the visible table and the speaker notes in separate PPTX parts."""
    with zipfile.ZipFile(path) as archive:
        require(archive.testzip() is None, "Damaged diagnostics presentation")
        slide = ET.fromstring(archive.read("ppt/slides/slide1.xml"))
        links = ET.fromstring(archive.read("ppt/slides/_rels/slide1.xml.rels"))
        targets = [rel.get("Target") for rel in links if rel.get("Type", "").endswith("/notesSlide")]
        require(targets == ["../notesSlides/notesSlide1.xml"], "Missing notes relationship")
        notes = ET.fromstring(archive.read("ppt/notesSlides/notesSlide1.xml"))
    ns = {"a": "http://schemas.openxmlformats.org/drawingml/2006/main"}
    tables = slide.findall(".//a:tbl", ns)
    require(len(tables) == 1, "Expected a single editable table")
    rows = [["".join(t.text or "" for t in cell.findall(".//a:t", ns)) for cell in row.findall("a:tc", ns)]
            for row in tables[0].findall("a:tr", ns)]
    require(rows == [["批次", "最近图样", "均方偏差"], ["1", "平稳", "0"], ["2", "整体偏高", "4"],
                     ["3", "单点突增", "16"]], "Unexpected diagnostic rows")
    paragraphs = ["".join(t.text or "" for t in para.findall(".//a:t", ns)) for para in notes.findall(".//a:p", ns)]
    require(paragraphs == ["每批均方偏差取四个采样点与基线之差的平方均值。", "请复查第 3 批的单点突增，均方偏差为 16。"],
            "Unexpected diagnostics notes")
    require(not any(line in "".join(slide.itertext()) for line in paragraphs), "Notes leaked onto the slide")
    return {"sha256": sha(path), "dataRows": len(rows) - 1, "notesParagraphs": len(paragraphs)}


def make_records(folder):
    """Source order differs from the checklist. B020 is a partial match for B02."""
    from reportlab.pdfgen.canvas import Canvas

    for name, batches in (("field", ("A01", "B020", "B02")), ("store", ("C10", "C11"))):
        pdf = Canvas(str(folder / f"{name}.pdf"), pagesize=(340, 180), invariant=1)
        for batch in batches:
            pdf.drawString(20, 120, f"{name} {batch}")
            pdf.showPage()
        pdf.save()


def read_pack(folder):
    """Compare all links and labels to the actual page contents via independent readers."""
    from lxml import html
    from pypdf import PdfReader

    index, book = folder / "index.html", folder / "pack.pdf"
    expected = [("北坡 & 南坡", "field", "B02"), ("仓库 <一号>", "store", "C11"), ("溪畔", "field", "A01")]
    document = html.fromstring(index.read_bytes())
    rows = document.xpath("//main/table/tbody/tr")
    require(document.xpath("//main/table/caption/text()") == ["交接清单"], "Unexpected index caption")
    require(len(rows) == len(expected) == len(document.xpath("//a")), "Incorrect index length")
    with book.open("rb") as stream:
        pdf = PdfReader(stream, strict=True)
        require(len(pdf.pages) == len(expected), "Incorrect PDF length")
        for i, (title, source, batch) in enumerate(expected):
            row = rows[i]
            require(row.xpath("./td[1]/text()") == [title] and row.xpath("./td[2]/a/text()") == [batch],
                    "Incorrect index row")
            require(row.xpath("./td[2]/a/@href") == [f"pack.pdf#page={i + 1}"], "Incorrect PDF page link")
            require(pdf.pages[i].extract_text().strip() == f"{source} {batch}", "Incorrect PDF page")
    return {"pdfSha256": sha(book), "htmlSha256": sha(index), "linkedPages": len(rows)}


def run_workflow(work, env, packages, dependencies, source, group, expected, runtime=()):
    case = work / source.stem.removeprefix("core_")
    case.mkdir()
    program = case / source.name
    shutil.copyfile(source, program)
    require(set(runtime) <= set(dependencies), "Missing workflow runtime dependencies")
    imports = set(group) | set(runtime)
    used = check_sources(program, work, env, imports, packages, dependencies)
    require(used == imports, "Unexpected workflow dependencies")
    if source == READING_PACK:
        make_records(case)
    files = {}

    def inspect(mode):
        if source == DIAGNOSTICS:
            presentation = case / "diagnostics.pptx"
            files[mode] = read_diagnostics(presentation)
            presentation.unlink()
        elif source == READING_PACK:
            files[mode] = read_pack(case)
            for name in ("index.html", "pack.pdf"):
                (case / name).unlink()

    jit = command([XL, "run", program], case, env)
    inspect("jit")
    binary = program.with_suffix(".exe")
    command([XL, "build", program, "-o", binary], case, env)
    for name in group:
        for dll in (work / "extlibs" / name / "native").glob("*.dll"):
            require(not (case / dll.name).exists(), f"Duplicate runtime DLL {dll.name}")
            shutil.copy2(dll, case)
    aot = command([binary], case, dict(os.environ, XLANG_PACKAGE_PATH=""))
    inspect("aot")
    require(jit == aot == expected, f"Unexpected {source.name} output: {jit!r}, {aot!r}")
    print("PASS", source.name, jit.strip(), flush=True)
    key = "presentations" if source == DIAGNOSTICS else "packs"
    return {**({key: files} if files else {}), "imports": list(group), "runtimeImports": list(runtime), "stdout": jit,
            "sourceSha256": sha(program), "exeSha256": sha(binary)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--store", type=Path, help="Use SHA-256-verified package ZIPs retained after cleanup")
    parser.add_argument("--verify-only", action="store_true", help="Retain just the receipt, without exporting extlibs")
    args = parser.parse_args()
    base = args.work.resolve()
    if not WINDOWS or base.is_relative_to(ROOT):
        parser.error("Use a work directory outside the repository on a Windows x64 host")
    base.mkdir(parents=True, exist_ok=True)
    # Keep the deployable package tree separate from validation-only binaries.
    with tempfile.TemporaryDirectory(dir=base, prefix=".preview-") as scratch:
        work = Path(scratch).resolve()
        require(work.parent == base, "Unexpected temporary directory")
        print(work, flush=True)
        report = verify_preview(work, args.store)
        name = "core-preview-win_x64-" + work.name.removeprefix(".preview-")
        destination = base / name
        if args.verify_only:
            report["preview"] = None
            receipt = base / (name + ".json")
        else:
            destination.mkdir()
            target = destination / "extlibs"
            require(target.resolve().parent.parent == base and (work / "extlibs").resolve().parent == work,
                    "Unexpected preview destination")
            (work / "extlibs").rename(target)
            report["preview"] = target.as_posix()
            receipt = destination / "verification.json"
    require(not work.exists(), "Preview scratch directory remains")
    report["scratchRemoved"] = True
    with receipt.open("x", encoding="utf-8", newline="\n") as f:
        json.dump(report, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print(f"Verified {len(report['packages'])} packages with {len(report['runtimeDependencies'])} runtime dependencies")
    print(receipt if args.verify_only else target)


def verify_preview(work, store):
    import lxml
    import pypdf
    import reportlab

    compiler = compiler_identity()
    tools = (Path(__file__).resolve(), ROOT / "tools/check_core_progress.py", ROOT / "tools/check_ml_extlibs.py",
             ROOT / "tools/check_core_extlibs.py", WORKFLOW, MEASUREMENTS, ARTICLES, AUDIO, QUEUES, DIAGNOSTICS,
             READING_PACK, OBSERVABILITY, CALIBRATION)
    builders = {p.relative_to(ROOT).as_posix(): sha(p) for p in tools}
    packages, specs, snapshots, entries = stage(work, store)
    extlibs = work / "extlibs"
    runtime = XL.parent / "extlibs"
    dependencies = resolve_dependencies(extlibs, specs, runtime)
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(extlibs))
    check_groups(work, env, packages, dependencies)
    workflow = run_workflow(work, env, packages, dependencies, WORKFLOW,
                            ("sentencepiece", "embeddings", "vectordb", "faiss", "hnswlib", "libsvm", "dataframe"),
                            "奶茶 2 22.50\n", runtime=("csv",))
    measurements = run_workflow(work, env, packages, dependencies, MEASUREMENTS,
                                ("coap", "treesitter", "dataframe", "lmdb"), "温度 2 21.5\n湿度 2 48\n", runtime=("csv",))
    articles = run_workflow(work, env, packages, dependencies, ARTICLES,
                            ("dataframe", "embeddings", "vectordb", "html5"),
                            "茶 & 水 绿茶、茶叶\n茶 <入门> 红茶\n", runtime=("csv",))
    audio = run_workflow(work, env, packages, dependencies, AUDIO,
                        ("libsndfile", "opus", "sox", "taglib"), "校准片段 5760 1024\n")
    queues = run_workflow(work, env, packages, dependencies, QUEUES,
                          ("dataframe", "flatbuffers", "nanomsg", "zeromq"),
                          "接单 4 隔离 1\n林 数量变化 3\n"
                          "田 单笔最多 2 件，共 1 笔\n林 单笔最多 10 件，共 2 笔\n",
                          runtime=("csv",))
    diagnostics = run_workflow(work, env, packages, dependencies, DIAGNOSTICS,
                               ("ncnn", "hnswlib", "pkg.math", "pptx"), "平稳 0\n整体偏高 4\n单点突增 16\n",
                               runtime=("zip", "_libzip", "_zlib"))
    reading_pack = run_workflow(work, env, packages, dependencies, READING_PACK,
                                ("dataframe", "pdfium", "html5"), "B02 1\nC11 2\nA01 3\n", runtime=("csv",))
    reading_pack["reference"] = {"lxml": lxml.__version__, "pypdf": pypdf.__version__, "reportlab": reportlab.Version}
    observability = run_workflow(work, env, packages, dependencies, OBSERVABILITY,
                                 ("opentelemetry", "prometheus"), "订单 7 超过半秒 2\n")
    calibration = run_workflow(work, env, packages, dependencies, CALIBRATION,
                               ("ntp", "dataframe", "influxdb"),
                               "temperature,site=北 centidegrees=2103i 1700000000437500000\n"
                               "temperature,site=北 centidegrees=2098i 1700000000437499999\n"
                               "temperature,site=南 centidegrees=901i 1700000000437500000\n", runtime=("csv",))
    require(compiler_identity() == compiler and all(sha(ROOT / k) == v for k, v in builders.items()),
            "Compiler or verification tools changed")
    require(all(snapshot(extlibs / k) == v for k, v in snapshots.items()), "Preview changed during verification")
    require(resolve_dependencies(extlibs, specs, runtime) == dependencies, "Runtime dependencies changed")
    report = {"platform": "win_x64", "installed": False, "preview": extlibs.as_posix(), "compiler": compiler,
              "builders": builders, "packages": packages, "runtimeDependencies": dependencies,
              "workflow": workflow, "measurements": measurements, "articles": articles, "audio": audio, "queues": queues,
              "priorTestEntries": entries, "diagnostics": diagnostics, "readingPack": reading_pack,
              "observability": observability, "calibration": calibration,
              "checks": ["retained packages" if store else "archive pairs",
                         "grouped imports and manifest origins", "nine workflows checked in JIT and AOT"]}
    return report


if __name__ == "__main__":
    main()
