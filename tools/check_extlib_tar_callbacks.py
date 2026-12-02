"""Qualify typed TAR callbacks against fixed Windows or Linux artifacts."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

from check_extlib_tar_selection import digest


GOLDEN = "selected keep.txt\ncancelled after keep.txt\n"


def check(root, runtime, baseline, out):
    win = os.name == "nt"
    xl_name = "xl.exe" if win else "xl"
    ext = ".exe" if win else ""
    libs = ("xl.dll", "xlc.dll") if win else ("libxl.so", "libxlc.so")
    package = runtime / "extlibs/tar"
    xl = runtime / xl_name
    cases = package / "test"
    gcc = Path(shutil.which("gcc")).resolve()
    header = root / "lib/xrt/xrt.h"
    repro = root / "dev/extlib_blockers/tar_selected_names_projection.xl"
    paths = {Path(__file__).resolve(), Path(__file__).with_name("check_extlib_tar_selection.py").resolve(),
             gcc, header, repro}
    for location in (runtime, baseline):
        paths.update(location / file for file in (xl_name, *libs))
        for name in ("tar", "gzip", "bz2", "lzma", "_bzip2"):
            folder = location / "extlibs" / name
            assert (folder / "xlang.package.json").is_file()
            paths.update(file for file in folder.rglob("*") if file.is_file())
    report = {"passed": False, "checks": [], "inputs": {str(p): digest(p) for p in sorted(paths)}}
    out.mkdir(parents=True, exist_ok=False)
    tmp = out / "tmp"
    tmp.mkdir()
    env = {key: value for key, value in os.environ.items()
           if not key.startswith("XL6_") and key != "XLANG_PACKAGE_PATH"}
    env.update(TEMP=str(tmp), TMP=str(tmp), TMPDIR=str(tmp),
               ASAN_OPTIONS="detect_leaks=1:halt_on_error=1",
               UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")

    def save():
        (out / "results.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    def run(label, *args, cwd=runtime, expected=0):
        argv = list(map(str, args))
        p = subprocess.run(argv, cwd=cwd, env=env, capture_output=True, text=True,
                           encoding="utf-8", errors="replace", timeout=180)
        report["checks"].append({"name": label, "argv": argv, "exit": p.returncode,
                                 "stdout": p.stdout, "stderr": p.stderr})
        save()
        print(label, p.returncode, flush=True)
        assert p.returncode == expected, (label, p.stdout, p.stderr)
        return p

    def both(label, source, *extra):
        jit = run(label + "-jit", xl, "run", source, *extra)
        exe = out / (label + ext)
        run(label + "-build", xl, "build", source, *extra, "-o", exe)
        aot = run(label + "-aot", exe)
        assert jit.stdout == aot.stdout and not aot.stderr, (label, jit.stdout, aot.stdout, aot.stderr)
        return jit.stdout

    def allocations(output):
        match = re.fullmatch(r"32 selector calls: (\d+) XRT allocations\n", output)
        assert match, output
        return int(match[1])

    try:
        emitted = out / "callbacks.c"
        run("cgen", xl, "cgen", cases / "test_tar.xl", "--emit", emitted)
        code = emitted.read_text(encoding="utf-8-sig")
        for operation in ("where", "progress"):
            assert f"XLIR_NATIVE_IS_FUNCTION(&xtar_reader_extract_{operation}" in code
            assert f"bool native_status = xtar_reader_extract_{operation}(" in code
        assert "xrtValueInvoke(" not in (package / "tar_native.c").read_text(encoding="utf-8-sig")
        negative = run("wrong-signature-rejected", xl, "check", cases / "callback_wrong_signature.xl", expected=1)
        assert "extractWhere" in negative.stderr and "no matching callable" in negative.stderr
        assert both("integration", cases / "test_tar.xl") == "test_tar.xl: PASS\n"
        assert both("dynamic-invalid", cases / "callback_dynamic_invalid.xl") == (
            "dynamic callback mismatch checked before extraction\n")
        assert both("old-selection", repro) == ""
        assert both("xlang-example", package / "examples/callback.xl") == GOLDEN
        example = package / "examples/callback_c.c"
        assert both("c-example", example) == GOLDEN
        flags = ["-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(header.parent)]
        if win:
            link = ["-lws2_32", "-lbcrypt", "-lshlwapi"]
        else:
            flags += ["-D_DEFAULT_SOURCE", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-fno-pie"]
            link = ["-fsanitize=address,undefined", "-no-pie", "-pthread", "-ldl", "-lm"]
        modules = json.loads((package / "xlang.package.json").read_text())["artifact"]["xrtModules"]
        run("strict-native", gcc, *flags, *("-D" + mod for mod in modules),
            "-fsyntax-only", package / "tar_native.c")
        c_program = out / ("strict-c-example" + ext)
        run("gcc-example-build", gcc, *flags, example, cases / "runtime.c", *link, "-o", c_program)
        assert run("gcc-example", c_program).stdout == GOLDEN

        sample = cases / "callback_cost.xl"
        helper = cases / "selection_heap.c"
        candidate = allocations(both("cost", sample, helper))
        source = sample.read_text(encoding="utf-8")
        # Adapt only the old ABI. Keep one-time XCall allocation outside the measured call.
        original = source.replace("        tar.open(archive).extractWhere(output, select)",
                                  "        var callback = xcall(select)\n"
                                  "        tar.open(archive).extractWhere(output, callback)")
        original = original.replace("reader.extractWhere(output, select)", "reader.extractWhere(output, callback)")
        assert original != source
        fixture = tmp / "old_callback.xl"
        fixture.write_text(original, encoding="utf-8")
        previous = allocations(run("old-cost", baseline / xl_name, "run", fixture, helper, cwd=baseline).stdout)
        report["allocations"] = {"old": previous, "typed": candidate}
        assert candidate < previous, report["allocations"]
        assert all(digest(Path(path)) == value for path, value in report["inputs"].items())
        report["passed"] = True
    finally:
        save()


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("root", "runtime", "baseline", "out"):
        p.add_argument("--" + name, required=True, type=lambda s: Path(s).resolve())
    a = p.parse_args()
    check(a.root, a.runtime, a.baseline, a.out)
