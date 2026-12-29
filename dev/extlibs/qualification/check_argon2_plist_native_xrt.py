"""针对单头 XRT 更新重验 Argon2 PHC 与 plist 的原生错误边界。"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True)
    parser.add_argument("--xrt", type=Path, required=True, help="待检的 xrt.h")
    parser.add_argument("--work-root", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="argon2-plist-native-", dir=args.work_root) as temp:
        check(args, Path(temp).resolve())


def check(args, work):
    windows = os.name == "nt"
    release = args.stage.resolve() / "release" / ("win_x64" if windows else "linux_x64")
    header = args.xrt.resolve()
    digest = hashlib.sha256(header.read_bytes()).hexdigest()
    print(f"XRT {digest}: {header}\nTemporary workspace: {work}", flush=True)
    flags = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-I", header.parent,
             "-I", release / "include"]
    links = ["-lm"]
    env = dict(os.environ, TMP=str(work), TEMP=str(work), TMPDIR=str(work))
    if windows:
        flags += ["-O2"]
        links += ["-lWs2_32", "-lAdvapi32", "-lIphlpapi"]
    else:
        flags += ["-O1", "-g", "-D_GNU_SOURCE", "-fno-omit-frame-pointer", "-fno-pie",
                  "-fsanitize=address,undefined", "-pthread"]
        links += ["-no-pie", "-fsanitize=address,undefined", "-pthread", "-ldl"]
        env.update(ASAN_OPTIONS="detect_leaks=1:halt_on_error=1",
                   UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
    cc = os.environ.get("CC", "gcc")

    def command(*argv, timeout=120):
        print("+", *(str(arg) for arg in argv), flush=True)
        subprocess.run(argv, check=True, env=env, timeout=timeout)

    command(cc, "--version")
    argon2 = release / "extlibs/argon2"
    plist = release / "extlibs/plist"
    sources = json.loads((argon2 / "xlang.package.json").read_text(encoding="utf-8-sig"))
    objects = []
    for index, relative in enumerate(sources["artifact"]["cSources"]):
        obj = work / f"argon2-{index}.o"
        warnings = ["-Wno-type-limits"] if relative.startswith("vendor/") else ["-Wmissing-prototypes"]
        command(cc, *flags, *warnings, "-c", argon2 / relative, "-o", obj)
        objects.append(obj)
    runtime = work / "scalar.o"
    command(cc, *flags, "-c", args.stage / "test/support/extlib_scalar_runtime.c", "-o", runtime)
    suffix = ".exe" if windows else ""
    phc = work / f"phc{suffix}"
    command(cc, *flags, "-DNDEBUG", argon2 / "test/test_argon2_phc.c", *objects, runtime, *links, "-o", phc)
    command(phc)
    runtime = work / "plist.o"
    command(cc, *flags, "-c", plist / "test/runtime.c", "-o", runtime)
    for name, arguments in [("binary_boundaries", [()]), ("cold_state", [("threads",), ("0", "0", work / "cold.plist")])]:
        executable = work / f"{name}{suffix}"
        command(cc, *flags, plist / f"test/test_{name}.c", runtime, *links, "-o", executable)
        for argv in arguments:
            command(executable, *argv)
    if hashlib.sha256(header.read_bytes()).hexdigest() != digest:
        raise RuntimeError("XRT input changed")
    print("Argon2 and plist native XRT diagnostics: PASS")


if __name__ == "__main__":
    main()
