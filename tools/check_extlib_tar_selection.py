"""Run the TAR name-selection gate on a fixed Windows or Linux runtime."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess


GOLDEN = "selected alpha.txt and \u6837\u4f8b.txt\n"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check(root, runtime, out, baseline):
    windows = os.name == "nt"
    executable = ".exe" if windows else ""
    launcher = "xl.exe" if windows else "xl"
    binaries = (launcher, "xl.dll", "xlc.dll") if windows else (launcher, "libxl.so", "libxlc.so")
    xl = runtime / launcher
    package = runtime / "extlibs/tar"
    xrt = root / "lib/xrt/xrt.h"
    gcc = Path(shutil.which("gcc")).resolve()
    repro = root / "dev/extlib_blockers/tar_selected_names_projection.xl"
    inputs = {Path(__file__).resolve(), gcc, xrt, repro}
    for instance in (runtime, baseline):
        if instance is None:
            continue
        inputs.update(instance / binary for binary in binaries)
        for name in ("tar", "gzip", "bz2", "lzma", "_bzip2"):
            folder = instance / "extlibs" / name
            assert (folder / "xlang.package.json").is_file(), folder
            inputs.update(path for path in folder.rglob("*") if path.is_file())
    report = {"passed": False, "checks": [], "allocations": {},
              "inputs": {str(path): digest(path) for path in sorted(inputs)}}
    out.mkdir(parents=True, exist_ok=False)
    scratch = out / "scratch"
    scratch.mkdir()
    env = {key: value for key, value in os.environ.items()
           if not key.startswith("XL6_") and key != "XLANG_PACKAGE_PATH"}
    env.update(TEMP=str(scratch), TMP=str(scratch), TMPDIR=str(scratch),
               ASAN_OPTIONS="detect_leaks=1:halt_on_error=1",
               UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
    proof = out / "results.json"

    def save():
        proof.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    def run(name, program, *args, cwd=runtime):
        command = list(map(str, (program, *args)))
        result = subprocess.run(command, cwd=cwd, env=env, capture_output=True,
                                text=True, encoding="utf-8", errors="replace", timeout=180)
        report["checks"].append({"name": name, "argv": command, "exitCode": result.returncode,
                                 "stdout": result.stdout, "stderr": result.stderr})
        save()
        print(name, result.returncode, flush=True)
        assert result.returncode == 0 and not result.stderr, (name, result.stderr, result.stdout)
        return result.stdout

    def both(name, source, *extra):
        jit = run(name + "-jit", xl, "run", source, *extra)
        program = out / (name + executable)
        run(name + "-build", xl, "build", source, *extra, "-o", program)
        aot = run(name + "-aot", program)
        assert jit == aot, (name, jit, aot)
        return jit

    def allocations(result):
        match = re.fullmatch(r"select 64 names XRT allocations: (\d+)\n"
                             r"TAR projection allocation failure: PASS\n", result)
        assert match and int(match[1]) > 0, result
        return int(match[1])

    try:
        generated = out / "select.c"
        run("cgen", xl, "cgen", repro, "--emit", generated)
        code = generated.read_text(encoding="utf-8-sig")
        assert "xl6ForeignDataSnapshotV1" not in code
        assert "native Array span length ABI" in code
        assert ("XLIR_NATIVE_IS_FUNCTION(&xtar_reader_extract_name_views, "
                "bool (*)(void*, const char*, bool, const xstrview*, size_t))") in code
        assert "native_array_slice.Data" in code and "native_array_slice.Size" in code
        both("original-projection", repro)
        cases = package / "test"
        assert "tar boundaries: ok\n" in both("boundaries", cases / "boundaries.xl")
        assert both("select-xlang", package / "examples/select.xl") == GOLDEN
        example = package / "examples/select_c.c"
        assert both("select-c", example) == GOLDEN
        runtime_obj = out / "xrt.o"
        gcc_example = out / ("select-gcc" + executable)
        flags = ["-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-I" + str(xrt.parent)]
        if windows:
            system = ["-lws2_32", "-lbcrypt", "-lshlwapi"]
        else:
            flags += ["-D_DEFAULT_SOURCE", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-fno-pie"]
            system = ["-fsanitize=address,undefined", "-no-pie", "-pthread", "-ldl", "-lm"]
        run("gcc-runtime", gcc, *flags, "-c", cases / "runtime.c", "-o", runtime_obj)
        run("gcc-select", gcc, *flags, example, runtime_obj, *system, "-o", gcc_example)
        assert run("gcc-example", gcc_example) == GOLDEN

        # The same source bytes run against both packages, without another adjacent package root.
        source = scratch / "allocation_probe.xl"
        probe = scratch / "selection_heap.c"
        shutil.copy2(cases / "selection.xl", source)
        shutil.copy2(cases / "selection_heap.c", probe)
        report["allocations"]["candidate"] = allocations(both("allocation-probe", source, probe))
        if baseline is not None:
            count = allocations(run("baseline-allocation-probe", baseline / launcher, "run", source, probe,
                                    cwd=baseline))
            report["allocations"]["baseline"] = count
            assert count > report["allocations"]["candidate"]
        assert all(digest(Path(path)) == sha for path, sha in report["inputs"].items())
        report["passed"] = True
    finally:
        save()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("root", "runtime", "out", "baseline"):
        parser.add_argument("--" + name, required=name != "baseline", type=lambda path: Path(path).resolve())
    args = parser.parse_args()
    check(args.root, args.runtime, args.out, args.baseline)
