"""Exercise classic CAN and CAN FD through socketcand on a private Linux vcan interface."""
import argparse
import hashlib
from contextlib import contextmanager
import json
from pathlib import Path
import platform
import re
import shutil
import socketserver
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import zipfile

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify
from core_device_guest import CLANG, SYSROOT, guest_kernel, obtain
from core_linux_guest import initrd, start


BINDING = ROOT / "lib/bindings/canbus"
POOL = "https://deb.debian.org/debian/pool/main/"
KERNEL = "linux-image-6.1.0-50-amd64-unsigned_6.1.176-1_amd64.deb"
UTILS = "can-utils_2023.03-1_amd64.deb"
BUSYBOX = "busybox-static_1.35.0-4+deb12u1+b1_amd64.deb"
REVISION = "343fad6ff62fb3dd1275c4e33a08dc382c987020"
SERVER = f"socketcand-{REVISION}.zip"
SOURCES = {
    KERNEL: (POOL + "l/linux/" + KERNEL, "439422e41d2dbb840b60b81e3bf5e5955bfa56b7a8c268aec83c9ff882d421e6"),
    UTILS: (POOL + "c/can-utils/" + UTILS, "501b3c90f568ee8b888d0be7fe4666bc936fa0850c7e92e7f181fe02fedad8cd"),
    BUSYBOX: (POOL + "b/busybox/" + BUSYBOX, "3d3fdbe91d4660c873e14b092c213fe81c1da6362daa236eb25d0171eb108744"),
    SERVER: ("https://codeload.github.com/linux-can/socketcand/zip/" + REVISION,
             "e4cf705c26102d08006d709bfc7b632c7664b8cdc19b853aade1edc35f573d23"),
}
FD = "00FF102030405060" * 8
ECHO = f"""/candump -L vcan0 | while read stamp iface frame; do
    echo "OBSERVED $frame"
    case "$frame" in
        '123#00AB7FFF') /cansend vcan0 '456#FE00CAFE' ;;
        '00000123#') /cansend vcan0 '00000456#' ;;
        '7FF#FF00010203040506') /cansend vcan0 '1FFFFFFF#0102030405060708' ;;
        '00000012##1{FD}'|'00000012##5{FD}') /cansend vcan0 '012##1{FD}' ;;
    esac
done &
sleep 1
"""
INIT = """#!/bin/sh
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
[ -e /lib64 ] || ln -s /lib /lib64
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mkdir -p /tmp /run
set -e
mount -t devtmpfs devtmpfs /dev
for disk in e1000 can can-dev can-bcm can-raw vcan; do insmod /$disk.ko; done
ifconfig lo 127.0.0.1 up
ifconfig eth0 10.0.2.15 netmask 255.255.255.0 up
/busybox ip link add vcan0 type vcan
/busybox ip link set vcan0 mtu 72
ifconfig vcan0 up
""" + ECHO + """echo VCAN-INIT
exec /socketcand -n -i vcan0 -v
"""


def build(work):
    package = work / "extlibs/canbus"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def deb_files(path, names):
    # Only the firmware-independent modules and named user tools are copied into RAM.
    files = {}
    with path.open("rb") as f:
        if f.read(8) != b"!<arch>\n":
            raise ValueError(f"Expected Debian ar archive {path}")
        while header := f.read(60):
            size = int(header[48:58])
            if not header.startswith(b"data.tar"):
                f.seek(size + size % 2, 1)
                continue
            with tarfile.open(fileobj=f, mode="r|*") as tar:
                for info in tar:
                    if not info.isfile() or Path(info.name).name not in names:
                        continue
                    name = Path(info.name).name
                    if name == "busybox" and info.name != "./bin/busybox":
                        continue
                    if name in files:
                        raise ValueError(f"Duplicate guest file {name}")
                    files[name] = tar.extractfile(info).read()
            break
    if files.keys() != names:
        raise ValueError(f"Missing {names - files.keys()} from {path}")
    return files


def device_files(work, fetch, *, ethernet):
    paths = {name: obtain(work.parent / "downloads", name, *spec, fetch) for name, spec in SOURCES.items()}
    modules = {"can.ko", "can-dev.ko", "can-bcm.ko", "can-raw.ko", "vcan.ko", "vmlinuz-6.1.0-50-amd64"}
    if ethernet:
        modules.add("e1000.ko")
    files = deb_files(paths[KERNEL], modules)
    kernel = files.pop("vmlinuz-6.1.0-50-amd64")
    files.update(deb_files(paths[BUSYBOX], {"busybox"}))
    files.update(deb_files(paths[UTILS], {"candump", "cansend"}))
    with zipfile.ZipFile(paths[SERVER]) as package:
        package.extractall(work)
    source = work / SERVER.removesuffix(".zip")
    config = ('#define PACKAGE_VERSION "0.6.1"\n#define PACKAGE_NAME "socketcand"\n'
              '#define PACKAGE_BUGREPORT "https://github.com/linux-can/socketcand/issues"\n')
    (source / "config.h").write_text(config, encoding="ascii")
    units = ["socketcand", "statistics", "beacon", "state_bcm", "state_raw", "state_isotp",
             "state_control", "state_nobus"]
    subprocess.run([CLANG, "--target=x86_64-linux-gnu", f"--sysroot={SYSROOT}", "-fuse-ld=lld", "-O2",
                    "-pthread", "-I.", "-Iinclude", "-o", "fixture", *(f"src/{x}.c" for x in units)],
                   cwd=source, check=True, timeout=120)
    files["socketcand"] = (source / "fixture").read_bytes()
    return kernel, files


def fixture(work, args):
    kernel, files = device_files(work, args.fetch, ethernet=True)
    boot, qemu, info = guest_kernel(work, args, kernel)
    files["test-init"] = INIT.encode("ascii")
    initrd(work, files, boot)
    info["socketcandRevision"] = REVISION
    info["inputs"] = {name: spec[1] for name, spec in SOURCES.items()}
    info["socketcandSha256"] = hashlib.sha256(files["socketcand"]).hexdigest()
    return qemu, boot, info


class TestServer(socketserver.TCPServer):
    def handle_error(self, request, client_address):
        self.events.append("error")


class Interruptions(socketserver.StreamRequestHandler):
    def handle(self):
        self.connection.settimeout(8)
        self.wfile.write(b"< hi >")
        command = self.rfile.read(12)
        if command == b"< open inval" and self.rfile.read(4) == b"id >":
            self.server.events.append("refused")
            self.wfile.write(b"< error >")
            return
        if command != b"< open vcan0" or self.rfile.read(2) != b" >":
            raise ValueError("Invalid bus")
        self.wfile.write(b"< ok >")
        if self.rfile.read(11) != b"< rawmode >":
            raise ValueError("Expected RAW mode")
        self.wfile.write(b"< ok >< frame 001 1.")
        if self.rfile.read(14) != b"< send 000 0 >":
            raise ValueError("Expected transmission after timeout")
        self.server.events.append("resumed")
        self.wfile.write(b"000000 AA >< frame 002 1.000001 00 >< frame BAD >")


@contextmanager
def interrupted():
    with TestServer(("127.0.0.1", 0), Interruptions) as server:
        server.events = []
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            yield server
        finally:
            server.shutdown()
            worker.join(timeout=5)


def exercise(work, package, args):
    def prepare(case, source):
        if source.name in ("virtual.xl", "demo.xl"):
            return [str(port)]
        if source.name == "stream.xl":
            return [str(server.server_address[1])]
        return []

    log = work / "serial.log"
    try:
        qemu, boot, reference = fixture(work, args)
        with start(work, qemu, boot, 29536, 768) as (proc, port), interrupted() as server:
            deadline = time.monotonic() + 150
            while not log.exists() or "binding socket to " not in log.read_text(errors="replace"):
                if proc.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError(f"socketcand did not start, see {log}")
                time.sleep(0.2)
            tests = verify(package, None, work, prepare=prepare)
            deadline = time.monotonic() + 10
            while True:
                frames = re.findall(r"OBSERVED ([A-F0-9#]+)", log.read_text(errors="replace"))
                if len(frames) >= 16 or time.monotonic() >= deadline:
                    break
                time.sleep(0.1)
    finally:
        (work / "guest.img").unlink(missing_ok=True)
    demo = ["123#00AB7FFF", "456#FE00CAFE"]
    exchange = ["00000123#", "00000456#", "7FF#FF00010203040506", "1FFFFFFF#0102030405060708",
                "00000012##5" + FD, "012##5" + FD]
    if frames != demo * 2 + exchange * 2 or server.events != ["refused", "resumed"] * 2:
        raise RuntimeError(f"Unexpected virtual CAN traffic in {log}: {frames}, events {server.events}")
    reference.update({"interface": "vcan0", "mtu": 72, "observed": frames, "streamEvents": server.events})
    return tests, reference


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
        parser.error("Use Windows x64 for the pinned CAN fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"canbus-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_canbus_extlib.py", "core_device_guest.py", "core_linux_guest.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "canbus", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "Linux SocketCAN vcan0, socketcand RAW, candump and cansend",
                   "11 and 29 bit identifiers, empty, 8-byte classic, 64-byte CAN FD BRS and timestamps",
                   "legacy frames, invalid data, fragmented reports, timeout recovery, closure and refused bus"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"canbus-{PLATFORM}-repeat-", dir=base))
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
