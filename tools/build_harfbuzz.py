"""Build a local HarfBuzz object from the pinned upstream amalgamation."""
import hashlib
import json
from pathlib import Path
import subprocess
import tarfile
import tempfile

from check_ml_extlibs import WINDOWS, command, download, sha

VERSION = "12.3.2"
BASE_URL = f"https://github.com/harfbuzz/harfbuzz/releases/download/{VERSION}/"
DIGEST = "6f6db164359a2da5a84ef826615b448b33e6306067ad829d85d5b0bf936f1bb8"
FONTS = {
    "roboto.ttf": "perf/fonts/Roboto-Regular.ttf",
    "arabic.ttf": "perf/fonts/Amiri-Regular.ttf",
    "japanese.ttf": "test/api/fonts/Mplus1p-Regular.ttf",
    "variable.ttf": "test/api/fonts/Mada-VF.ttf",
    "collection.ttc": "test/shape/data/in-house/fonts/TTC.ttc",
}


def prepare(work, cxx, fetch):
    base = work.parent
    archive = base / "downloads" / f"harfbuzz-{VERSION}.tar.xz"
    download(archive, BASE_URL + archive.name, DIGEST, fetch)
    source = work / f"harfbuzz-{VERSION}"
    with tarfile.open(archive) as tar:
        needed = {f"{source.name}/{s}" for s in (*FONTS.values(), "COPYING")}
        members = [m for m in tar if m.name.startswith(source.name + "/src/") or m.name in needed]
        tar.extractall(work, members=members, filter="data")

    flags = ["-std=c++17", "-DNDEBUG", "-O2", "-fno-rtti", "-fno-exceptions", "-fno-strict-aliasing",
             "-ffunction-sections", "-fdata-sections", "-Wa,-mbig-obj" if WINDOWS else "-fPIC", "-DHAVE_OT"]
    key = [DIGEST, command([cxx, "--version"], work), command([cxx, "-dumpmachine"], work),
           flags, sha(Path(__file__))]
    cache = base / "harfbuzz-cache"
    cache.mkdir(parents=True, exist_ok=True)
    dest = cache / hashlib.sha256(json.dumps(key).encode()).hexdigest()[:24]
    if not dest.exists():
        build = Path(tempfile.mkdtemp(prefix="build-", dir=cache))
        args = [cxx, *flags, "-c", f"{source.name}/src/harfbuzz.cc", "-o", build / "core.o"]
        with (work / "compile.log").open("wb") as log:
            result = subprocess.run(args, cwd=work, stdout=log, stderr=subprocess.STDOUT, timeout=1200)
        if result.returncode:
            raise RuntimeError(f"HarfBuzz compilation failed, see {work / 'compile.log'}")
        (build / "sha256").write_text(sha(build / "core.o"), encoding="ascii")
        try:
            build.rename(dest)
        except OSError:
            if not dest.is_dir():
                raise
    core = dest / "core.o"
    if sha(core) != (dest / "sha256").read_text(encoding="ascii"):
        raise ValueError(f"Invalid cached HarfBuzz object: {core}")
    return source, core
