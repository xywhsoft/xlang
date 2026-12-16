"""Stage the pinned optional Windows C language service, independently of the engine."""
import argparse
import hashlib
import io
from pathlib import Path
import os
import tempfile
import urllib.request
import zipfile

VERSION = "0.6.1"
ARCHIVE = "cpp_ls-win32-x64.zip"
ZIP_SHA = "b2d04d8e7ed1c79bb6d0d9cd857663e585f290055ca55d7ac89dfcb62a3a3b1f"
EXE_SHA = "afb90fc42b1cd008d6e4a21797c9752806840edaa9feb02beea3b4de50a6671b"
LICENSE_SHA = "96f786b67b1f748de0313245b6bce072408a0907a4c39434d418245511b6a505"
REPO = Path(__file__).resolve().parents[2]


def checked(data, expected):
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError("cpp_ls input hash mismatch")
    return data


def publish(path, data):
    if path.is_file() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        tmp = Path(f.name)
        try:
            f.write(data)
        except Exception:
            f.close()
            tmp.unlink(missing_ok=True)
            raise
    try:
        os.replace(tmp, path)
    finally:
        tmp.unlink(missing_ok=True)


def install(root, archive=None, headers=None):
    exe = root / "data/cpp_ls/cpp_ls.exe"
    headers = headers or REPO / "res/tcc/win64/x86_64/include"
    if not (headers / "stdio.h").is_file() or not (headers / "time.h").is_file():
        raise FileNotFoundError(headers)
    license_text = (Path(__file__).parent / "cpp_ls.LICENSE").read_bytes().replace(b"\r\n", b"\n")
    checked(license_text, LICENSE_SHA)
    if not archive and exe.is_file() and hashlib.sha256(exe.read_bytes()).hexdigest() == EXE_SHA:
        program = exe.read_bytes()
    else:
        if archive:
            data = archive.read_bytes()
        else:
            url = f"https://github.com/CppCXY/cpp_ls/releases/download/{VERSION}/{ARCHIVE}"
            with urllib.request.urlopen(url, timeout=90) as response:
                data = response.read(12 * 1024 * 1024)
        with zipfile.ZipFile(io.BytesIO(checked(data, ZIP_SHA))) as z:
            program = checked(z.read("cpp_ls.exe"), EXE_SHA)
    for header in sorted(headers.rglob("*")):
        if header.is_file():
            publish(root / "include/cpp_ls" / header.relative_to(headers), header.read_bytes())
    publish(root / "notices/cpp_ls/LICENSE", license_text)
    publish(exe, checked(program, EXE_SHA))
    print(f"cpp_ls {VERSION} {EXE_SHA}  {exe}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", type=Path, default=REPO / "release/win_x64")
    parser.add_argument("--archive", type=Path, help="local official zip for offline installation")
    parser.add_argument("--headers", type=Path)
    args = parser.parse_args()
    install(args.release, args.archive, args.headers)
