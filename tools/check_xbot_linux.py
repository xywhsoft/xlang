"""Run the xbot.web Linux AOT probe with a pinned headless shell inside an offline guest.

Requires the repository's Debian guest kit. No browser runs on the host. Packages
stay in a caller-supplied external cache. Only --fetch allows HTTPS downloads.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import io
import lzma
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import tarfile
import tempfile
import urllib.request
import zipfile

from check_cross import check_binary
from check_xcdp import BINDINGS, ROOT, XL
from xlpm_linux_guest import emit

VERSION = "159.0.8154.112"
ARCHIVE = "chrome-headless-shell-linux64"
DIGEST = "698e182d4e1144476a76e1453057a7cd8b4a5532270ff8813942df620b02a802"
REQUIRED = """libglib2.0-0 libnspr4 libnss3 libatk1.0-0 libatk-bridge2.0-0 libdbus-1-3
libx11-6 libxcomposite1 libxdamage1 libxext6 libxfixes3 libxrandr2 libgbm1
libexpat1 libxcb1 libxkbcommon0 libudev1 libasound2 libatspi2.0-0
libfontconfig1 fonts-liberation libfreetype6""".split()


def verified(file, digest):
    return file.is_file() and sha256(file.read_bytes()).hexdigest() == digest


def obtain(path, urls, digest, fetch):
    if verified(path, digest):
        return path
    if path.exists() or not fetch:
        raise ValueError(f"missing or mismatched dependency {path}")
    path.parent.mkdir(parents=True, exist_ok=True)
    for url in urls:
        try:
            with urllib.request.urlopen(url, timeout=180) as response:
                data = response.read()
            if sha256(data).hexdigest() == digest:
                with path.open("xb") as stream:
                    stream.write(data)
                return path
        except OSError as error:
            print(url, error, flush=True)
    raise ValueError(f"could not verify {path}")


def libraries(vm, cache, fetch):
    metadata = {}
    for entry in lzma.decompress((vm / "Packages.xz").read_bytes()).decode().split("\n\n"):
        row = dict(re.findall(r"^([\w-]+): (.*)$", entry, re.M))
        if "Package" in row:
            metadata[row["Package"]] = row
    packages = {}

    def add(name):
        if name in packages or name in ("libc6", "libgcc-s1", "libstdc++6", "libc-bin", "libpam-runtime"):
            return
        record = metadata[name]
        packages[name] = record
        for field in ["Depends", "Pre-Depends"]:
            for item in record.get(field, "").split(","):
                dep = item.strip().split(" ")[0].split(":")[0]
                if dep.startswith("lib") and dep in metadata:
                    add(dep)

    for package in REQUIRED:
        add(package)

    def download(pair):
        name, record = pair
        filename = record["Filename"]
        assert filename.startswith("pool/") and ".." not in filename
        digest = record["SHA256"]
        existing = vm / "packages" / (name + ".deb")
        if verified(existing, digest):
            return existing
        urls = [f"https://{host}/debian/{filename}" for host in ("deb.debian.org", "ftp.debian.org")]
        return obtain(cache / "debian" / Path(filename).name, urls, digest, fetch)

    with ThreadPoolExecutor(max_workers=4) as pool:
        return list(pool.map(download, sorted(packages.items())))


def payload(package):
    # Read the data member of an ar archive without unpacking paths on the host.
    data = package.read_bytes()
    if data[:8] != b"!<arch>\n":
        raise ValueError(package)
    i = 8
    while i + 60 <= len(data):
        size = int(data[i+48:i+58])
        if data[i:i+16].startswith(b"data.tar"):
            return tarfile.open(fileobj=io.BytesIO(data[i+60:i+60+size]), mode="r:*")
        i += 60 + size + size % 2
    raise ValueError(package)


def files(packages, archive):
    content = {}
    aliases = {}
    for package in packages:
        with payload(package) as tree:
            for entry in tree:
                name = PurePosixPath(entry.name).name
                if name == "LiberationSans-Regular.ttf" or re.fullmatch(r"lib[-\w.]+\.so(?:\.\d+)*", name):
                    if entry.isfile():
                        content[name] = tree.extractfile(entry).read()
                    elif entry.issym():
                        aliases[name] = PurePosixPath(entry.linkname).name
    for name, target in aliases.items():
        if target in content:
            content[name] = content[target]
    with zipfile.ZipFile(archive) as chrome:
        for member in chrome.namelist():
            path = PurePosixPath(member)
            if path.parent.name == ARCHIVE and path.name.endswith((".so", ".so.1", ".bin", ".dat", ".pak", "headless-shell")):
                content[path.name] = chrome.read(member)
    return content


# The dedicated guest is a throwaway kernel with no network device, host mount
# or persistent disk. Its PID 1 runs only the bundled static test page. The
# root-only initramfs cannot provide Chromium's normal desktop sandbox.
BOOT = b"""#!/bin/bash
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
mount -t tmpfs -o size=512m tmpfs /tmp
mkdir -p /dev/shm /tmp/fonts /tmp/profile
mount -t tmpfs -o size=256m tmpfs /dev/shm
/bin/busybox ip link set lo up
mkdir /tmp/libs
/bin/busybox ln -s /*.so* /tmp/libs/
export LD_LIBRARY_PATH=/tmp/libs LANG=C.UTF-8 HOME=/tmp TMPDIR=/tmp
export FONTCONFIG_FILE=/tmp/fonts.conf
echo '<fontconfig><dir>/tmp/fonts</dir><cachedir>/tmp/font-cache</cachedir></fontconfig>' >/tmp/fonts.conf
cp /LiberationSans-Regular.ttf /tmp/fonts/
cd /tmp
echo XBOT_BOOT
/chrome-headless-shell --no-sandbox --disable-gpu --disable-dev-shm-usage --disable-background-networking --disable-breakpad --no-first-run --remote-debugging-address=127.0.0.1 --remote-debugging-port=0 --user-data-dir=/tmp/profile about:blank </dev/null &
pid=$!
for i in {1..240}; do
    if [ -s /tmp/profile/DevToolsActivePort ]; then break; fi
    if ! kill -0 $pid 2>/dev/null; then break; fi
    /bin/busybox sleep 1
done
if [ -s /tmp/profile/DevToolsActivePort ]; then
    read XCDP_TEST_PORT </tmp/profile/DevToolsActivePort
    export XCDP_TEST_PORT
    /xbot-probe </dev/null
    echo XBOT_EXIT=$?
fi
kill $pid 2>/dev/null
/bin/busybox poweroff -f
"""


def guest(vm, directory, content, program):
    check_binary(program, "linux_x64")
    initrd = directory / "guest"
    with initrd.open("wb") as stream:
        for name in ("initrd.gz", "user.gz"):
            with (vm / name).open("rb") as source:
                shutil.copyfileobj(source, stream)
        stream.write(bytes(-stream.tell() % 4))
        emit(stream, 1, "xbot-init", BOOT)
        emit(stream, 2, "xbot-probe", program.read_bytes())
        for index, (name, data) in enumerate(content.items(), start=3):
            emit(stream, index, name, data)
        emit(stream, len(content)+3, "TRAILER!!!", b"")
    qemu = vm / "QEMU" / ("qemu-system-x86_64.exe" if os.name == "nt" else "qemu-system-x86_64")
    command = [qemu, "-L", vm / "QEMU/share", "-machine", "q35", "-accel", "tcg,thread=multi",
               "-smp", "2", "-cpu", "max", "-m", "4096", "-kernel", vm / "linux", "-initrd", initrd,
               "-append", "noapic quiet console=ttyS0 rdinit=/xbot-init panic=1 nokaslr random.trust_cpu=on",
               "-display", "none", "-monitor", "none", "-serial", "stdio", "-nic", "none", "-no-reboot"]
    log = directory / "serial.log"
    with log.open("wb") as stream:
        result = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=stream, stderr=stream,
                                timeout=1500, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    text = log.read_text(encoding="utf-8", errors="replace")
    print(text[-1600:], flush=True)
    if result.returncode or not {"XBOT_BOOT", "xbot.web linux browser ok", "XBOT_EXIT=0"} <= set(text.splitlines()):
        raise RuntimeError("Linux browser probe did not complete")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--vm", type=Path, required=True)
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--xl", type=Path, default=XL)
    parser.add_argument("--program", type=Path)
    args = parser.parse_args()
    cache = args.cache.resolve() / VERSION
    vm = args.vm.resolve()
    archive = obtain(cache / (ARCHIVE + ".zip"), [
        f"https://storage.googleapis.com/chrome-for-testing-public/{VERSION}/linux64/{ARCHIVE}.zip"
    ], DIGEST, args.fetch)
    packages = libraries(vm, cache, args.fetch)
    print(f"verified {len(packages)} Debian packages and {ARCHIVE} {VERSION}", flush=True)
    with tempfile.TemporaryDirectory(dir=cache) as work:
        root = Path(work)
        program = args.program or (root / "probe")
        if not args.program:
            subprocess.run([args.xl, "build", BINDINGS / "xbot.web/test/linux.xl", "--cc", "clang",
                            "--target", "linux_x64", "--extlibs", BINDINGS, "-O0", "-o", program],
                           cwd=ROOT, timeout=1200, check=True)
        guest(vm, root, files(packages, archive), program)


if __name__ == "__main__":
    main()
