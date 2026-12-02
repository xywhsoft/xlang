"""Run old/new linalg with an isolated copy of the selected release tools."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--runtime", type=Path, required=True)
    p.add_argument("--package", type=Path, required=True, help="Unpatched linalg package")
    p.add_argument("--work", type=Path, required=True, help="Parent of a new private evidence directory")
    p.add_argument("--receipt", type=Path, help="Also preserve the result outside the scratch filesystem")
    args = p.parse_args()
    here = Path(__file__).resolve().parent
    root = here.parents[3]
    runtime, package = args.runtime.resolve(), args.package.resolve()
    args.work.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="linalg-lerp-", dir=args.work.resolve()))
    print(f"Evidence: {work}", flush=True)
    windows = os.name == "nt"
    compiler = shutil.which(os.environ.get("CC", "gcc"))
    if not compiler:
        raise RuntimeError("GCC is required for this gate")
    suffix = ".exe" if windows else ""
    names = ("xl.exe", "xl.dll", "xlc.dll") if windows else ("xl", "libxl.so", "libxlc.so")
    for name in names:
        shutil.copy2(runtime / name, work / name)
    if (runtime / "include").is_dir():
        shutil.copytree(runtime / "include", work / "include")
    pkg = work / "extlibs/linalg"
    shutil.copytree(package, pkg)
    for group in ("examples", "test"):
        shutil.copytree(here / group, pkg / group, dirs_exist_ok=True)
    tmp = work / "tmp"
    tmp.mkdir()
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(pkg.parent), TEMP=str(tmp), TMP=str(tmp), TMPDIR=str(tmp),
               ASAN_OPTIONS="detect_leaks=1:halt_on_error=1", UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
    headers = work / "native-headers"
    headers.mkdir()
    xrt_header = root / "lib/xrt/xrt.h"
    shutil.copy2(xrt_header, headers / "xrt.h")
    flags = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-I" + str(headers)]
    flags += ["-O2"] if windows else ["-O1", "-g", "-D_GNU_SOURCE", "-pthread", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-fno-pie"]
    links = ["-lws2_32", "-ladvapi32", "-liphlpapi", "-lm"] if windows else ["-no-pie", "-lm", "-ldl"]
    xl = work / ("xl" + suffix)
    native = pkg / "linalg_native.c"
    xrt = work / "xrt.o"
    new_c = pkg / "test/lerp_extrapolation_c.c"
    new_xl = pkg / "test/lerp_extrapolation.xl"
    original = {str(runtime / name): digest(runtime / name) for name in names}
    original.update({str(path): digest(path) for path in sorted(package.rglob("*")) if path.is_file()})
    original.update({str(path): digest(path) for path in (xrt_header, Path(compiler))})
    original.update({str(path): digest(path) for path in sorted(here.rglob("*")) if path.is_file()})
    if digest(headers / "xrt.h") != original[str(xrt_header)]:
        raise RuntimeError("Staged XRT header differs from its source")
    report = dict(platform=os.name, work=str(work), original=original, phases=[], baselineSha256=digest(native))

    def run(label, command, expected=0, output=None):
        command = list(map(str, command))
        r = subprocess.run(command, cwd=work, env=env, capture_output=True, encoding="utf8", errors="replace", timeout=180)
        report["phases"].append(dict(name=label, command=command, exitCode=r.returncode, stdout=r.stdout, stderr=r.stderr))
        if r.returncode != expected or (output is not None and r.stdout != output):
            raise RuntimeError(f"{label}: exit {r.returncode}, expected {expected}\n{r.stdout}{r.stderr}")
        if expected == 0 and ("AddressSanitizer" in r.stderr or "runtime error:" in r.stderr):
            raise RuntimeError(f"{label}: {r.stderr}")
        print(f"{label}: exit {r.returncode}", flush=True)
        return r.stdout

    def compile_case(label, source, *objects, expected=0, output=None):
        exe = work / (label + suffix)
        run(label + "-compile", [compiler, *flags, source, *objects, *links, "-o", exe])
        return run(label, [exe], expected, output)

    try:
        run("gcc", [compiler, "--version"])
        cc1 = Path(run("cc1", [compiler, "-print-prog-name=cc1"]).strip())
        original[str(cc1)] = digest(cc1)
        run("xrt", [compiler, *flags, "-c", pkg / "test/xrt_runtime.c", "-o", xrt])
        old = compile_case("old-strict-C", new_c, native, xrt, expected=1)
        if "1202 cases" not in old or "0 failures" in old:
            raise RuntimeError("Baseline did not reach and fail the complete C matrix")
        run("old-direct-C", [xl, "run", new_c], 1, old)
        # Give git apply a local root even when work is nested inside a checkout.
        run("staging-root", ["git", "init", "--quiet"])
        run("apply-package-patch", ["git", "apply", "--directory=extlibs/linalg", here / "lerp.patch"])
        run("apply-package-notes", ["git", "apply", "--directory=extlibs/linalg", here / "package-notes.patch"])
        report["patchedSha256"] = digest(native)
        if report["patchedSha256"] == report["baselineSha256"]:
            raise RuntimeError("The package patch did not change the staged source")
        success = "linalg lerp: 1202 cases, 0 failures\n"
        compile_case("new-strict-C", new_c, native, xrt, output=success)
        compile_case("existing-C", pkg / "test/test_linalg.c", native, xrt)
        compile_case("existing-numeric-C", pkg / "test/numeric_edges_c.c", xrt)
        golden = (here / "examples/extrapolate.expected.txt").read_text(encoding="utf8")
        example_c = pkg / "examples/extrapolate_c.c"
        example_xl = pkg / "examples/extrapolate.xl"
        compile_case("example-strict-C", example_c, native, xrt, output=golden)
        for source, output in ((new_c, success), (new_xl, "linalg lerp XLang: PASS\n"), (example_c, golden), (example_xl, golden)):
            run(source.name + " JIT", [xl, "run", source], output=output)
            exe = work / (source.stem + suffix)
            run(source.name + " build", [xl, "build", source, "-o", exe])
            run(source.name + " AOT", [exe], output=output)
        for name in ("boundaries.xl", "allocations.xl", "numeric_edges.xl"):
            source = pkg / "test" / name
            output = run(name + " existing JIT", [xl, "run", source])
            exe = work / (source.stem + suffix)
            run(name + " existing build", [xl, "build", source, "-o", exe])
            run(name + " existing AOT", [exe], output=output)
        report["packageFiles"] = {str(path.relative_to(pkg).as_posix()): digest(path)
                                  for path in sorted(pkg.rglob("*")) if path.is_file()}
        report["passed"] = True
    finally:
        report["changedInputs"] = [path for path, sha in original.items() if not Path(path).is_file() or digest(Path(path)) != sha]
        result = json.dumps(report, ensure_ascii=False, indent=2) + "\n"
        (work / "result.json").write_text(result, encoding="utf8")
        if args.receipt:
            with args.receipt.open("x", encoding="utf8") as stream:
                stream.write(result)
        if report["changedInputs"]:
            raise RuntimeError("Input files changed during gate: " + repr(report["changedInputs"]))


if __name__ == "__main__":
    main()
