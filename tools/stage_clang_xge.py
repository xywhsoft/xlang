"""Install matching XGE packages into a freshly staged Clang toolchain tree."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import posixpath
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
TARGETS = ("win_x64", "linux_x64", "android_arm64")


def debian_files(cache):
    index = json.loads(Path(__file__).with_name("xge_linux_packages.json").read_text())
    cache.mkdir(parents=True, exist_ok=True)
    for package, record in index.items():
        path = cache / (package + ".deb")
        if not path.exists():
            with urllib.request.urlopen("https://deb.debian.org/debian/" + record["Filename"], timeout=90) as response:
                data = response.read()
            if hashlib.sha256(data).hexdigest() != record["SHA256"]:
                raise ValueError("Unexpected Debian package " + package)
            path.write_bytes(data)
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() != record["SHA256"]:
            raise ValueError("Bad cached Debian package " + package)
        stream = io.BytesIO(data)
        if stream.read(8) != b"!<arch>\n":
            raise ValueError("Not an ar archive")
        while header := stream.read(60):
            length = int(header[48:58])
            member = stream.read(length)
            stream.read(length % 2)
            if not header.startswith(b"data.tar"):
                continue
            with tarfile.open(fileobj=io.BytesIO(member)) as tar:
                for entry in tar:
                    name = entry.name.removeprefix("./")
                    if not (name.startswith("usr/include/") or
                            name.startswith("usr/lib/x86_64-linux-gnu/lib") and ".so" in name or
                            name.startswith("usr/share/doc/") and name.endswith("/copyright")):
                        continue
                    if entry.isfile():
                        yield name, tar.extractfile(entry).read()
                    elif entry.issym():
                        yield name, posixpath.normpath(posixpath.join(posixpath.dirname(name), entry.linkname)).lstrip("/")


def linux_headers(sysroot, cache):
    files = dict(debian_files(cache))
    for name, data in files.items():
        if name.startswith("usr/lib/") and Path(name).name not in {
                "libX11.so", "libXi.so", "libXcursor.so", "libGL.so"}:
            continue
        for _ in range(8):
            if isinstance(data, bytes):
                break
            data = files[data]
        dest = (sysroot / name).resolve()
        if not dest.is_relative_to(sysroot.resolve()) or not isinstance(data, bytes):
            raise ValueError(name)
        if dest.exists() and dest.read_bytes() != data:
            raise ValueError(f"Conflicting Linux SDK file {dest}")
        if not dest.exists():
            dest.parent.mkdir(exist_ok=True, parents=True)
            dest.write_bytes(data)


def stage(toolchains, engine_root, build, target):
    dest = toolchains / "targets" / target / "extlibs"
    with tempfile.TemporaryDirectory(dir=build.parent) as tmp:
        package = Path(tmp) / "extlibs"
        subprocess.run([sys.executable, ROOT / "tools/stage_xge3_static_packages.py",
                        "--root", ROOT, "--engine-root", engine_root, "--engine-build", build,
                        "--out", package, "--report", Path(tmp) / "staged.json"], check=True)
        report = json.loads((Path(tmp) / "staged.json").read_text(encoding="utf-8"))
        if report["platform"] != target or any((dest / p).exists() for p in report["packages"]):
            raise ValueError(f"Wrong target or pre-existing XGE package in {dest}")
        dest.mkdir(exist_ok=True)
        for name in report["packages"]:
            shutil.copytree(package / name, dest / name)
        (build / "packages.json").write_bytes((Path(tmp) / "staged.json").read_bytes())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("toolchains", type=Path)
    parser.add_argument("--engine-root", type=Path, required=True)
    parser.add_argument("--llvm-bin", type=Path, required=True, help="NDK LLVM bin with clang, llvm-ar and llvm-nm")
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--target", choices=TARGETS, action="append")
    args = parser.parse_args()
    tools = args.toolchains.resolve()
    engine = args.engine_root.resolve()
    for target in args.target or TARGETS:
        sysroot = tools / "targets" / target / "sysroot"
        if not sysroot.is_dir():
            raise FileNotFoundError(sysroot)
        if target == "linux_x64":
            linux_headers(sysroot, args.work / "debs")
        build = args.work.resolve() / target
        subprocess.run([sys.executable, engine / "tools/build/static.py", "--out", build,
                        "--clang-target", target, "--sysroot", sysroot,
                        "--llvm-bin", args.llvm_bin.resolve()], cwd=engine, check=True)
        stage(tools, engine, build, target)


if __name__ == "__main__":
    main()
