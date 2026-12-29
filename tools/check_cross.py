"""Opt-in target matrix for a registered or bundled SDK."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import sys

ROOT = Path(__file__).resolve().parents[1]
WINDOWS = sys.platform == "win32"
NATIVE = "win_x64" if WINDOWS else "linux_x64"
TARGETS = {"win_x64": 0x8664, "linux_x64": 62, "android_arm64": 183}
EXAMPLE = ROOT / "test/cross/app.xlp"


def check_binary(path, target):
    data = path.read_bytes()
    if target == "win_x64":
        assert data[:2] == b"MZ"
        pe = struct.unpack_from("<I", data, 60)[0]
        assert data[pe:pe+4] == b"PE\0\0"
        machine = struct.unpack_from("<H", data, pe+4)[0]
    else:
        assert data[:6] == b"\x7fELF\x02\x01"
        machine = struct.unpack_from("<H", data, 18)[0]
        if target == "android_arm64":
            assert b"xl_android_main\0" in data and b"libc.so.6\0" not in data
    assert machine == TARGETS[target], (path, machine)


def check_many_objects(xl, work, options):
    # A small .xlp expands to >32K characters of absolute unitN.o paths.
    # Keep the command that launches xl short even when the checkout is deep.
    folder = work / ("目标文件 @ " + "x" * max(0, 135 - len(str(work))))
    folder.mkdir()
    files = [f"p{i}.c" for i in range(240)]
    for i, name in enumerate(files):
        body = f"extern int p{i+1}(void); int p{i}(void){{return p{i+1}()+1;}}"
        if i == len(files)-1:
            body = f"int p{i}(void){{return 1;}}"
        (work/name).write_text(body + "\n", encoding="ascii")
    project = work / "many.xlp"
    project.write_text(json.dumps({"format": "xlang-project-1", "kind": "exe",
                                   "entry": "many.xl", "cSources": files}), encoding="utf8")
    source = work / "many.xl"
    source.write_text('extern "p0" func first() as c_int\nprintln(first())\n', encoding="utf8")
    app = folder / ("many.exe" if WINDOWS else "many")
    common = ["build", project, *options, "-O0", "--object-cache", work/"cache"]
    xl(*common, "-o", app, timeout=2400)
    check_binary(app, NATIVE)
    assert subprocess.check_output([app], timeout=15).strip() == str(len(files)).encode()
    archive = folder / "many.a"
    source.write_text('extern "p0" func first() as c_int\n'
                      'export "sum_all" func total() as c_int\n    return first()\nend\n', encoding="utf8")
    xl(*common, "--static", "-o", archive, timeout=2400)
    data = archive.read_bytes()
    assert data.startswith(b"!<arch>\n") and f"unit{len(files)}.o/".encode() in data
    assert not list(folder.glob(".xl-clang-*"))
    print(f"{NATIVE} long object lists linked and archived", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, default=ROOT/"release"/NATIVE/("xl.exe" if WINDOWS else "xl"))
    parser.add_argument("--target", choices=TARGETS, action="append")
    parser.add_argument("--quick", action="store_true")
    parser.add_argument("--graphics", action="store_true", help="Require matching XGE and XUI SDKs")
    parser.add_argument("--bundled", action="store_true", help="Ignore host registrations and require the adjacent toolchains")
    parser.add_argument("--many-objects", action="store_true", help="Link and archive a large native project")
    args = parser.parse_args()
    if args.many_objects and args.target and NATIVE not in args.target:
        parser.error("--many-objects requires the host target")
    env = os.environ.copy()

    def xl(*command, fails=False, timeout=600):
        result = subprocess.run([args.xl.resolve(), *command], stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=timeout, env=env)
        output = result.stdout.decode("utf8", "replace")
        assert (result.returncode != 0) == fails, (command, result.returncode, output)
        return output

    (ROOT/"build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="clang 跨平台 ", dir=ROOT/"build") as tmp:
        work = Path(tmp)
        if args.bundled:
            env["XLANG_SDK_ROOT"] = str(work / "empty")
            for key in ("XLANG_CLANG", "ANDROID_NDK_HOME", "ANDROID_NDK_ROOT"):
                env.pop(key, None)
            if WINDOWS:
                system = os.environ["SystemRoot"]
                env["PATH"] = os.pathsep.join([str(Path(system) / "System32"), system])
        listing = xl("sdk", "list")
        print(listing, flush=True)
        if args.bundled:
            bundled = args.xl.resolve().parent / "toolchains"
            compiler = bundled / "llvm/bin" / ("clang.exe" if WINDOWS else "clang")
            for target in args.target or TARGETS:
                line = next(row for row in listing.splitlines() if row.startswith(target + " "))
                root = bundled / "targets" / target / "sysroot"
                assert line.split("  extlibs=",1)[0].endswith(f"  {compiler}  sysroot={root}"), line
        source = work/"hello.xl"
        source.write_text("println(42)\n", encoding="utf8")
        for name in TARGETS:
            result = xl("pp", EXAMPLE, "--target", name, "--dump-macros")
            assert "XL_OS_" + name.split("_")[0].upper().replace("WIN", "WINDOWS") + " 1" in result
            assert ("XL_ARCH_ARM64 1" in result) == (name=="android_arm64")
            assert ("XL_ARCH_X64 1" in result) == (name!="android_arm64")
        preserved = work/"old.bin"
        preserved.write_bytes(b"keep")
        for bad in [("--target", "missing"), ("--cc", "gcc"), ("--target", "android_arm64", "--cc", "tcc"),
                    ("-O7",), ("--cc", "clang", "--debug"), ("--target", NATIVE, "--target", NATIVE)]:
            xl("build", source, "-o", preserved, *bad, fails=True)
            assert preserved.read_bytes() == b"keep"
        xl("run", source, "--target", "android_arm64", fails=True)
        assert xl("run", source).strip() == "42"
        for target in args.target or TARGETS:
            path = work/(target + {"win_x64":".exe","linux_x64":"","android_arm64":".so"}[target])
            opts = ["--target",target,"--cc","clang"]
            xl("build", source, *opts, "-O0", "-o", path)
            check_binary(path, target)
            if target == NATIVE:
                assert subprocess.check_output([path], timeout=15).strip() == b"42"
            print(f"{target} header and target selection OK",flush=True)
            library = work / (target + ".a")
            xl("build", ROOT / "test/cross/library.xl", *opts, "--static", "-o", library)
            assert library.read_bytes().startswith(b"!<arch>\n")
            if target == NATIVE and args.many_objects:
                check_many_objects(xl, work, opts)
            if args.graphics:
                graphics = ROOT / "test/cross/graphics.xl"
                xl("check", graphics, *opts)
                assert "XL_BACKEND_CLANG 1" in xl("pp", graphics, *opts, "--dump-macros")
                assert "xl6Xge3RunOwned" in xl("cgen", graphics, *opts)
                if args.bundled:
                    other = "linux_x64" if target != "linux_x64" else "android_arm64"
                    foreign = bundled / "targets" / other / "extlibs"
                    if foreign.is_dir():
                        error = xl("check", graphics, *opts, "--extlibs", foreign, fails=True)
                        assert "expected " + target in error, error
                activity = ["--activity"] if target == "android_arm64" else []
                xl("build", graphics, *opts, *activity, "-O0", "-o", path)
                check_binary(path, target)
                if activity:
                    binary = path.read_bytes()
                    for symbol in [b"ANativeActivity_onCreate", b"xl_android_shutdown", b"xl_android_finalize"]:
                        assert symbol + b"\0" in binary
                print(f"{target} XGE and XUI linked", flush=True)
            if args.quick:
                continue
            if target == "android_arm64":
                xl("build", source, *opts, "--android-exe", "-o", path)
                assert b"/system/bin/linker64" in path.read_bytes()
                xl("build", source, *opts, "--activity", "-o", path)
                assert b"ANativeActivity_onCreate" in path.read_bytes()
            xl("build", EXAMPLE, *opts, "-O2", "-o", path)
            check_binary(path, target)
            if target == NATIVE:
                assert subprocess.check_output([path], timeout=15).splitlines() == [
                    target.encode(), b"439" if WINDOWS else b"870"]
            xl("build", source, *opts, "-Os", "-flto", "--strip", "-o", path)
            check_binary(path, target)
            if target == NATIVE:
                assert subprocess.check_output([path], timeout=15).strip() == b"42"
            print(f"{target} mixed C project, LTO and stripping OK", flush=True)


if __name__ == "__main__":
    main()
