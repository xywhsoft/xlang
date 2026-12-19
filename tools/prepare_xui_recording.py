"""Build a disposable XUI recording package from a matching XGE build.

Input packages must already have been staged with stage_xge3_packages.py or
stage_xge3_static_packages.py. Only the new output tree is instrumented.
This is a white-box test dependency, never an SDK or a distribution input.
"""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
API = ROOT / "test/cases/xui_recording_api.c"


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def response(path):
    return [json.loads(row) for row in path.read_text(encoding="utf-8").splitlines() if row.strip()]


def prepare(native, build, packages, output):
    if output.exists() or output.is_relative_to(ROOT / "release") or output.is_relative_to(packages):
        raise ValueError("Use a fresh output directory outside the input and release trees")
    report = json.loads((build / "build-report.json").read_text(encoding="utf-8"))
    if Path(report["source_root"]).resolve() != native:
        raise ValueError("Engine object tree does not match native root")
    static = report["xrt_mode"] == "direct-external"
    if not static and report["xrt_mode"] != "host":
        raise ValueError("Expected a host-XRT or direct-XRT build")
    library = report["archive" if static else "runtime_image"]
    source = build / library
    relative = Path("_xge_native/native") / source.name
    if sha(source) != sha(packages / relative):
        raise ValueError("Wrong XGE image for this package set")
    suite = native / "tests/xui"
    spec = importlib.util.spec_from_file_location("xui_internal_tests", suite / "run_internal.py")
    runner = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(runner)
    flags = runner.recorder_flags()
    wrappers = [s for s in flags if s.startswith("-Wl,")]
    sources = [s for s in flags if s.endswith(".c")]
    names = re.findall(r"extern int original_(xui\w+)\(", API.read_text(encoding="utf-8"))
    if not wrappers or not names:
        raise ValueError("Missing recording hooks")
    commands = []

    def run(*args):
        commands.append(list(map(str, args)))
        subprocess.run(commands[-1], cwd=native, check=True)

    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        target = work / source.name
        # The public functions and XGE implementations live in one object.
        # Keep real entry points as fallbacks for all non-recording handles.
        original = work / "original.o"
        if static:
            objects = response(build / "archive.rsp")
        else:
            objects = response(build / "link.rsp")
            if objects[:2] != ["-shared", "-o"] or Path(objects[2]).name != source.name:
                raise ValueError("Unexpected host linker response")
            objects = [s for s in objects[3:] if not s.startswith("-Wl,--out-implib,")]
        index, = [i for i, item in enumerate(objects) if item.endswith("src_xui_core_xui_xge.c.o")]
        run("objcopy", *["--redefine-sym=" + n + "=original_" + n for n in names], objects[index], original)
        objects[index] = str(original)
        for path in [API, *map(Path, sources)]:
            obj = work / (path.name + ".o")
            run("gcc", *report["flags"], "-I.", "-c", path, "-o", obj)
            objects.append(str(obj))
        # Keep long paths out of the Windows process command line.
        rsp = work / "record.rsp"
        if static:
            ui = [o for o in objects if "src_xui_" in Path(o).name or Path(o).parent == work]
            rest = [o for o in objects if o not in ui]
            # Bound each COFF object's section count for MinGW and TCC.
            chunks = []
            for i in range(0, len(ui), 24):
                rsp.write_text("\n".join(map(json.dumps, ui[i:i+24])), encoding="utf-8")
                part = work / f"record-{i}.o"
                run("gcc", "-nostdlib", "-r", *wrappers, "@" + str(rsp), "-o", part)
                chunks.append(part)
            run("ar", "rcs", target, *chunks, *rest)
        else:
            if source.suffix == ".dll":
                exports = work / "record.def"
                exports.write_text("EXPORTS\n  xuiTestRecorderInit\n  xuiTestCreate\n"
                                   "  xuiTestContextHooks\n  xuiTestGroupHooks\n"
                                   "  xuiInternalFontGroup\n  xuiFontCreateOwned\n"
                                   "  xuiSurfaceCreateOwned\n  xuiDrawCreateOwnedEx\n"
                                   "  xuiInternalGroupReleaseChecked\n  xuiTestGroupCreate\n"
                                   "  xuiTestGroupContext\n"
                                   "  xuiInternalSurfaceGroup\n", encoding="ascii")
                objects.append(str(exports))
            rsp.write_text("\n".join(map(json.dumps, objects)), encoding="utf-8")
            run("gcc", "-shared", "-o", target, *wrappers, "@" + str(rsp))
        shutil.copytree(packages, output)
        shutil.copyfile(target, output / relative)
    evidence = dict(testOnly=True, source=sha(source), instrumented=sha(output / relative),
                    inputs={str(p): sha(p) for p in [API, Path(__file__), suite / "xui_test_recorder.h",
                            suite / "run_internal.py", build / "build-report.json", *map(Path, sources)]},
                    commands=commands)
    (output / "xui-test-only.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("native-root", "engine-build", "packages", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    args = parser.parse_args()
    prepare(*(v.resolve() for v in (args.native_root, args.engine_build, args.packages, args.out)))


if __name__ == "__main__":
    main()
