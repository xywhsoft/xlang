"""Cache static GCC archives by source tree, compiler and build flags."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile


def run(args, cwd):
    result = subprocess.run(args, cwd=cwd, capture_output=True, encoding="utf-8",
                            errors="replace", timeout=480)
    if result.returncode:
        raise RuntimeError(f"{args} exited {result.returncode}\n{result.stderr}")
    return result.stdout.strip()


def build_archive(root, cache, cxx, flags, files, library, jobs=4, source_dir=""):
    version = run([cxx, "-v", "--version"], root)
    target = run([cxx, "-dumpmachine"], root)
    ar = run([cxx, "-print-prog-name=ar"], root)
    hashes = {f.relative_to(root).as_posix(): hashlib.sha256(f.read_bytes()).hexdigest()
              for f in sorted(root.rglob("*")) if f.is_file()}
    key = hashlib.sha256(json.dumps([version, target, flags, files, hashes],
                                     sort_keys=True).encode()).hexdigest()[:24]
    cache.mkdir(parents=True, exist_ok=True)
    destination = cache / key
    archive = destination / library

    def verified():
        if hashlib.sha256(archive.read_bytes()).hexdigest() != (destination / "sha256").read_text():
            raise RuntimeError(f"Damaged build cache: {destination}")
        return archive, flags

    if destination.is_dir():
        return verified()
    folder = Path(tempfile.mkdtemp(prefix="cpu-", dir=cache))

    def compile_unit(filename):
        obj = folder / (filename.replace("/", "_") + ".o")
        run([cxx, *flags, "-c", source_dir + filename, "-o", obj], root)
        return obj

    with ThreadPoolExecutor(jobs) as pool:
        objects = list(pool.map(compile_unit, files))
    run([ar, "rcs", folder / archive.name, *objects], root)
    checksum = hashlib.sha256((folder / archive.name).read_bytes()).hexdigest()
    (folder / "sha256").write_text(checksum, encoding="ascii")
    try:
        folder.rename(destination)
    except OSError:
        # A concurrent build can have published the same complete cache entry.
        if not destination.is_dir():
            raise
    return verified()
