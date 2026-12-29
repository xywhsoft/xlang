"""Build the Windows PDFium extension and check its text and raster output independently."""
import argparse
import hashlib
import json
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile

import PIL
import pdfplumber
import pypdf
import reportlab
from reportlab.pdfgen.canvas import Canvas
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfbase import pdfmetrics
from reportlab.lib.colors import HexColor
from PIL import Image, ImageChops, ImageStat
from pypdf import PdfReader

from check_ml_extlibs import (ROOT, PLATFORM, WINDOWS, XL, EXPECTED, archive_package, command, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/pdfium"
LIBRARY = "xlang_pdfium.dll"
VERSION = "162.0.8230.0"
URL = "https://github.com/bblanchon/pdfium-binaries/releases/download/chromium/8230/pdfium-win-x64.tgz"
DIGEST = "87e9e231c61305fb571cd18e2fa19f9d95a2f3604bd2214a82153da9bfaebdfa"


def build(work, args):
    path = work.parent / "downloads/pdfium-8230-win-x64.tgz"
    download(path, URL, DIGEST, args.fetch)
    upstream = work / "sdk"
    with tarfile.open(path) as tar:
        tar.extractall(upstream, filter="data")
    package = work / "extlibs/pdfium"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    shutil.copy2(upstream / "bin/pdfium.dll", lib.parent)
    for name in ("LICENSE", "VERSION", "args.gn", "revinfo.json"):
        shutil.copy2(upstream / name, package)
    shutil.copytree(upstream / "licenses", package / "licenses")

    header = (package / "include/xl_pdfium.h").read_text(encoding="utf-8")
    exports = re.findall(r"\b(xl_pdf_\w+)\(", header)
    (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
    command([args.cxx, "-std=c++17", "-O2", "-DNDEBUG", "-Wall", "-Wextra", "-shared", "-s",
             "-I", package / "include", "-I", XL.parent / "include", "-I", "sdk/include",
             BINDING / "native/binding.cc", "sdk/lib/pdfium.dll.lib", "-static", "-Wl,--no-insert-timestamp",
             "binding.def", "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "pdfium", "version": "2.2.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/document.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": ["native/pdfium.dll", spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def sample(path, font):
    pdfmetrics.registerFont(TTFont("SampleSC", str(font)))
    c = Canvas(str(path), pagesize=(288, 180), invariant=1, pageCompression=1)
    c.setTitle("茶园色谱")

    def rect(x, y, w, h, color):
        c.setFillColor(HexColor(color))
        c.rect(x, y, w, h, stroke=0, fill=1)

    def label(x, y, size, value, color="#173e38", style="SampleSC"):
        c.setFillColor(HexColor(color))
        c.setFont(style, size)
        c.drawString(x, y, value)

    rect(0, 0, 288, 180, "#fbf8ef")
    label(20, 147, 10, "FIELD NOTES   /   01", "#47736a", "Helvetica-Bold")
    label(20, 110, 26, "茶园色谱")
    for x, color, title in [(20, "#193f38", "松绿"), (105, "#78a77d", "新叶"), (190, "#de9c48", "琥珀")]:
        rect(x, 43, 78, 47, color)
        label(x, 23, 11, title)
    c.showPage()
    c.setPageSize((210, 260))
    rect(0, 0, 210, 260, "#f1f5ef")
    label(18, 228, 10, "FIELD NOTES   /   02", "#47736a", "Helvetica-Bold")
    label(18, 193, 21, "春茶记录")
    for i, (title, value) in enumerate([("三月", 48), ("四月", 96), ("五月", 72)]):
        y = 156 - i * 43
        label(18, y, 11, title)
        rect(56, y - 2, value, 11, "#487760")
        label(164, y, 11, str(value), style="Helvetica-Bold")
    c.showPage()
    c.setPageSize((60, 70))
    c.showPage()
    c.save()


def compare(case, mode, index, reference, expected):
    text_path = case / f"{mode}-{index}.txt"
    text = text_path.read_text(encoding="utf-8")
    if "".join(text.split()) != "".join(expected.split()):
        raise ValueError(f"Text differs from pypdf: {text!r}, expected {expected!r}")
    bmp = case / f"{mode}-{index}.bmp"
    with Image.open(bmp) as image, Image.open(reference) as other:
        rgb = image.convert("RGB")
        if rgb.size != other.size:
            raise ValueError("Page dimensions differ from Poppler")
        if index:
            r, g, b = rgb.split()
            if r.tobytes() != b.tobytes() or g.tobytes() != b.tobytes():
                raise ValueError("Grayscale bitmap has color")
        else:
            raw = (case / f"{mode}.bgra").read_bytes()
            decoded = Image.frombytes("RGBA", rgb.size, raw, "raw", "BGRA")
            if decoded.convert("RGB").tobytes() != rgb.tobytes() or decoded.getextrema()[3] != (255, 255):
                raise ValueError("Raw BGRA bytes do not match the opaque BMP")
        delta = ImageChops.difference(rgb, other.convert("RGB"))
        error = sum(ImageStat.Stat(delta).mean) / 3
        if error > 5:
            raise ValueError(f"Mean absolute channel error vs Poppler: {error}")
        return {"pixels": list(rgb.size), "meanAbsoluteChannelError": error,
                "bmp": sha(bmp), "text": sha(text_path), "poppler": sha(reference)}


def raster(case, index, dpi):
    name = f"page-{index}"
    args = ["pdftoppm", "-png", "-r", str(dpi), "-singlefile", "-hide-annotations",
            "-f", str(index + 1), "-l", str(index + 1)]
    if index:
        args.append("-gray")
    command([*args, "sample.pdf", name], case)
    return case / f"{name}.png"


def compare_search(path, text_dir, mode, source):
    terms = ["FIELD NOTES", "茶", "茶园色谱", "松绿", "新叶", "琥珀", "春茶记录", "月", "96"]
    rows = iter(path.read_text(encoding="utf-8").splitlines())
    overlaps = []
    with pdfplumber.open(source) as doc:
        for i, page in enumerate(doc.pages):
            text = (text_dir / f"{mode}-{i}.txt").read_bytes().decode("utf-8") if i < 2 else ""
            for term in terms:
                for match in page.search(term, regex=False):
                    page_id, start, length, value, *coords = next(rows).split("\t")
                    start, length = int(start), int(length)
                    if (int(page_id) != i or value != match["text"] or start < 0
                            or text[start:start+length] != value):
                        raise ValueError(f"PDF search text mismatch for {term} at {i}/{start}")
                    left, top, right, bottom = map(float, coords)
                    x0, x1 = match["x0"], match["x1"]
                    y0, y1 = page.height - match["bottom"], page.height - match["top"]
                    # PDFium bounds the painted glyphs. pdfplumber uses font metrics.
                    area = max(0, min(right, x1) - max(left, x0)) * max(0, min(top, y1) - max(bottom, y0))
                    union = (right - left) * (top - bottom) + (x1 - x0) * (y1 - y0) - area
                    if union <= 0 or not 0.50 <= area / union <= 1.000001:
                        raise ValueError(f"PDF search rectangle mismatch for {term} at {i}/{start}: {area}/{union}")
                    overlaps.append(area / union)
    if next(rows, None) is not None or len(overlaps) != 13:
        raise ValueError("Unexpected PDF match count")
    return {"sha256": sha(path), "matches": len(overlaps), "minimumIoU": round(min(overlaps), 6)}


def insert_sample(work, font):
    """An independently rotated page with a reusable form XObject and embedded font."""
    base = work / "insert.pdf"
    pdfmetrics.registerFont(TTFont("SampleSC", str(font)))
    c = Canvas(str(base), pagesize=(192, 120), invariant=1)
    c.beginForm("mark", 0, 0, 21, 32)
    c.setFillColor(HexColor("#195340"))
    c.circle(11, 19, 8, fill=1, stroke=0)
    c.endForm()
    c.setFont("SampleSC", 17)
    c.drawString(20, 68, "附页 / 03")
    for _ in range(4):
        c.translate(25, 0)
        c.doForm("mark")
    c.showPage()
    c.save()
    path = work / "rotated.pdf"
    writer = pypdf.PdfWriter()
    writer.add_page(PdfReader(base).pages[0]).rotate(90)
    writer.write(path)
    return path


def reference_books(work, sample_pdf, insert_pdf):
    # Build independent expected PDFs from the original inputs with pypdf.
    # None denotes the blank 84 x 96 page. Indices 0..2 select the sample, 3 the insert.
    recipes = {
        "updated": [(0, 90), (1, 0)],
        "part": [(2, 0), (0, 0), (1, 0), (0, 0)],
        "book": [(1, 270), (0, 180), (None, 0), (3, 90)],
        "combined": [(3, 0), (0, 0), (1, 0), (2, 0)],
    }
    books = {}
    for key, items in recipes.items():
        pages = [*PdfReader(sample_pdf).pages, *PdfReader(insert_pdf).pages]
        writer = pypdf.PdfWriter()
        for index, angle in items:
            if index is None:
                writer.add_blank_page(width=84, height=96)
            else:
                writer.add_page(pages[index]).rotate(angle)
        path = work / f"reference-{key}.pdf"
        writer.write(path)
        books[key] = book_profile(path)
    return books


def book_profile(path):
    """Use the same independent renderer for reference and actual pages, without rasterizing the PDF itself."""
    reader = PdfReader(path, strict=True)
    info = []
    command(["pdftoppm", "-png", "-r", "72", path.name, path.stem], path.parent)
    for number, page in enumerate(reader.pages, 1):
        with Image.open(path.with_name(f"{path.stem}-{number}.png")) as image:
            info.append({"size": [float(page.mediabox.width), float(page.mediabox.height)],
                         "degrees": page.rotation % 360, "text": "".join(page.extract_text().split()),
                         "pixels": list(image.size),
                         "rgb": hashlib.sha256(image.convert("RGB").tobytes()).hexdigest()})
    return info


def compare_books(runs, mode, reference):
    results = {}
    for key, pages in reference.items():
        case = runs["pages.xl" if key == "combined" else "edit.xl"]
        path = case / f"{mode}-{key}.pdf"
        actual = book_profile(path)
        if actual != pages:
            raise ValueError(f"Edited PDF mismatch in {mode} {key}: {actual!r} vs {pages!r}")
        results[key] = {"pages": len(pages), "sha256": sha(path)}
    return results


def exercise(work, package, font):
    source = work / "sample.pdf"
    sample(source, font)
    reader = PdfReader(source)
    texts = [page.extract_text() for page in reader.pages]
    if len(texts) != 3 or "茶园色谱" not in texts[0] or "春茶记录" not in texts[1] or texts[2]:
        raise ValueError("Unexpected reference PDF")
    rotated = insert_sample(work, font)
    books = reference_books(work, source, rotated)
    runs = {}
    EXPECTED["pdfium"]["examples/search.xl"] = "1 18 茶 1\n2 19 茶 1\n"

    def prepare(case, script):
        if script.name in ("preview.xl", "render.xl", "errors.xl", "search.xl", "matches.xl",
                            "pages.xl", "edit.xl", "edit_errors.xl"):
            shutil.copy2(source, case / "样张.pdf")
            runs[script.name] = case
        if script.name in ("pages.xl", "edit.xl"):
            shutil.copy2(rotated, case / "附页.pdf")
        if script.name == "pages.xl":
            return lambda mode: [mode + "-combined.pdf", "附页.pdf", "样张.pdf"]
        if script.name in ("errors.xl", "edit_errors.xl"):
            writer = pypdf.PdfWriter()
            writer.add_page(reader.pages[0])
            writer.encrypt("preview", algorithm="AES-256")
            writer.write(case / "protected.pdf")
        if script.name == "preview.xl":
            return lambda mode: ["样张.pdf", mode + ".bmp"]
        if script.name == "search.xl":
            return ["样张.pdf", "茶"]
        if script.name in ("render.xl", "matches.xl", "edit.xl", "edit_errors.xl"):
            return lambda mode: [mode]
        return []

    lib = package / "native"
    tests = verify(package, lib / LIBRARY, work, prepare=prepare, companions=[lib / "pdfium.dll"])
    case = runs["render.xl"]
    refs = [raster(work, i, dpi) for i, dpi in enumerate((144, 108))]
    pages = {}
    searches = {}
    edited = {}
    for mode in ("jit", "aot"):
        edited[mode] = compare_books(runs, mode, books)
        searches[mode] = compare_search(runs["matches.xl"] / f"{mode}.tsv", case, mode, source)
        pages[mode] = [compare(case, mode, i, ref, texts[i]) for i, ref in enumerate(refs)]
        if sha(runs["preview.xl"] / f"{mode}.bmp") != pages[mode][0]["bmp"]:
            raise ValueError("Preview differs from render")
    if pages["jit"] != pages["aot"] or searches["jit"] != searches["aot"]:
        raise ValueError("JIT and AOT output differ")
    version = subprocess.run(["pdftoppm", "-v"], capture_output=True, text=True, check=True, timeout=30)
    return tests, {"sample": sha(source), "font": sha(font), "reportlab": reportlab.Version,
                   "pypdf": pypdf.__version__, "pillow": PIL.__version__, "poppler": version.stderr.splitlines()[0],
                   "edited": edited, "expectedBooks": books, "insert": sha(rotated),
                   "pages": pages, "pdfplumber": pdfplumber.__version__, "search": searches}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--font", type=Path, default=Path("C:/Windows/Fonts/Deng.ttf"))
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"pdfium-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_pdfium_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work, args)
    tests, reference = exercise(work, package, args.font.resolve())
    report = {
        "name": "pdfium", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": VERSION, "url": URL, "sha256": DIGEST},
        "cxx": command([args.cxx, "--version"], work).splitlines()[0],
        "native": tree(package / "native"), "builders": builders,
        "reference": reference,
        "checks": ["check", "JIT", "AOT", "Unicode text vs pypdf ignoring whitespace and blank page",
                   "144 DPI color, 108 DPI grayscale vs Poppler, top-down BGRA vs decoded BMP",
                   "search text, indices, 13 rectangles vs pdfplumber, multi-line, flags, limits and closed document",
                   "updated, extracted, reordered and combined PDFs vs pypdf: size, rotation and original text",
                   "14 pages per mode vs independent 72 DPI Poppler RGB pixels, including rotated form XObjects",
                   "failed saves preserve output, bounded serialization, duplicate pages and read-only protected input",
                   "invalid PDF and indices, supplied password, empty page, oversized images, handle lifetime"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"pdfium-{PLATFORM}-repeat-", dir=base))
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
