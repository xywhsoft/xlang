"""Measure the resident XACME implementation in isolated, offline xlang programs.

The normal compiler produces a standalone program and saves its generated C.
Link that same C with a separately profiled resident component and compare both
outputs with the lesson's expected output. Keep these counters separate from
the JIT shared-library runs in check_xrt_calls.py.
"""

import argparse
import os
from pathlib import Path
import shutil
import subprocess

from check_xacme import ROOT, SOURCE_PACKAGE, native_sources
from check_xacme_offline import CASES, verify_package
from check_xrt_calls import collect_hits
from check_xrt_examples import stage_toolchain
from check_xrt_package_inputs import digest, member, read
from stage_xrt_distribution import save
from xrt_gcov import compile_flags


RESIDENT = "src/runtime/xl6_xacme.c"
# The resident provider closure is in check_xacme. Generated standalone
# entry points additionally link the following language value and owner code.
ENTRY_SOURCES = """
array_erased array_future_admission array_graph array_primitive_admission
array_reference_admission array_reference_value array_value_read callback_failure
code_finalizer collection_count collection_count_all dict dict_graph dict_value_index dynamic_fields environment
error_text error_value integer_convert integer_text_convert list list_graph list_value_read native_leaf_value
ownership_domain_cell ownership_domain_class ownership_domain_closure
ownership_domain_code_lease ownership_domain_detached_work ownership_domain_dict
ownership_domain_dynamic_fields ownership_domain_error_value
ownership_domain_execution_failures ownership_domain_execution_net_engine
ownership_domain_execution_source ownership_domain_list ownership_domain_sequence
ownership_domain_sequence_future ownership_domain_set ownership_plan sequence
set set_graph set_key_policy slot static_module string_type string_value
value_admission value_copy_collections value_index_read value_index_write value_named_read value_named_write
value_object_fields value_text
""".split()
PROGRAMS = {
    **CASES,
    "test/basic.xl": "xacme basic: registry\nxacme basic: builtin\nxacme basic: callback\nxacme basic ok",
    "test/provenance.xl": "xacme optional provenance and genuine IO failure ok",
    "test/retirement.xl": "xacme globals ready for retirement",
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def environment():
    return {k: v for k, v in os.environ.items()
            if not k.upper().startswith(("GCOV_", "XACME_", "XLANG_"))}


def sources():
    paths = [RESIDENT, *native_sources(), *(f"src/runtime/xl6_{s}.c" for s in ENTRY_SOURCES)]
    return list(dict.fromkeys(paths))


def command(folder, tag, args, timeout, *, cwd=None, env=None):
    proc = subprocess.run(args, cwd=cwd or folder, env=env or environment(),
                          timeout=timeout, capture_output=True)
    (folder / (tag + ".out")).write_bytes(proc.stdout)
    (folder / (tag + ".err")).write_bytes(proc.stderr)
    require(not proc.returncode, f"{folder}/{tag} failed ({proc.returncode}): {proc.stderr[-600:]!r}")
    return proc.stdout.decode("utf8", errors="replace"), proc.stderr.decode("utf8", errors="replace")


def generated_source(runtime, stdout, stderr):
    locations = [s.removeprefix("temporary files kept: ") for s in (stdout + "\n" + stderr).splitlines()
                 if s.startswith("temporary files kept: ")]
    require(len(locations) == 1, "expected one --save-temps directory")
    folder = Path(locations[0]).resolve()
    require(folder.is_relative_to(runtime / "tmp"), "generated module is outside this run's compiler directory")
    return member(folder, "module.c")


def compiler_flags(sdk):
    return ["gcc", "-std=c11", "-O0", "-DXL_STATIC_EMBED", "-ffunction-sections", "-fdata-sections",
            "-I", str(ROOT), "-I", str(sdk.parent), "-I", str(sdk), "-I", str(sdk / "__xl_runtime")]


def build_runtime(sdk, folder, timeout):
    folder.mkdir()
    for path in sources():
        stem = Path(path).stem
        extra = compile_flags(True) if path == RESIDENT else []
        obj = folder / (stem + ".o")
        require(not obj.exists(), f"duplicate runtime object name {stem}")
        command(folder, stem, [*compiler_flags(sdk), *extra, "-MMD", "-MF", obj.with_suffix(".d"),
                               "-c", path, "-o", obj], timeout, cwd=ROOT)
    return [folder / (Path(path).stem + ".o") for path in sources()]


def output(path, expected):
    stdout = path.with_suffix(".out").read_text(encoding="utf8").strip()
    require(stdout == expected and not path.with_suffix(".err").read_bytes(),
            f"unexpected program output in {path}")
    return stdout


def build_program(relative, expected, xl, package, sdk, objects, folder, timeout):
    folder.mkdir(parents=True)
    src = member(SOURCE_PACKAGE if relative.startswith("test/") else package, relative)
    suffix = ".exe" if os.name == "nt" else ""
    normal = folder / ("normal" + suffix)
    profiled = folder / ("profiled" + suffix)
    out, err = command(folder, "build", [xl, "build", src, "--save-temps", "-o", normal], timeout)
    module = generated_source(xl.parent, out, err)
    # Stores created by the two copies must not affect one another.
    command(folder, "normal", [normal], timeout,
            env=environment() | {"XACME_LANGUAGE_ROOT": str(folder / "normal-store")})
    output(folder / "normal", expected)
    obj = folder / "module.o"
    command(folder, "compile", [*compiler_flags(sdk), "-c", module, "-o", obj], timeout)
    libs = (["-lWs2_32", "-lAdvapi32", "-lIphlpapi", "-lBcrypt", "-lCrypt32", "-lUser32",
             "-lShell32", "-lOle32", "-lOleAut32", "-lm"] if os.name == "nt" else ["-lm", "-pthread", "-ldl"])
    command(folder, "link", ["gcc", "-Wl,--gc-sections", obj, *objects, *libs,
                             "--coverage", "-o", profiled], timeout)
    raw = folder / "raw"
    raw.mkdir()
    env = environment() | {"XACME_LANGUAGE_ROOT": str(folder / "measured-store"),
                           "GCOV_PREFIX": str(raw), "GCOV_PREFIX_STRIP": "100", "GCOV_EXIT_AT_ERROR": "1"}
    command(folder, "profiled", [profiled], timeout, env=env)
    output(folder / "profiled", expected)
    print(f"Passed {relative}", flush=True)


def toolchain_inputs(xl, sdk):
    verify_package(xl.parent / "extlibs/xacme")
    require(digest(xl.parent / "include/xrt.h") == digest(sdk / "xrt.h") == digest(ROOT / "lib/xrt/xrt.h"),
            "host, compiler and SDK xrt.h differ")
    files = [xl, *[xl.parent / path for path in (("xl.dll", "xlc.dll") if os.name == "nt"
                                                 else ("libxl.so", "libxlc.so"))]]
    return {p.name: digest(p) for p in files}


def inputs(xl, sdk):
    # Record the actual source snapshot, not just the upstream XRT revision.
    package = xl.parent / "extlibs/xacme"
    paths = {ROOT / item for item in sources()}
    paths.update(SOURCE_PACKAGE / k for k in PROGRAMS)
    paths.update([ROOT / "src/api/xl_foreign_error.c", Path(__file__).resolve(),
                  ROOT / "tools/check_xacme.py", ROOT / "tools/check_xacme_offline.py",
                  ROOT / "tools/check_xrt_calls.py", ROOT / "tools/xrt_gcov.py"])
    for name in ("src/runtime", "src/api", "src/common", "lib/xruntime", "lib/bindings/xacme"):
        paths.update(p for p in (ROOT / name).rglob("*") if p.suffix in (".h", ".inc", ".c", ".xl"))
    return dict(toolchain=toolchain_inputs(xl, sdk),
                programs=PROGRAMS,
                compilers={tool: digest(Path(shutil.which(tool))) for tool in ("gcc", "gcov")},
                sources={p.relative_to(ROOT).as_posix(): digest(p) for p in sorted(paths)},
                headers={p.relative_to(sdk).as_posix(): digest(p) for p in sorted(sdk.rglob("*.h"))},
                package={p.relative_to(package).as_posix(): digest(p) for p in sorted(package.rglob("*")) if p.is_file()})


def case_folder(out, key):
    return out / "cases" / Path(key).with_suffix("")


def counters(notes, objects, folder, names, timeout):
    raw = folder / "raw"
    require([p.name for p in raw.rglob("*.gcda")] == ["xl6_xacme.gcda"], f"unexpected profile in {folder}")
    data = collect_hits(notes, objects, raw, timeout)["xacme"]
    counts = data["calls"]
    require({k for k in counts if k.startswith("xrtAcme")} == names, "XACME counters differ from API map")
    return {key: counts[key] for key in sorted(names)}


def summarize(rows, names):
    hits = {}
    for key, row in rows.items():
        require(row.keys() == names and all(type(v) is int and v >= 0 for v in row.values()),
                f"incomplete or invalid XACME counters for {key}")
        for symbol, count in row.items():
            if count:
                hits.setdefault(symbol, {})[key] = count
    return dict(declared=len(names), observed=len(hits), zero=sorted(names - hits.keys()), hits=hits)


def replay(out, original, timeout):
    runtime = out / "runtime"
    objects = out / "objects"
    for key, h in original["toolchain"].items():
        require(digest(member(runtime, key)) == h, f"staged compiler changed: {key}")
    package = runtime / "extlibs/xacme"
    require(original["package"] == {p.relative_to(package).as_posix(): digest(p)
                                     for p in sorted(package.rglob("*")) if p.is_file()}, "staged package changed")
    mapping = read(package / "api-map.json")
    names = set(mapping["functions"])
    note = objects / "xl6_xacme.gcno"
    notes = {note.stem: dict(package="xacme", file=note.name, sha256=digest(note))}
    artifacts = {note, *(objects / (Path(path).stem + ".o") for path in sources())}
    rows = {}
    suffix = ".exe" if os.name == "nt" else ""
    for key, expected in PROGRAMS.items():
        folder = case_folder(out, key)
        generated = generated_source(runtime, (folder / "build.out").read_text(encoding="utf8"),
                                     (folder / "build.err").read_text(encoding="utf8"))
        artifacts.update([generated, folder / "module.o", folder / "raw/xl6_xacme.gcda"])
        for mode in ("normal", "profiled"):
            output(folder / mode, expected)
            artifacts.update([folder / (mode + ext) for ext in (suffix, ".out", ".err")])
        rows[key] = counters(notes, objects, folder, names, timeout)
    require(not list(objects.glob("*.gcda")), "counters escaped the per-program directory")
    return dict(scope="Offline generated C relinked with a profiled resident XACME. Includes internal calls.",
                revision=mapping["upstreamRevision"], inputsSha256=digest(out / "inputs.json"),
                artifacts={p.relative_to(out).as_posix(): digest(p) for p in sorted(artifacts)},
                cases=rows, summary=summarize(rows, names))


def check(xl, sdk, out, timeout, verify_only):
    require(timeout > 0 and not out.is_relative_to(xl.parent) and not out.is_relative_to(sdk)
            and not out.is_relative_to(SOURCE_PACKAGE), "use a separate output directory and a positive timeout")
    require(shutil.which("gcc") and shutil.which("gcov"), "GCC and gcov are required")
    original = inputs(xl, sdk)
    report = out / "report.json"
    if verify_only:
        require(read(out / "inputs.json") == original, "XACME input mismatch")
    else:
        out.mkdir(parents=True, exist_ok=False)
        save(out / "inputs.json", original)
        runtime = out / "runtime"
        stage_toolchain(xl, runtime)
        package = runtime / "extlibs/xacme"
        shutil.copytree(xl.parent / "extlibs/xacme", package)
        objects = build_runtime(sdk, out / "objects", timeout)
        for key, expected in PROGRAMS.items():
            build_program(key, expected, runtime / xl.name, package, sdk, objects, case_folder(out, key), timeout)
    result = replay(out, original, timeout)
    require(inputs(xl, sdk) == original, "XACME inputs changed during verification")
    if verify_only:
        require(result == read(report), "XACME artifacts or counters changed")
    else:
        save(report, result)
    return result["summary"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="CLI with installed extlibs/xacme")
    parser.add_argument("--sdk", type=Path, required=True, help="matching include directory with __xl_runtime")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=600)
    parser.add_argument("--verify-only", action="store_true", help="replay the original raw profiles")
    args = parser.parse_args()
    try:
        result = check(args.xl.resolve(), args.sdk.resolve(), args.out.resolve(), args.timeout, args.verify_only)
    except (OSError, ValueError, KeyError, subprocess.TimeoutExpired) as exc:
        parser.exit(1, f"XACME resident coverage failed: {exc}\n")
    print(f"{len(PROGRAMS)} programs, {result['observed']}/{result['declared']} XACME functions observed")


if __name__ == "__main__":
    main()
