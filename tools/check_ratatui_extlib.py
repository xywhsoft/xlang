"""Build the locked Ratatui binding and run the interactive example in a pseudoterminal."""
import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile
import unicodedata

from check_ml_extlibs import (ROOT, PLATFORM, WINDOWS, XL, archive_package, command, compiler_identity,
                              sha, tree, verify)


BINDING = ROOT / "lib/bindings/ratatui"
LIBRARY = "xlang_ratatui.dll" if WINDOWS else "libxlang_ratatui.so"
VERSION = "0.29.0"


def cargo(root, env, *args):
    p = subprocess.run(["cargo", *args], cwd=root, env=env, capture_output=True,
                       encoding="utf-8", errors="replace", timeout=1800)
    if p.returncode:
        raise RuntimeError(p.stderr[-4000:] + p.stdout[-1000:])
    return p.stdout


def notices(metadata, package):
    records = []
    items = metadata["packages"]
    for item in sorted(items, key=lambda p: (p["name"], p["version"])):
        if item["name"] == "xlang_ratatui":
            continue
        root = Path(item["manifest_path"]).parent
        if item["name"] == "winapi-x86_64-pc-windows-gnu":
            # The import libraries have the same project and license as winapi
            # but ship the license files only in the parent crate.
            parent = next(p for p in items if p["name"] == "winapi")
            if not item["repository"] or any(item[key] != parent[key] for key in ("license", "repository")):
                raise ValueError("Unexpected winapi provenance")
            root = Path(parent["manifest_path"]).parent
        files = sorted(p for p in root.iterdir() if p.is_file() and
                       p.name.upper().startswith(("LICENSE", "LICENCE", "COPYING", "NOTICE", "UNLICENSE")))
        if not files:
            raise ValueError(f"Missing license for {item['name']}")
        for f in files:
            records.append(f"{item['name']} {item['version']} / {f.name}\n")
            records.append(f.read_text(encoding="utf-8").rstrip() + "\n\n")
        if item["name"] == "ratatui":
            if item["version"] != VERSION:
                raise ValueError("Unexpected Ratatui version")
            shutil.copy2(root / "LICENSE", package)
    (package / "THIRD_PARTY_NOTICES.txt").write_text("".join(records), encoding="utf-8", newline="\n")


def build(work, fetch):
    native = shutil.copytree(BINDING / "native", work / "rust")
    package = work / "extlibs/ratatui"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test", "integration"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    target = "x86_64-pc-windows-gnu" if WINDOWS else "x86_64-unknown-linux-gnu"
    env = dict(os.environ)
    env.setdefault("CARGO_HOME", str(work.parent / "cargo-home"))
    cache = Path(env["CARGO_HOME"]).resolve()
    if cache.is_relative_to(ROOT):
        raise ValueError("Use a Cargo cache outside the repository")
    env["CARGO_HOME"] = str(cache)
    env["CARGO_TARGET_DIR"] = str(work / "target")
    env.setdefault("CARGO_BUILD_JOBS", "3")
    flags = (env["CARGO_ENCODED_RUSTFLAGS"].split("\x1f") if env.get("CARGO_ENCODED_RUSTFLAGS")
             else env.get("RUSTFLAGS", "").split())
    flags.extend([f"--remap-path-prefix={cache}=cargo", f"--remap-path-prefix={work}=build"])
    if WINDOWS:
        flags.extend(["-C", "link-self-contained=yes", "-C", "link-arg=-Wl,--no-insert-timestamp"])
    env["CARGO_ENCODED_RUSTFLAGS"] = "\x1f".join(flags)
    if "host: " + target not in command(["rustc", "-vV"], native, env):
        raise ValueError(f"Expected a native {target} toolchain")
    if fetch:
        cargo(native, env, "fetch", "--locked", "--target", target)
    metadata = json.loads(cargo(native, env, "metadata", "--frozen", "--format-version", "1",
                                "--filter-platform", target))
    notices(metadata, package)
    cargo(native, env, "build", "--release", "--frozen")
    shutil.copy2(work / "target/release" / LIBRARY, lib)
    image = lib.read_bytes()
    for folder in (work, cache):
        if str(folder).encode() in image or folder.as_posix().encode() in image:
            raise ValueError(f"Build path leaked into {lib.name}")
    spec = "native/" + LIBRARY
    manifest = {
        "name": "ratatui", "version": "2.0.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/ui.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def check_rows(path):
    rows = path.read_text(encoding="utf-8").splitlines()
    expected = ["茶园", "今天", "A\u0301 绿茶", "blue", "> green", "tea", "rice", "50%", "", "╰"]
    for row, item in zip(rows, expected, strict=True):
        width = sum(1 + (unicodedata.east_asian_width(ch) in ("W", "F"))
                    for ch in row if not unicodedata.combining(ch))
        if width != 30 or item not in row:
            raise ValueError(f"Incorrect cell content or width: {row!r}")
    return sha(path)


def exercise(work, package):
    cases = {}
    driver = package / "integration/driver.xl"
    example = package / "examples/choose.xl"

    def prepare(case, source):
        cases[source.name] = case
        if source == example:
            return ["--snapshot"]
        if source.name == "widgets.xl":
            return lambda mode: [mode + ".txt"]
        if source == driver:
            binary = cases["choose.xl"] / ("test.exe" if WINDOWS else "test")
            return lambda mode: ([str(XL), str(example), "jit.vt"] if mode == "jit"
                                 else [str(binary), "aot", "aot.vt"])
        return []

    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare, extra=[(driver, "")])
    output = {}
    for mode in ("jit", "aot"):
        rows = check_rows(cases["widgets.xl"] / f"{mode}.txt")
        vt = cases["driver.xl"] / f"{mode}.vt"
        data = vt.read_bytes()
        end = data.find(b"selected=Sencha")
        if end < 0 or not all(part in data[:end] for part in (b"Jasmine", b"33%", b"67%", b"\x1b[?25h")):
            raise ValueError("Expected redraw, selection and cursor restoration from the terminal")
        output[mode] = {"snapshot": rows, "terminal": sha(vt), "bytes": len(data), "selected": "Sencha"}
    if output["jit"]["snapshot"] != output["aot"]["snapshot"]:
        raise ValueError("Canvas rendering differs")
    return tests, output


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
    work = Path(tempfile.mkdtemp(prefix=f"ratatui-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_ratatui_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work, args.fetch)
    tests, reference = exercise(work, package)
    report = {
        "name": "ratatui", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": VERSION, "lock": sha(BINDING / "native/Cargo.lock")},
        "rustc": command(["rustc", "--version"], work).strip(),
        "cargo": command(["cargo", "--version"], work).strip(),
        "native": tree(package / "native"), "builders": builders,
        "reference": reference,
        "checks": ["check", "JIT", "AOT", "Ratatui widgets, Unicode widths and combiner positioning",
                   "pseudoterminal redraw, key input, menu selection and terminal cursor restoration",
                   "invalid control characters, dimensions, selections and closed frame"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"ratatui-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, False)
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
