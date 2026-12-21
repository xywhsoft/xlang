"""Stage the private headers used by Clang from the same inputs as the VFS."""
import argparse
from pathlib import Path
from tempfile import NamedTemporaryFile

ROOT = Path(__file__).resolve().parents[1]


def headers(include):
    private = include / "__xl_compiler"
    runtime = include / "__xl_runtime"
    # xl6_xacme.c includes the resident provider directly. Keep its relative
    # includes private and independent of the selected package search path.
    for name in ("lib/xrt/xrt.h", "lib/bindings/xacme/native/xacme_impl.c",
                 "lib/bindings/xacme/upstream/host-features.h", "lib/bindings/xacme/upstream/host-wait.h",
                 "lib/bindings/xacme/upstream/xacme.h"):
        yield ROOT / name, private / name
    for folder in ("runtime", "api", "common", "backend", "compile", "preprocess"):
        for src in sorted((ROOT / "src" / folder).rglob("*")):
            if src.suffix not in (".h", ".inc"):
                continue
            yield src, private / src.relative_to(ROOT)
            if folder == "runtime" and src.suffix == ".h":
                yield src, runtime / src.name
    for name in ("xrt.h", "xruntime.h", "xruntime_features.h"):
        yield ROOT / "lib" / ("xrt" if name == "xrt.h" else "xruntime") / name, runtime / name
    for name in ("xrt_decl.h", "xruntime_decl.h", "xl_clock.h", "xl_runtime.h", "xl_extlib_abi.h"):
        yield include / name, runtime / name
    for src in include.glob("*.h"):
        if src.name.startswith(("xl", "xrt")) and not src.name.startswith("xl6_"):
            yield src, private / "include" / src.name
    yield ROOT / "src/api/xl_foreign_error.h", runtime / "xl_foreign_error.h"


def stage(include, check=False):
    changes = 0
    for src, dest in headers(include):
        data = src.read_bytes()
        if dest.is_file() and dest.read_bytes() == data:
            continue
        if check:
            raise ValueError(f"Clang SDK header out of date: {dest}")
        dest.parent.mkdir(parents=True, exist_ok=True)
        with NamedTemporaryFile(dir=dest.parent, delete=False) as tmp:
            tmp.write(data)
        path = Path(tmp.name)
        try:
            path.chmod(0o644)
            path.replace(dest)
        finally:
            path.unlink(missing_ok=True)
        changes += 1
    return changes


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("include", type=Path)
    p.add_argument("--check", action="store_true")
    args = p.parse_args()
    print(f"Clang SDK headers updated: {stage(args.include, args.check)}")
