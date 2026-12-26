"""Build an isolated static TagLib SDK from the pinned official source archive."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile

from check_ml_extlibs import WINDOWS, command, download, sha

VERSION = "2.3.2"
DIGEST = "3ca2d8afaa7f1cf7f6ed10e511ebc368bfacd6dcaa3dbfa690b89e502e8963dc"


def sdk(work: Path, cxx, fetch):
    cache = work.parent / "taglib-cache"
    archive = work.parent / "downloads" / f"taglib-{VERSION}.tar.gz"
    download(archive, f"https://taglib.org/releases/{archive.name}", DIGEST, fetch)
    compiler = shutil.which(cxx)
    if not compiler:
        raise ValueError(f"Missing compiler {cxx}")
    options = ["-G", "MinGW Makefiles" if WINDOWS else "Unix Makefiles",
               "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_TESTING=OFF",
               "-DBUILD_SHARED_LIBS=OFF", "-DBUILD_BINDINGS=OFF", "-DWITH_ZLIB=OFF",
               "-DCMAKE_POSITION_INDEPENDENT_CODE=ON", "-DCMAKE_INSTALL_LIBDIR=lib",
               f"-DCMAKE_CXX_COMPILER={Path(compiler).as_posix()}"]
    key = [DIGEST, command([cxx, "--version"], work), command([cxx, "-dumpmachine"], work),
           command(["cmake", "--version"], work), options, sha(Path(__file__))]
    cache.mkdir(parents=True, exist_ok=True)
    dest = cache / hashlib.sha256(json.dumps(key).encode()).hexdigest()[:24]

    def identity(folder):
        return {p.relative_to(folder).as_posix(): sha(p) for p in sorted(folder.rglob("*"))
                if p.is_file() and p != folder / "checksums.json"}

    if not dest.exists():
        build = Path(tempfile.mkdtemp(prefix="build-", dir=cache))
        with tarfile.open(archive) as tar:
            tar.extractall(build, filter="data")
        source = build / f"taglib-{VERSION}"
        prefix = build / "install"
        flags = f"-ffile-prefix-map={build.as_posix()}=taglib-build"
        configure = ["cmake", "-S", source, "-B", "objects", *options, f"-DCMAKE_CXX_FLAGS={flags}",
                     f"-DCMAKE_INSTALL_PREFIX={prefix.as_posix()}",
                     f"-Dutf8cpp_INCLUDE_DIR={(source / '3rdparty/utfcpp/source').as_posix()}"]
        with (build / "compile.log").open("wb") as log:
            for args in (configure, ["cmake", "--build", "objects", "--parallel", "3"],
                         ["cmake", "--install", "objects"]):
                p = subprocess.run(args, cwd=build, stdout=log, stderr=subprocess.STDOUT, timeout=1800)
                if p.returncode:
                    raise RuntimeError(f"{args[0]} failed, see {build / 'compile.log'}")
        for name in ("COPYING.LGPL", "COPYING.MPL"):
            shutil.copy2(source / name, prefix)
        shutil.copy2(source / "3rdparty/utfcpp/LICENSE", prefix / "utfcpp-LICENSE")
        digest = identity(prefix)
        if "lib/libtag.a" not in digest or "include/taglib/fileref.h" not in digest:
            raise ValueError(f"Missing static library or headers at {prefix}")
        (prefix / "checksums.json").write_text(json.dumps(digest), encoding="utf-8")
        try:
            prefix.rename(dest)
        except OSError:
            if not dest.is_dir():
                raise
    if identity(dest) != json.loads((dest / "checksums.json").read_text(encoding="utf-8")):
        raise RuntimeError(f"Corrupt TagLib cache at {dest}")
    return dest
