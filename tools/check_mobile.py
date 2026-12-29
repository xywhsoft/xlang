"""Check installed mobile packages, native programs and the two Android Activity paths."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import partial
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile

from check_cross import check_binary
from stage_mobile import ROOT, PACKAGE, SDK
from xlpm_linux_guest import emit

SAMPLE = "xlang 中文 😀"
ASSET = "资料/示例.txt"


def run_command(log, *args, extra_env, expected=None, timeout=600):
    env = dict(os.environ, **extra_env)
    env.pop("XL_APP_ISOLATED_STATION", None)
    env.setdefault("GOMAXPROCS", "2")
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    # A package manager child can outlive xl and keep a captured pipe open.
    # Log directly to disk and terminate this command's tree before removing its workspace.
    with log.open("wb") as stream, subprocess.Popen(
            args, cwd=log.parent, env=env, stdin=subprocess.DEVNULL, stdout=stream,
            stderr=subprocess.STDOUT, creationflags=flags) as process:
        try:
            code = process.wait(timeout=timeout)
        except BaseException:
            if os.name == "nt" and process.poll() is None:
                taskkill = Path(os.environ["SystemRoot"]) / "System32/taskkill.exe"
                try:
                    subprocess.run([taskkill, "/PID", str(process.pid), "/T", "/F"],
                                   capture_output=True, timeout=30, creationflags=flags)
                except (OSError, subprocess.TimeoutExpired):
                    pass
            if process.poll() is None:
                process.kill()
            raise
    text = log.read_text(encoding="utf8", errors="replace")
    if code or (expected and expected not in text):
        raise RuntimeError(f"{log} exit={code}\n{text[-1200:]}")
    return text


def run(log, *args, **kwargs):
    # Workers run concurrently. Keep their compiler files and package caches separate.
    temp = log.parent / "tmp"
    temp.mkdir(exist_ok=True)
    env = dict(TEMP=str(temp), TMP=str(temp), TMPDIR=str(temp), XLPM_CACHE=str(log.parent / "cache"))
    return run_command(log, *args, extra_env=env, **kwargs)


def build_native(sdk, folder, target):
    folder.mkdir()
    xl = sdk / "xl.exe"
    project = folder / "app.xlp"
    project.write_text(json.dumps(dict(format="xlang-project-1", kind="exe", entry="main.xl",
                                       resources=[], cSources=[])), encoding="utf8")
    shutil.copyfile(PACKAGE / "test/smoke.xl", folder / "main.xl")
    flags = ["--project", project, "--target", target, "--allow-native"]
    run(folder / "add.log", xl, "pm", "add", "mobile", "--source", "sdk", "--offline", *flags)
    run(folder / "restore.log", xl, "pm", "restore", "--locked", "--offline", *flags)
    clang = ["--target", target, "--cc", "clang"]
    run(folder / "project.log", xl, "check", project, *clang)
    if target == "android_arm64":
        return
    if target == "win_x64":
        run(folder / "tcc.log", xl, "run", PACKAGE / "test/smoke.xl", expected="MOBILE_OK")
        (folder / ASSET).parent.mkdir()
        (folder / ASSET).write_bytes(SAMPLE.encode())
    for name, marker in [("smoke", "MOBILE_OK"), ("resources", "MOBILE_ASSETS_OK")]:
        source = project if name == "smoke" else PACKAGE / "test/resources.xl"
        binary = folder / (name + (".exe" if target == "win_x64" else ""))
        run(folder / (name + "-build.log"), xl, "build", source, *clang, "-O0", "-o", binary,
            "--plan-json", folder / (name + ".json"), timeout=1200)
        check_binary(binary, target)
        if target == "win_x64":
            run(folder / (name + "-run.log"), binary, expected=marker)
    print(target, "SDK package and native build passed", flush=True)


def guest(vm, folder):
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        init = Path(tmp) / "mobile-initrd"
        boot = f"""#!/bin/bash
export PATH=/usr/bin:/bin:/usr/sbin:/sbin HOME=/tmp LANG=C.UTF-8
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
mount -t tmpfs tmpfs /tmp
cd /tmp
(
    set -eu
    mkdir /资料
    printf '%s' '{SAMPLE}' > '/{ASSET}'
    /smoke
    /resources
)
echo MOBILE_EXIT=$?
/bin/busybox poweroff -f
"""
        with init.open("wb") as stream:
            for part in ("initrd.gz", "user.gz"):
                with (vm / part).open("rb") as source:
                    shutil.copyfileobj(source, stream)
                stream.write(bytes(-stream.tell() % 4))
            emit(stream, 1, "mobile-init", boot.encode())
            emit(stream, 2, "smoke", (folder / "smoke").read_bytes())
            emit(stream, 3, "resources", (folder / "resources").read_bytes())
            emit(stream, 4, "TRAILER!!!", b"")
        text = run(folder / "guest.log", vm / "QEMU/qemu-system-x86_64.exe", "-L", vm / "QEMU/share",
                   "-machine", "q35", "-accel", "tcg,thread=single", "-cpu", "max", "-smp", "1",
                   "-m", "1024", "-kernel", vm / "linux", "-initrd", init, "-append",
                   "noapic quiet console=ttyS0 rdinit=/mobile-init panic=1 nokaslr random.trust_cpu=on",
                   "-display", "none", "-monitor", "none", "-serial", "stdio", "-nic", "none",
                   "-no-reboot", expected="MOBILE_EXIT=0")
        if "MOBILE_OK" not in text or "MOBILE_ASSETS_OK" not in text:
            raise RuntimeError(text[-500:])
    print("Linux guest passed", flush=True)


def android_apk(sdk, folder, name, source):
    folder.mkdir()
    tools = sdk / "toolchains/apk"
    binary = folder / (name + ".apk")
    flags = []
    if name == "xge":
        flags = ["--graphics", "--permission", "android.permission.INTERNET"]
    if name == "assets":
        assets = folder / "assets"
        (assets / ASSET).parent.mkdir(parents=True)
        (assets / ASSET).write_bytes(SAMPLE.encode())
        flags = ["--assets", assets]
    result = run(folder / "build.log", tools / "python/python.exe", "-I",
                 tools / "build_android_apk.py", source, "--api-level", "24",
                 "--application-id", "org.xlang.test." + name, "-o", binary, *flags, timeout=1500)
    for version in ("2", "3"):
        if f"Verified using v{version} scheme (APK Signature Scheme v{version}): true" not in result:
            raise RuntimeError("Signature verification missing")
    enabled = name != "plain"
    activity = "org.xlang.mobile.MobileActivity" if enabled else "android.app.NativeActivity"
    manifest = run(folder / "manifest.log", tools / "android-sdk/build-tools/35.0.1/aapt.exe",
                   "dump", "xmltree", binary.name, "AndroidManifest.xml", expected=activity)
    if ("android.permission.INTERNET" in manifest) != (name == "xge"):
        raise RuntimeError("Incorrect permission manifest")
    with zipfile.ZipFile(binary) as apk:
        if ("classes.dex" in apk.namelist()) != enabled:
            raise RuntimeError("Incorrect Activity DEX selection")
        if enabled and apk.read("classes.dex") != (tools / "mobile-v1/classes.dex").read_bytes():
            raise RuntimeError("Unexpected Activity DEX")
        lib = apk.read("lib/arm64-v8a/libmain.so")
        if (b"Java_org_xlang_mobile_MobileActivity_bind" in lib) != enabled:
            raise RuntimeError("Missing native mobile binding")
        if (b"xgeAndroidStartV1" in lib) != (name == "xge"):
            raise RuntimeError("Incorrect graphics entry")
        if name == "assets" and (apk.read("assets/" + ASSET) != SAMPLE.encode() or
                                 apk.read("assets/xl-assets-v1.txt") != (ASSET + "\n").encode()):
            raise RuntimeError("Incorrect asset contents")
    print("APK", name, "passed", flush=True)


def verify_case(output, name, check):
    # Keep a digest of the tested files, never the build tree or package cache.
    with tempfile.TemporaryDirectory(prefix=name + "-", dir=output) as temp:
        folder = Path(temp) / "work"
        check(folder)
        hashes = {}
        for path in sorted(folder.iterdir()):
            if path.is_file() and (path.suffix in {".log", ".exe", ".apk", ".json"}
                                   or path.name in {"smoke", "resources"}):
                with path.open("rb") as handle:
                    hashes[path.name] = hashlib.file_digest(handle, "sha256").hexdigest()
    report = {"case": name, "passed": True, "sha256": hashes}
    (output / (name + ".json")).write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")


def main():
    targets = ("android_arm64", "linux_x64", "win_x64")
    apks = {"plain": ROOT / "test/eco/app.xl", "xge": PACKAGE / "test/xge_activity.xl",
            "assets": PACKAGE / "test/resources.xl", "picker": PACKAGE / "examples/pick_text.xl"}
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=SDK)
    parser.add_argument("--vm", type=Path, help="prepared offline Linux guest, e.g. build/dap/linux")
    parser.add_argument("--output", type=Path, required=True, help="new directory for JSON reports only")
    parser.add_argument("--case", choices=(*targets, *apks), action="append",
                        help="select a check (repeatable, default: all)")
    args = parser.parse_args()
    sdk, output = args.sdk.resolve(), args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)

    def check(name, folder):
        if name in apks:
            android_apk(sdk, folder, name, apks[name])
            return
        build_native(sdk, folder, name)
        if name == "linux_x64" and args.vm:
            guest(args.vm.resolve(), folder)

    with ThreadPoolExecutor(max_workers=3) as pool:
        jobs = [pool.submit(verify_case, output, name, partial(check, name))
                for name in dict.fromkeys(args.case or (*targets, *apks))]
        for job in jobs:
            job.result()


if __name__ == "__main__":
    main()
