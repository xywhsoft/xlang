"""Assemble a self-contained lesson directory without replacing global SDK packages."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
# Keep check markers independent of the number of package files in each project.
CHECKS = [
    ("reload.xlp", ["check"], "W07 OK"),
    ("blog.xlp", ["check"], "W08 OK"),
    ("xs.xlp", ["check"], "W06 OK"),
    ("async.xlp", ["check"], "N06 N07 N08 H08 OK"),
    ("tasks.xlp", ["check"], "H06 W04 W05 OK"),
    ("web.xlp", ["check"], "H04 W01 W02 W03 OK"),
    ("transport.xl", [], "N01 N02 N03 N04 N05 OK"),
    ("http.xlp", ["check"], "H01 H02 H03 H05 H07 OK"),
]
WEB = ("xweb", "xhttp", "xhttp-server")
ROOMS = ("xhttp", "xhttp-server", "xws", "xws-server")
PROJECTS = {
    "reload.xlp": ("xs.reload", "xweb", *ROOMS),
    "blog.xlp": ("xs", *WEB, "sqlite"),
    "xs.xlp": ("xs", *WEB),
    "async.xlp": WEB,
    "tasks.xlp": (*WEB, "sqlite"),
    "web.xlp": WEB,
    "http.xlp": ROOMS,
}
PACKAGES = sorted({name for group in PROJECTS.values() for name in group})


def prepare(work, sdk):
    # A private xlpm catalog ensures transitive imports never pick the legacy
    # global HTTP and WS implementations. The compiler still runs from SDK.
    exe = "xlpm.exe" if os.name == "nt" else "xlpm"
    catalog = work / "catalog"
    catalog.mkdir()
    shutil.copy2(sdk / exe, catalog / exe)
    root = catalog / "extlibs"
    root.mkdir()
    support = sdk / "toolchains/packages/common"
    if not support.exists():
        support = sdk / "extlibs"
    for name in ("xlang_extlib_error.h", "xlang_extlib_runtime.h", "_common"):
        src = support / name
        if src.is_dir():
            shutil.copytree(src, root / name)
        elif src.is_file():
            shutil.copyfile(src, root / name)
    for name in PACKAGES:
        if name == "sqlite":
            source = support / name
            if not source.exists():
                source = sdk / "extlibs" / name
            shutil.copytree(source, root / name)
            continue
        base = ROOT / "lib/bindings" / name
        for file in base.rglob("*"):
            rel = file.relative_to(base)
            if (rel.parts[0] in {"src", "native", "include", "vendor", "xlang.package.json", "README.md"}
                    and file.is_file() and not file.name.startswith(".")):
                dst = root / name / rel
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(file, dst)
    lessons = work / "network"
    lessons.mkdir()
    for file in sorted((ROOT / "examples/network").iterdir()):
        if file.suffix in {".md", ".xlp", ".xl"}:
            shutil.copyfile(file, lessons / file.name)
    for project, names in PROJECTS.items():
        file = lessons / project
        data = json.loads(file.read_text("utf-8"))
        refs = []
        for name in names:
            pkg = json.loads((root / name / "xlang.package.json").read_text("utf-8"))
            refs.append(dict(name=name, version=pkg["version"], abiVersion=pkg["abiVersion"], source="sdk"))
        data["packageReferences"] = refs
        file.write_text(json.dumps(data, indent=4) + "\n", encoding="utf-8")
        subprocess.run([str(catalog / exe), "restore", "--project", project, "--offline"],
                       cwd=lessons, check=True, timeout=300, stdout=subprocess.DEVNULL,
                       env=dict(os.environ, XLPM_CACHE=str(work / "cache")))
    return lessons


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def assemble(target, lessons):
    index = target / "network-sdk.json"
    previous = json.loads(index.read_text("utf-8")) if index.is_file() else {}
    files = {f.relative_to(lessons).as_posix(): f for f in lessons.rglob("*") if f.is_file()}
    hashes = {key: digest(file) for key, file in files.items()}
    for key in files:
        dst = target / key
        if not dst.resolve().is_relative_to(target.resolve()):
            raise ValueError(dst)
        if dst.exists() and digest(dst) not in (previous.get(key), hashes[key]):
            raise ValueError(f"Local edits in {dst}. Choose a fresh --out folder.")
    for key, file in files.items():
        dst = target / key
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(file, dst)
        if digest(dst) != hashes[key]:
            raise ValueError(f"Input changed during copy: {key}")
    index.write_text(json.dumps(hashes, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def verify(xl, target):
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    with tempfile.TemporaryDirectory(prefix="xlang-network-") as work:
        for name, args, expected in CHECKS:
            cmd = [str(xl), "run", str(target / name)]
            if args:
                cmd.extend(["--", *args])
            result = subprocess.run(cmd, cwd=work, env=env, capture_output=True,
                                    encoding="utf-8", errors="replace", timeout=300)
            if result.returncode or expected not in result.stdout.splitlines():
                raise RuntimeError(f"{name}: {result.returncode}\n{result.stdout}\n{result.stderr}")
            print(expected, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=ROOT / "release" / ("win_x64" if os.name == "nt" else "linux_x64"))
    parser.add_argument("--out", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    dest = (args.out or args.sdk / "examples/network").resolve()
    with tempfile.TemporaryDirectory(prefix="xl-network-sdk-") as temp:
        lessons = prepare(Path(temp), args.sdk.resolve())
        assemble(dest, lessons)
    if args.check:
        # Verify in the installed layout to catch missing locks and host package fallbacks.
        verify((args.sdk / ("xl.exe" if os.name == "nt" else "xl")).resolve(), dest)
