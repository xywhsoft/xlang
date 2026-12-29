"""复验 M2 原始正例；保留阶段结果，不把已知失败改成门禁成功。"""

import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


# 有多个既有顶层用例的包保留原测试集合，不用一个近似的最小源代替。
TARGETS = {
    "blake2": ("global_lifecycle",),
    "blake3": ("aot_global_hasher_repro",),
    "brotli": ("top_level",),
    "bz2": ("top_level",),
    "consistent_hash": ("boundaries", "allocations", "layout"),
    "cuckoo": ("global_valid_only", "global_lifetime"),
    "daemon": ("top_level",),
    "dotenv": ("top_level",),
    "gzip": ("top_level",),
    "hyperloglog": ("boundaries", "named_type", "allocations"),
    "lru": ("boundaries",),
    "lz4": ("top_level",),
    "lzma": ("top_level",),
    "miniz": ("top_level",),
    "progress": ("top_level",),
    "roaring": ("top_level",),
    "rtree": ("allocations",),
    "sharedmem": ("global_teardown_repro",),
    "skiplist": ("allocations",),
    "snappy": ("top_level",),
    "tabulate": ("boundaries", "allocations"),
    "trie": ("top_level",),
    "watch": ("top_level",),
    "xxhash": ("top_level",),
    "zip": ("global_lifecycle",),
    "zstd": ("top_level",),
}

CONTROL_PACKAGES = {
    "csv": ("global_lifecycle",),
    "progress": ("local_top_level_control",),
    "roaring": ("local_top_level_control",),
    "sharedmem": ("local_teardown_control",),
    "trie": ("local_top_level_control",),
}
NATIVE_DEPENDENCIES = {"_bzip2", "_libzip", "_zlib"}
BLOCKER_ROOT = Path("dev/extlib_blockers")
EXISTING_PROBES = {
    "blake2_local_lifecycle_control": "local",
    "native_class_import_aot_fini_control": "import",
    "native_class_local_aot_fini_control": "local",
    "global_native_class_aot_fini": "minimal-global",
    "lru_global_native_scope": "minimal-global",
    "lru_local_native_scope": "local",
    "rtree_global_native_aot_fini": "minimal-global",
    "skiplist_aot_top_level": "minimal-global",
    "tabulate_aot_top_level": "minimal-global",
}
STATE_ERROR = "uncaught xlang error: RuntimeError: operation is not valid in the current state"


def sha256(path):
    with path.open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def frozen_inputs(root, release, cases, host):
    files = set(host)
    files.update(root / source for _, _, source in cases)
    for directory in (release / "extlibs", release / "include", release / "static"):
        files.update(path for path in directory.rglob("*") if path.is_file())
    return {path.relative_to(root).as_posix(): sha256(path) for path in sorted(files)}


def run(command, root, env, timeout):
    options = {"creationflags": subprocess.CREATE_NO_WINDOW} if os.name == "nt" else {}
    start = time.monotonic()
    result = {"command": [str(part) for part in command], "exit": None, "stdout": "", "stderr": ""}
    try:
        stage = subprocess.run(command, cwd=root, env=env, capture_output=True,
                               timeout=timeout, **options)
        result.update(exit=stage.returncode, stdout=stage.stdout.decode("utf-8", "replace"),
                      stderr=stage.stderr.decode("utf-8", "replace"))
    except subprocess.TimeoutExpired as error:
        result.update(timeout=True, stdout=(error.stdout or b"").decode("utf-8", "replace"),
                      stderr=(error.stderr or b"").decode("utf-8", "replace"))
    except OSError as error:
        result.update(launch_error=str(error))
    result["elapsed_ms"] = round((time.monotonic() - start) * 1000)
    return result


def exercise(root, work, xl, env, name, role, source):
    target = work / (name + (".exe" if os.name == "nt" else ""))
    jit = run([xl, "run", source], root, env, 60)
    build = run([xl, "build", source, "-o", target], root, env, 120)
    aot = run([target], root, env, 60) if build["exit"] == 0 else None
    parity = aot is not None and jit["stdout"].splitlines() == aot["stdout"].splitlines()
    if jit["exit"] != 0:
        status = "jit-failure"
    elif aot is None:
        status = "build-failure"
    elif aot["exit"] == 0:
        status = "clean-exit"
    elif aot["exit"] == 1 and parity and aot["stderr"].strip() == STATE_ERROR:
        status = "known-retirement-error"
    else:
        status = "other-aot-failure"
    return {"case": name, "role": role, "source": source.as_posix(), "status": status,
            "stdout_matches": parity, "jit": jit, "build": build, "aot": aot}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--packages", action="store_true", help="列出隔离测试所需的包")
    parser.add_argument("--root", type=Path, help="当前平台的隔离发布目录所在根目录")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--case", action="append", default=[], help="只运行指定的用例名；可重复")
    args = parser.parse_args()
    if args.packages:
        print("\n".join(sorted(TARGETS.keys() | CONTROL_PACKAGES.keys() | NATIVE_DEPENDENCIES)))
        return 0
    if args.root is None or args.output is None:
        parser.error("--root and --output are required")
    root = args.root.resolve()
    output = args.output.resolve()
    platform = "win_x64" if os.name == "nt" else "linux_x64"
    rel = Path("release") / platform
    release = root / rel
    host_names = ("xl.exe", "xl.dll", "xlc.dll") if os.name == "nt" else ("xl", "libxl.so", "libxlc.so")
    host = [release / name for name in host_names]
    cases = [(f"{name}-{file}", role, rel / "extlibs" / name / "test" / (file + ".xl"))
             for role, group in (("package-global", TARGETS), ("control", CONTROL_PACKAGES))
             for name, tests in group.items() for file in tests]
    cases.extend((stem, role, BLOCKER_ROOT / (stem + ".xl")) for stem, role in EXISTING_PROBES.items())
    if args.case:
        missing = set(args.case) - {name for name, _, _ in cases}
        if missing:
            parser.error(f"unknown cases: {', '.join(sorted(missing))}")
        cases = [case for case in cases if case[0] in args.case]
    output.parent.mkdir(parents=True, exist_ok=True)
    before = frozen_inputs(root, release, cases, host)
    results = []
    for name, role, source in cases:
        # 每个用例独占临时目录，退出时连同编译器产生的中间文件一起回收。
        with tempfile.TemporaryDirectory(prefix="retirement-", dir=output.parent) as work:
            env = dict(os.environ, XLANG_PACKAGE_PATH=str(release / "extlibs"),
                       TMPDIR=work, TEMP=work, TMP=work)
            result = exercise(root, Path(work), host[0], env, name, role, source)
        results.append(result)
        print(f"{name}: {result['status']}", flush=True)
    after = frozen_inputs(root, release, cases, host)
    report = {"platform": platform, "inputs": before, "inputs_unchanged": before == after,
              "target_package_count": len({source.parts[3] for _, role, source in cases if role == "package-global"}),
              "counts": dict(Counter(r["status"] for r in results)),
              "cases": results}
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    controls = [row for row in results if row["role"] in {"control", "import", "local"}]
    control_failure = any(row["status"] != "clean-exit" or not row["stdout_matches"] for row in controls)
    if before != after or control_failure:
        return 2
    return int(any(row["status"] != "clean-exit" for row in results))


if __name__ == "__main__":
    sys.exit(main())
