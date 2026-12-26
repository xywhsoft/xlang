"""Build the pinned Faiss CPU archive with GCC, independently of the xlang wrapper."""
import os
import re

from build_native_archive import build_archive

WINDOWS = os.name == "nt"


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
    return build_archive(root, cache, cxx, flags, sources(root), "libfaiss.a", jobs, "faiss/")
