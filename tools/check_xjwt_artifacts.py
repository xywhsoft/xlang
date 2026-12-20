"""Exercise a staged xjwt source or native package in real artifact builds."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from check_xjwt import PACKAGE, dynamic_image, prepare_dynamic_deployment, run, sha256
from xrt_native_archive import native_archive


SHARED_HOST = """\
import _ctypes
import ctypes
import os
import sys

lib = ctypes.CDLL(sys.argv[1])
lib.xl_script_module_init.argtypes = [ctypes.c_void_p]
lib.xl_script_module_init.restype = ctypes.c_int
lib.xjwt_delivery_check.restype = ctypes.c_int
assert lib.xl_script_module_init(None) == 1
assert lib.xjwt_delivery_check() == 0 and lib.xjwt_delivery_check() == 0
assert lib.xl_script_module_unit_checked() == 1
if os.name == "nt":
    assert lib.xl_script_runtime_retire_checked() == 1
    _ctypes.FreeLibrary(lib._handle)
else:
    _ctypes.dlclose(lib._handle)
"""


def verify(xl, out, dynamic=False, timeout=120):
    installed = xl.parent / "extlibs/xjwt"
    manifest = json.loads((installed / "xlang.package.json").read_text(encoding="utf-8"))
    default_env = dict(os.environ)
    default_env.pop("XLANG_PACKAGE_PATH", None)
    out.mkdir(parents=True, exist_ok=False)
    run_command = partial(run, timeout=timeout)

    windows = os.name == "nt"
    entry = PACKAGE / "test/ffi_export.xl"
    shared = out / ("xjwt-consumer.dll" if windows else "xjwt-consumer.so")
    if dynamic:
        image = dynamic_image(installed)
        report = out / "shared-inputs.json"
        run_command([xl, "build", entry, "--shared", "--native-linkage", "dynamic", "-o", shared,
                     "--input-report", report], out, default_env)
        inputs = json.loads(report.read_bytes())
        files = {Path(item["path"]).resolve() for item in inputs["files"]}
        if not inputs["complete"] or image not in files or (installed / "native/xjwt.c").resolve() in files:
            raise ValueError("the shared xlang consumer did not link the hosted xjwt library")
        host_env, imports = prepare_dynamic_deployment(shared, image, out, default_env, run_command)
        run_command([sys.executable, "-B", "-c", SHARED_HOST, shared], out, host_env)
        print("hosted xjwt shared consumer: initialized, called twice, and unloaded from a native host")
        return {
            "compilerSha256": sha256(xl),
            "nativeImageSha256": sha256(image),
            "sharedConsumerSha256": sha256(shared),
            "sharedInputReportSha256": sha256(report),
            "nativeImports": imports,
        }

    run_command([xl, "build", entry, "--shared", "-o", shared], out, default_env)
    run_command([sys.executable, "-B", "-c", SHARED_HOST, shared], out, default_env)
    print("shared xlang consumer: initialized, called and retired from a native host")

    archive_root = out / "archive-packages"
    archive_package = archive_root / "xjwt"
    shutil.copytree(installed, archive_package, ignore=shutil.ignore_patterns("native"))
    native = archive_package / "native"
    native.mkdir()
    objects = []
    modules = [f"-D{module}" for module in manifest["artifact"]["xrtModules"]]
    for source in manifest["artifact"].pop("cSources"):
        obj = out / (Path(source).stem + ".o")
        flags = ["-ffunction-sections", "-fdata-sections"]
        if not windows:
            flags.append("-fPIC")
        run_command(["gcc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *flags, *modules,
                     "-I", xl.parent / "include", "-I", installed / "include",
                     "-c", installed / source, "-o", obj], out, default_env)
        objects.append(obj)
    archive = native / "libxjwt_native.a"
    native_archive(out, default_env, archive, *objects)
    manifest["links"] = [archive.relative_to(archive_package).as_posix()]
    manifest["native"] = {"linkage": "static", "version": manifest["version"]}
    archive_manifest = archive_package / "xlang.package.json"
    archive_manifest.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

    consumer = out / "archive_consumer.xl"
    source = entry.read_text(encoding="utf-8") + "\nfunc main(...) as int\n    return int(roundTrip())\nend\n"
    consumer.write_text(source, encoding="utf-8")
    executable = out / ("archive-consumer.exe" if windows else "archive-consumer")
    report = out / "archive-inputs.json"
    archive_env = dict(default_env, XLANG_PACKAGE_PATH=str(archive_root))
    run_command([xl, "build", consumer, "--native-linkage", "static", "-o", executable,
                 "--input-report", report], out, archive_env)
    inputs = json.loads(report.read_text(encoding="utf-8"))
    files = {Path(item["path"]).resolve() for item in inputs["files"]}
    if not inputs["complete"] or archive not in files or archive_manifest not in files:
        raise ValueError("the AOT consumer did not link the xjwt archive variant")
    if any((installed / source).resolve() in files for source in
           ("native/xjwt.c", "native/resources.c", "native/results.c")):
        raise ValueError("the AOT consumer compiled installed xjwt sources")
    run_command([executable], out, default_env)
    print("native xjwt archive: selected and linked by the standalone consumer")

    return {
        "compilerSha256": sha256(xl),
        "sourceManifestSha256": sha256(installed / "xlang.package.json"),
        "sharedConsumerSha256": sha256(shared),
        "archiveSha256": sha256(archive),
        "archiveVariantManifestSha256": sha256(archive_manifest),
        "archiveInputReportSha256": sha256(report),
        "standaloneConsumerSha256": sha256(executable),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="compiler with the staged xjwt package")
    parser.add_argument("--out", type=Path, required=True, help="new artifact verification directory")
    parser.add_argument("--dynamic-package", action="store_true", help="verify a shared consumer of the hosted DLL/DSO")
    parser.add_argument("--timeout", type=int, default=120, help="maximum seconds per compiler or test command")
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    try:
        out = args.out.resolve()
        result = verify(args.xl.resolve(), out, args.dynamic_package, args.timeout)
        (out / "artifacts.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(out / "artifacts.json")
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xjwt artifact verification failed: {error}\n")


if __name__ == "__main__":
    main()
