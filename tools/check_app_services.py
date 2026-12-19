"""Exercise the app ABI on Windows, cross-compile, and optionally boot an offline Linux guest."""
import argparse
import json
import concurrent.futures
import os
from pathlib import Path
import shutil
import subprocess

from check_cross import check_binary
from xlpm_linux_guest import emit

ROOT = Path(__file__).resolve().parents[1]
TEST = ROOT / "test/eco"
CASES = {"app": "APP_SERVICES_OK", "host": "APP_HOST_OK",
         "host2": "APP_HOST_V2_OK", "platform": "APP_PLATFORM_OK"}
CLIP = "clipboard_station"


def run(log, *args, expected=None, isolated=False, timeout=600, java_bin=None):
    env = dict(os.environ)
    env.pop("XL_APP_ISOLATED_STATION", None)
    if java_bin:
        env["PATH"] = str(java_bin) + os.pathsep + env.get("PATH", "")
    if isolated:
        env["XL_APP_ISOLATED_STATION"] = "1"
    result = subprocess.run(args, cwd=log.parent, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=timeout,
                            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    log.write_bytes(result.stdout)
    text = result.stdout.decode("utf8", errors="replace")
    if result.returncode or (expected and expected not in text):
        raise RuntimeError(f"{log} exit={result.returncode}\n{text[-1200:]}")
    return text


def jni_host(sdk, out):
    # Use only JNI from the NDK. The Windows compiler must use its own C library.
    folder = out / "jni"
    (folder / "android").mkdir(parents=True, exist_ok=True)
    headers = sdk / "toolchains/targets/android_arm64/sysroot/usr/include"
    shutil.copyfile(headers / "jni.h", folder / "jni.h")
    (folder / "android/native_activity.h").write_text(
        "#include <jni.h>\n"
        "typedef struct { JavaVM* vm; jobject clazz; } ANativeActivity;\n", encoding="ascii")
    binary = folder / "jni-host.exe"
    run(folder / "build.log", "gcc", "-std=gnu11", "-I.", "-I", sdk / "include/__xl_runtime",
        TEST / "jni_host.c", "-o", binary, "-pthread", "-municode")
    java = sdk / "toolchains/apk/java/bin"
    text = run(folder / "threads.log", binary, java / "server/jvm.dll", java_bin=java,
               expected="JNI_UTF8_THREADS_OK", timeout=60)
    if "WARNING" in text:
        raise RuntimeError(text)
    print("Host JVM passed UTF-8 and worker thread checks", flush=True)


def linux_guest(vm, folder):
    init = folder / "app-initrd.gz"
    with init.open("wb") as stream:
        for filename in ("initrd.gz", "user.gz"):
            with (vm / filename).open("rb") as src:
                shutil.copyfileobj(src, stream)
            stream.write(b"\0" * (-stream.tell() % 4))
        for index, (name, filename) in enumerate(
                [("xl-app-init", "app_guest.sh"), ("desktop-test", "desktop_mock.sh")], 1):
            emit(stream, index, name, (TEST / filename).read_text(encoding="utf8").encode())
        for index, name in enumerate(CASES, 3):
            emit(stream, index, name, (folder / name).read_bytes())
        emit(stream, len(CASES) + 3, "TRAILER!!!", b"")
    log = run(folder / "guest.log", vm / "QEMU/qemu-system-x86_64.exe", "-L", vm / "QEMU/share",
              "-machine", "q35", "-accel", "tcg,thread=single", "-cpu", "max", "-smp", "1",
              "-m", "1024", "-kernel", vm / "linux", "-initrd", init, "-append",
              "noapic quiet console=ttyS0 rdinit=/xl-app-init panic=1 nokaslr random.trust_cpu=on",
              "-display", "none", "-monitor", "none", "-serial", "stdio", "-nic", "none",
              "-no-reboot", expected="XL_APP_EXIT=0", timeout=180)
    for name, marker in CASES.items():
        if log.count(marker) != (4 if name == "platform" else 1):
            raise RuntimeError("Missing guest coverage for " + name)
    print("Linux offline guest passed (headless, Wayland and X11 helper fixtures)", flush=True)


def check_target(sdk, out, vm, target):
    folder = out / target
    folder.mkdir(exist_ok=True, parents=True)
    xl = sdk / "xl.exe"
    windows = target == "win_x64"
    android = target == "android_arm64"
    flags = ["--cc", "clang", "--target", target]
    if android:
        flags += ["--activity", "--api-level", "24"]
    if windows:
        runner = folder / "station.exe"
        run(folder / "runner.log", "gcc", "-std=c11", "-O2",
            sdk / "extlibs/clipboard/test/isolated_runner.c", "-o", runner, "-luser32")
        picker = folder / "picker.exe"
        fixture = TEST / "picker_station.c"
        run(folder / "picker-build.log", "gcc", "-std=c11", "-O2", "-I", sdk / "include",
            fixture, "-o", picker, "-luser32")
        run(folder / "picker-cancel.log", runner, picker, fixture, folder, "--binary", "--stdout",
            expected="WIN_PICK_CANCEL_OK", isolated=True)
    cases = dict(CASES)
    if windows:
        cases[CLIP] = "CLIPBOARD_WIN_OK"
    if android:
        cases["app_xge"] = None
    for name, marker in cases.items():
        source = TEST / (name + ".xl")
        binary = folder / (name + (".exe" if windows else ".so" if android else ""))
        run(folder / (name + "-check.log"), xl, "check", source, *flags)
        run(folder / (name + "-build.log"), xl, "build", source, *flags, "-O0",
            "--plan-json", folder / (name + ".json"), "-o", binary)
        check_binary(binary, target)
        if name == "app_xge":
            plan = json.loads((folder / (name + ".json")).read_text(encoding="utf-8-sig"))
            if plan["activity"] != "xge-v1" or b"getCacheDir" not in binary.read_bytes():
                raise RuntimeError("XGE activity has no Android services")
        if windows:
            for mode, program in [("tcc", xl), ("clang", binary)]:
                log = folder / (name + "-" + mode + ".log")
                if name == CLIP:
                    extra = ["--binary"] if mode == "clang" else []
                    run(log, runner, program, source, folder, *extra, "--stdout",
                        expected=marker, isolated=True)
                elif mode == "tcc":
                    run(log, xl, "run", source, expected=marker)
                else:
                    run(log, binary, expected=marker)
        print(target, name, "passed", flush=True)
    if vm and target == "linux_x64":
        linux_guest(vm, folder)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=ROOT / "release/win_x64")
    parser.add_argument("--out", type=Path, default=ROOT / "build/check-app-services")
    parser.add_argument("--vm", type=Path, help="prepared Linux VM directory (build/dap/linux)")
    parser.add_argument("--jni", action="store_true", help="test the JNI adapter with the SDK host JVM")
    args = parser.parse_args()
    if args.jni:
        jni_host(args.sdk.resolve(), args.out.resolve())
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        jobs = [pool.submit(check_target, args.sdk.resolve(), args.out.resolve(),
                            args.vm.resolve() if args.vm else None, target)
                for target in ("win_x64", "linux_x64", "android_arm64")]
        for job in jobs:
            job.result()


if __name__ == "__main__":
    main()
