"""Verify the portable GPIO simulator and Linux GPIO v2 operations in a gpio-sim guest."""
import argparse
import hashlib
import os
import json
import lzma
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, XL, archive_package, compiler_identity, fixtures, sha, tree, verify
from core_device_guest import guest_kernel, obtain
from core_linux_guest import initrd, start


BINDING = ROOT / "lib/bindings/gpio"
FEDORA = "https://mirrors.edge.kernel.org/fedora/releases/43/Everything/x86_64/os/Packages/k/"
SOURCES = {
    "kernel-core-6.17.1-300.fc43.x86_64.rpm": "ab1418c266e2b4b26090ab13e96c249a6bbe7a6fadca09c4e98c9ff477a5d58f",
    "kernel-modules-core-6.17.1-300.fc43.x86_64.rpm": "57cfef94968d69a26f6a0a9831b3172687fc44802d1bde81530c030f630541db",
}
INIT = """#!/bin/sh
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
[ -e /lib64 ] || ln -s /lib /lib64
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mkdir -p /tmp /run
set -e
mount -t devtmpfs devtmpfs /dev
insmod /dev-sync-probe.ko
insmod /gpio-sim.ko
mount -t configfs configfs /sys/kernel/config
cd /sys/kernel/config/gpio-sim
mkdir -p virtual/bank
echo 64 >virtual/bank/num_lines
echo xl-test-bank > virtual/bank/label
echo 1 >virtual/live
test "$(cat virtual/bank/chip_name)" = gpiochip0
chip=/sys/devices/platform/$(cat virtual/dev_name)/gpiochip0
bank=$chip/sim_gpio5
test -e "$bank/value"
failed() {
    echo "FAILED $1"
    head -c 1200 /tmp/current || :
    poweroff -f
    exit 1
}
@BASIC@
echo GPIO-SIMULATOR-OK
touch /tmp/xlang-gpio-sim
wait_step() {
    while [ ! -f "/tmp/$1" ]; do sleep 0.05; done
}
(
    wait_step low
    echo "INITIAL-LEVEL $(cat "$bank/value")"
    test "$(cat "$bank/value")" = 0
    touch /tmp/low.ok
    wait_step high
    echo "WRITTEN-LEVEL $(cat "$bank/value")"
    test "$(cat "$bank/value")" = 1
    touch /tmp/high.ok
    wait_step rise
    echo pull-up > "$bank/pull"
    wait_step fall
    echo pull-down > "$bank/pull"
    wait_step inverted-high
    echo pull-up > "$bank/pull"
    wait_step inverted-low
    echo pull-down > "$bank/pull"
    wait_step inverted-again
    echo pull-up > "$bank/pull"
    wait_step burst
    i=0
    while [ "$i" -lt 16 ]; do
        echo pull-down > "$bank/pull"
        sleep 0.05
        echo pull-up > "$bank/pull"
        sleep 0.05
        i=$((i+1))
    done
    touch /tmp/burst.ok
    verify_levels() {
        wait_step "$1"
        step=$1
        expected=$2
        shift 2
        actual=
        for offset in "$@"; do
            actual="$actual$(cat "$chip/sim_gpio$offset/value")"
        done
        echo "$step $actual"
        test "$actual" = "$expected" || exit 1
        touch "/tmp/$step.ok"
    }
    verify_levels group-start 101 8 3 13
    verify_levels group-partial 001 8 3 13
    verify_levels group-all 010 8 3 13
    verify_levels wide-start 0001 0 31 32 63
    verify_levels wide-end 1010 0 31 32 63
    wait_step first-up
    echo pull-up > "$chip/sim_gpio12/pull"
    wait_step second-up
    echo pull-up > "$chip/sim_gpio7/pull"
    wait_step first-down
    echo pull-down > "$chip/sim_gpio12/pull"
) &
observer=$!
@DEVICE@
wait "$observer"
echo 0 >virtual/live
echo GPIO-READY
poweroff -f
"""


def build(work):
    package = work / "extlibs/gpio"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def contents(path):
    # Both pinned RPMs contain an xz-compressed newc payload.
    source = path.read_bytes()
    offset = source.index(b"\xfd7zXZ\0", 96)
    raw = lzma.decompress(source[offset:])
    pos = 0
    while True:
        header = raw[pos:pos+110]
        if header[:6] not in (b"070701", b"070702"):
            raise ValueError(f"Invalid newc archive in {path}")
        length, n = int(header[54:62], 16), int(header[94:102], 16)
        name = raw[pos+110:pos+109+n].decode()
        if name == "TRAILER!!!":
            return
        start = (pos+110+n+3) & ~3
        yield name, raw[start:start+length]
        pos = (start+length+3) & ~3


def linux_cases(package, work):
    for source, output in fixtures(package, work):
        yield source, output, ""
    yield package / "integration/linux.xl", "GPIO-EVENTS-OK\nGPIO-OVERFLOW-OK\nGPIO-LINE-OK\n", ""
    yield package / "integration/groups.xl", "GPIO-GROUPS-OK\n", ""


def linux_check(work, package, args):
    files = {}
    for name, digest in SOURCES.items():
        rpm = obtain(work.parent / "downloads", name, FEDORA + name, digest, args.fetch)
        for entry, data in contents(rpm):
            if entry.endswith("/vmlinuz"):
                files["vmlinuz"] = data
            if entry.endswith(("/gpio-sim.ko.xz", "/dev-sync-probe.ko.xz")):
                files[Path(entry).stem] = lzma.decompress(data)
    boot, qemu, info = guest_kernel(work, args, files.pop("vmlinuz"))
    info["inputs"] = SOURCES
    tests, basic, device = [], [], []
    env = dict(os.environ, XLANG_SDK_ROOT=str(work / "sdk"), XLANG_PACKAGE_PATH="")
    options = ["--target", "linux_x64", "--extlibs", package.parent]
    for index, (source, expected, _) in enumerate(linux_cases(package, work)):
        name = f"test-{index}"
        binary = work / name
        subprocess.run([XL, "check", source, *options], cwd=work, env=env, check=True, timeout=240)
        subprocess.run([XL, "build", source, *options, "--cc", "clang", "-O0",
                        "--object-cache", work / "cache", "-o", binary],
                       cwd=work, env=env, check=True, timeout=1200)
        files[name] = binary.read_bytes()
        if not files[name].startswith(b"\x7fELF\x02\x01") or files[name][18:20] != b"\x3e\x00":
            raise RuntimeError(f"Not a Linux x64 executable: {binary}")
        output = expected.encode()
        commands = device if source.parent == package / "integration" else basic
        commands.append(f"/{name} >/tmp/current 2>&1 || failed {name}")
        if output:
            files[f"expected-{index}"] = output
            commands.append(f"cmp /tmp/current /expected-{index} || failed {name}-output")
        else:
            commands.append(f"test ! -s /tmp/current || failed {name}-output")
        if commands is device:
            commands.append("cat /tmp/current")
        commands.append(f"echo PASSED-{index}")
        key = ("extlibs/gpio/" + source.relative_to(package).as_posix()
               if source.is_relative_to(package) else source.relative_to(ROOT).as_posix())
        tests.append({"source": key, "sha256": sha(source), "elfSha256": sha(binary),
                      "stdoutSha256": hashlib.sha256(output).hexdigest()})
        print("BUILT", key, flush=True)
    files["test-init"] = INIT.replace("@BASIC@", "\n".join(basic)).replace("@DEVICE@", "\n".join(device)).encode("ascii")
    try:
        initrd(work, files, boot)
        with start(work, qemu, boot, None, 768) as (proc, _):
            proc.wait(timeout=480)
    finally:
        (work / "guest.img").unlink(missing_ok=True)
    log = work / "serial.log"
    lines = log.read_text(encoding="utf-8", errors="replace").splitlines()
    required = ["GPIO-SIMULATOR-OK", "INITIAL-LEVEL 0", "WRITTEN-LEVEL 1",
                "GPIO-EVENTS-OK", "GPIO-OVERFLOW-OK", "GPIO-LINE-OK",
                "group-start 101", "group-partial 001", "group-all 010",
                "wide-start 0001", "wide-end 1010", "GPIO-GROUPS-OK", "GPIO-READY"]
    passed = [line for line in lines if line.startswith("PASSED-")]
    if passed != [f"PASSED-{i}" for i in range(len(tests))]:
        raise RuntimeError(f"GPIO program failure: {lines[-20:]}")
    if proc.returncode != 0 or [line for line in lines if line in required] != required:
        raise RuntimeError(f"GPIO verification failed in {log}: {lines[-15:]}")
    info.update({"chip": "gpio-sim", "lines": 64, "offset": 5, "observed": required, "serialSha256": sha(log),
                 "burst": {"edges": 32, "skipped": 16, "firstSequence": 20, "lastSequence": 35}})
    print("PASS Linux x64 AOT, active-low output, pull-up/down, rising/falling events, busy and release")
    return info, tests


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    parser.add_argument("--vm", type=Path, default=Path("D:/linux"))
    parser.add_argument("--seven", type=Path, default=Path("C:/Program Files/7-Zip/7z.exe"))
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the pinned GPIO fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"gpio-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_gpio_extlib.py", "core_device_guest.py", "core_linux_guest.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests = verify(package, None, work)
    reference, guest_tests = linux_check(work, package, args)
    report = {
        "name": "gpio", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "linuxGuest": {
            "name": "gpio", "platform": "linux_x64", "host": PLATFORM, "installed": False,
            "sources": sources, "dependencies": {}, "serialSha256": reference["serialSha256"],
            "tests": guest_tests,
            "checks": ["check", "AOT", "Linux ELF x86-64", "guest exit status and byte-exact output",
                       "gpio-sim, independent sysfs levels, active-low masks, 64 lines, per-line event sequencing"],
        },
        "checks": ["check", "JIT", "AOT", "legacy GPIO simulation, invalid offsets, unsupported platform",
                   "Linux x64 AOT with gpio-sim, exclusive requests, active-low output readback via sysfs",
                   "monotonic event timestamps, active-low inversion, mixed waits and sequence gap on overflow",
                   "bias, both edge types, event timeout, invalid input writes, release and reuse"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"gpio-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or bindings changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
