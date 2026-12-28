"""Build the pinned SentencePiece inference and training libraries and upstream reference CLIs."""
import os
import re

from build_native_archive import build_archive, run

WINDOWS = os.name == "nt"


def build_processor(root, cache, cxx, jobs=4):
    config = (root / "config.h.in").read_text(encoding="utf-8")
    config = config.replace("@PROJECT_VERSION@", "0.2.1").replace("@PROJECT_NAME@", "sentencepiece")
    (root / "config.h").write_text(config.replace("@INSTALL_DATADIR@", ""), encoding="utf-8")
    manifest = (root / "src/CMakeLists.txt").read_text(encoding="utf-8")
    block = manifest.split("set(SPM_SRCS\n", 1)[1].split("set(SPM_TRAIN_SRCS", 1)[0]
    files = ["src/" + filename for filename in re.findall(r"^  (\w+\.cc)$", block, re.M)]
    files += ["src/builtin_pb/sentencepiece.pb.cc", "src/builtin_pb/sentencepiece_model.pb.cc",
              "third_party/absl/flags/flag.cc"]
    files.extend(sorted(path.relative_to(root).as_posix()
                        for path in (root / "third_party/protobuf-lite").glob("*.cc")))
    if len(files) != 40:
        raise ValueError("Unexpected SentencePiece inference sources")
    flags = ["-std=c++17", "-O2", "-pthread", "-fPIC", "-D_USE_INTERNAL_STRING_VIEW",
             "-DHAVE_PTHREAD=1", "-DNOMINMAX", "-Wno-deprecated-declarations", "-I.",
             "-Isrc", "-Isrc/builtin_pb", "-Ithird_party", "-Ithird_party/protobuf-lite"]
    return build_archive(root, cache, cxx, flags, files, "libsentencepiece.a", jobs)


def build_trainer(root, cache, cxx, flags, jobs=3):
    manifest = (root / "src/CMakeLists.txt").read_text(encoding="utf-8")
    block = manifest.split("set(SPM_TRAIN_SRCS\n", 1)[1].split("set(SPM_TEST_SRCS", 1)[0]
    files = ["src/" + filename for filename in re.findall(r"^  (\w+\.cc)\)?$", block, re.M)]
    if len(files) != 10:
        raise ValueError("Unexpected SentencePiece trainer sources")
    archive, _ = build_archive(root, cache, cxx, flags, files, "libsentencepiece_train.a", jobs)
    return archive


def build_references(root, work, cxx, flags, archive):
    for action in ("encode", "decode"):
        output = work / (f"spm_{action}.exe" if WINDOWS else f"spm_{action}")
        run([cxx, *flags, "-s", f"src/spm_{action}_main.cc", archive,
             *(["-static"] if WINDOWS else []), "-o", output], root)
