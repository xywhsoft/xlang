"""Run local Linux service fixtures from RAM, without host disks or outbound guest access."""
import shutil
import socket
import subprocess
from contextlib import contextmanager

from check_ml_extlibs import sha


ISO = "CorePure64-16.2.iso"
BOOT_FILES = {
    "corepure64.gz": "ba10b3749e68fbe371c3421dc5ebff761833d31e1a4b097e9d96114fcdc6be8f",
    "vmlinuz64": "cf1380ac984a5861721702437447907d90f89cfe1dc79f6d2fbc6025e1a2daed",
}


def prepare_guest(folder, vm, seven):
    qemu = vm / "qemu/qemu-system-x86_64.exe"
    iso = vm / ISO
    if not qemu.is_file() or not seven.is_file():
        raise ValueError(f"Provide {qemu} and {seven} to run the isolated service")
    if not iso.is_file() or sha(iso) != "c954b2900fbbd38c2da156525819de8c80c4cc7a7ffde61a89b10f4a99985ebc":
        raise ValueError(f"Need pinned {iso}")
    subprocess.run([seven, "e", f"-o{folder}", iso, *(f"boot/{k}" for k in BOOT_FILES)],
                   check=True, cwd=folder, stdout=subprocess.DEVNULL, timeout=60)
    for name, expected in BOOT_FILES.items():
        if sha(folder / name) != expected:
            raise ValueError(f"Unexpected boot file {name}")
    return qemu, {"qemuSha256": sha(qemu), "iso": ISO, "isoSha256": sha(iso), "bootSha256": BOOT_FILES}


# Linux unpacks concatenated initramfs archives. Append a newc archive of regular fixture files.
def emit(stream, number, name, content):
    if not name or "/" in name or name in (".", "..") or "\0" in name:
        raise ValueError("Expected a single filename in guest root")
    path = name.encode("ascii") + b"\0"
    header = b"070701" + b"".join(b"%08X" % v for v in (
        number, 0o100755 if content else 0, 0, 0, 1, 0, len(content), 0, 0, 0, 0, len(path), 0))
    stream.write(header + path + b"\0" * ((-len(header) - len(path)) % 4))
    stream.write(content)
    stream.write(b"\0" * (-len(content) % 4))


def initrd(folder, files, boot):
    with (folder / "guest.img").open("wb") as output:
        with (boot / "corepure64.gz").open("rb") as f:
            shutil.copyfileobj(f, output)
        output.write(b"\0" * (-output.tell() % 4))
        for i, (name, data) in enumerate(files.items(), 1):
            emit(output, i, name, data)
        emit(output, len(files) + 1, "TRAILER!!!", b"")


@contextmanager
def start(folder, qemu, boot, guest_port, ram=3072):
    port, net = None, "none"
    if guest_port is not None:
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        net = f"user,model=e1000,restrict=on,hostfwd=tcp:127.0.0.1:{port}-:{guest_port}"
    args = [qemu, "-L", qemu.parent / "share", "-display", "none", "-monitor", "none", "-no-reboot",
            "-serial", "file:serial.log", "-accel", "tcg", "-smp", "2", "-cpu", "max", "-m", str(ram),
            "-kernel", boot / "vmlinuz64", "-initrd", folder / "guest.img", "-nic", net,
            "-append", "noapic console=ttyS0 quiet rdinit=/test-init panic=1 random.trust_cpu=on"]
    with (folder / "vm.log").open("wb") as log:
        with subprocess.Popen(args, cwd=folder, stdout=log, stderr=log, stdin=subprocess.DEVNULL) as proc:
            try:
                yield proc, port
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=15)
                    except subprocess.TimeoutExpired:
                        proc.kill()


SETUP = """#!/bin/sh
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
[ -e /lib64 ] || ln -s /lib /lib64
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mkdir -p /dev/shm /tmp /run
mount -t tmpfs -o size=256m tmpfs /dev/shm
modprobe e1000
ifconfig lo 127.0.0.1 up
ifconfig eth0 10.0.2.15 netmask 255.255.255.0 up
"""
