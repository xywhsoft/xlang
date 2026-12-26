"""Build the pinned Faiss CPU archive with GCC, independently of the xlang wrapper."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

WINDOWS = os.name == "nt"


def run(args, cwd):
    result = subprocess.run(args, cwd=cwd, capture_output=True, encoding="utf-8",
                            errors="replace", timeout=480)
    if result.returncode:
        raise RuntimeError(f"{args} exited {result.returncode}\n{result.stderr}")
    return result.stdout.strip()


def sources(root):
    manifest = (root / "faiss/CMakeLists.txt").read_text(encoding="utf-8")
    block = manifest.split("set(FAISS_SRC\n", 1)[1].split("\n)", 1)[0]
    files = sorted(set(re.findall(r"^  ([\w/]+\.cpp)$", block, re.M)))
    if len(files) != 89:
        raise ValueError("Unexpected Faiss CPU source list")
    if not WINDOWS:
        files.append("invlists/OnDiskInvertedLists.cpp")
    return files


def build_cpu(root, cache, cxx, jobs=4):
    flags = ["-std=c++17", "-O2", "-fopenmp", "-fPIC", "-DFINTEGER=int",
             "-ffunction-sections", "-fdata-sections", "-I."]
    if WINDOWS:
        # Match the upstream Windows source list, which excludes OnDiskInvertedLists.
        hook = root / "faiss/invlists/InvertedListsIOHook.cpp"
        text = hook.read_text(encoding="utf-8")
        if text.count("#ifndef _MSC_VER") != 2:
            raise ValueError("Unexpected Faiss IO hook definitions")
        hook.write_text(text.replace("#ifndef _MSC_VER", "#ifndef _WIN32"),
                        encoding="utf-8", newline="\n")
        # MinGW uses the GNU compiler branch but requires the Windows allocator pair.
        flags += ["-Wa,-mbig-obj", "-include", "mingw_alloc.h"]
        (root / "mingw_alloc.h").write_text(
            "#include <faiss/impl/platform_macros.h>\n"
            "#include <malloc.h>\n#include <cerrno>\n"
            "#undef posix_memalign_free\n#define posix_memalign_free _aligned_free\n"
            "inline int posix_memalign(void **p, size_t align, size_t size) {\n"
            "    *p = _aligned_malloc(size, align);\n"
            "    return *p ? 0 : ENOMEM;\n}\n", encoding="ascii")
    files = sources(root)
    version = run([cxx, "-v", "--version"], root)
    target = run([cxx, "-dumpmachine"], root)
    ar = run([cxx, "-print-prog-name=ar"], root)
    hashes = {f.relative_to(root).as_posix(): hashlib.sha256(f.read_bytes()).hexdigest()
              for f in sorted(root.rglob("*")) if f.is_file()}
    key = hashlib.sha256(json.dumps([version, target, flags, files, hashes],
                                     sort_keys=True).encode()).hexdigest()[:24]
    cache.mkdir(parents=True, exist_ok=True)
    destination = cache / key
    archive = destination / "libfaiss.a"

    def verified():
        if hashlib.sha256(archive.read_bytes()).hexdigest() != (destination / "sha256").read_text():
            raise RuntimeError(f"Damaged build cache: {destination}")
        return archive, flags

    if destination.is_dir():
        return verified()
    folder = Path(tempfile.mkdtemp(prefix="cpu-", dir=cache))

    def compile_unit(filename):
        obj = folder / (filename.replace("/", "_") + ".o")
        run([cxx, *flags, "-c", "faiss/" + filename, "-o", obj], root)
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
