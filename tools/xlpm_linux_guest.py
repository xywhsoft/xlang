"""Run the Linux x64 SDK behavior fixture in a disposable, offline guest.

The fixture is built from trusted SDK sources. No host drive, writable disk,
network, SSH or user profile is exposed. Requires a Debian amd64 kernel and
the existing tools initramfs (initrd.gz and user.gz with bash and glibc).
"""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile

from check_cross import check_binary


def emit(stream, number, name, content):
    path = name.encode("ascii")+b"\0"
    header = b"070701"+b"".join(b"%08X"%v for v in (
        number,0o100755 if content else 0,0,0,1,0,len(content),0,0,0,0,len(path),0))
    stream.write(header+path+b"\0"*((-len(header)-len(path))%4))
    stream.write(content+b"\0"*((-len(content))%4))


def run(vm, program, output, client=None, variants=None, *, library=None, marker="XLPM_NATIVE_OK",
        loopback=False):
    program = program.resolve(strict=True)
    check_binary(program,"linux_x64")
    payload = program.read_bytes()
    if bool(client) != bool(variants):
        raise ValueError("supply both a Linux --client and a trusted --variants set")
    if client:
        check_binary(client, "linux_x64")
        with zipfile.ZipFile(variants) as archive:
            member = sha256(archive.read("linux_x64.xlpkg")).hexdigest()
    qemu = vm/"QEMU"/("qemu-system-x86_64.exe" if os.name=="nt" else "qemu-system-x86_64")
    output.mkdir(parents=True,exist_ok=False)
    boot = b"""#!/bin/bash
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
mount -t tmpfs -o size=96m tmpfs /tmp
export HOME=/tmp LANG=C.UTF-8
export LD_LIBRARY_PATH=/
cd /tmp
echo XLPM_BOOT
(ulimit -c 0 -f 8192 -t 120 -v 393216; /xlpm-test </dev/null)
echo XLPM_EXIT=$?
"""
    if loopback:
        # Enable only the guest's own loopback. QEMU still has no NIC.
        boot = boot.replace(b"echo XLPM_BOOT", b"""echo XLPM_BOOT
/bin/busybox ip link set lo up
""")
    if client:
        boot += b"""(
set -e
echo '{"format":"xlang-project-1","kind":"exe","entry":"main.xl"}' > app.xlp
echo 'println(1)' > main.xl
/xlpm add /variants.xlset --offline --preview --json
if /xlpm add /variants.xlset --offline >/dev/null 2>&1; then exit 4; fi
test ! -e app.xlp.lock.json
/xlpm add /variants.xlset --offline --allow-native --json >/dev/null
/xlpm restore --locked --offline --json >/dev/null
/xlpm review --offline --json
)
echo XLPM_CLIENT_EXIT=$?
"""
    boot += b"/bin/busybox poweroff -f\n"
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        init = Path(tmp)/"initramfs"
        with init.open("wb") as stream:
            for name in ("initrd.gz","user.gz"):
                with (vm/name).open("rb") as source:
                    shutil.copyfileobj(source,stream)
            stream.write(bytes(-stream.tell()%4))
            emit(stream,1,"xlpm-init",boot)
            emit(stream,2,"xlpm-test",payload)
            if client:
                emit(stream,3,"xlpm",client.read_bytes())
                emit(stream,4,"variants.xlset",variants.read_bytes())
            if library:
                emit(stream,5,library.name,library.read_bytes())
            emit(stream,6,"TRAILER!!!",b"")
        cmd=[qemu,"-L",vm/"QEMU/share","-machine","q35","-accel","tcg,thread=single",
             "-cpu","max","-smp","1","-m","1024","-kernel",vm/"linux","-initrd",init,
             "-append","noapic quiet console=ttyS0 rdinit=/xlpm-init panic=1 nokaslr random.trust_cpu=on",
             "-display","none","-monitor","none","-serial","stdio","-nic","none","-no-reboot"]
        for attempt in range(3):
            log=output/f"serial-{attempt}.log"
            with log.open("wb") as f:
                proc=subprocess.run(cmd,stdin=subprocess.DEVNULL,stdout=f,stderr=f,timeout=600,
                                    env={k:v for k,v in os.environ.items() if k.upper() in {"SYSTEMROOT","PATH","TEMP","TMP"}},
                                    creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0))
            data=log.read_text(encoding="utf8",errors="replace")
            if "XLPM_BOOT" in data or "Kernel panic" not in data:
                break
    print(data[-700:], flush=True)
    expected={"XLPM_BOOT",marker,"XLPM_EXIT=0"}
    if client:
        expected.add("XLPM_CLIENT_EXIT=0")
    if proc.returncode or not expected.issubset(data.splitlines()):
        raise RuntimeError("guest did not complete the behavior test")
    report=dict(target="linux_x64",environment="Debian amd64 / QEMU TCG",network=False,ran=True,
                artifact=sha256(payload).hexdigest(),behavior=marker,log=sha256(log.read_bytes()).hexdigest(),
                guest={n:sha256((vm/n).read_bytes()).hexdigest() for n in ("linux","initrd.gz","user.gz")})
    if library:
        report["library"]={library.name:sha256(library.read_bytes()).hexdigest()}
    if loopback:
        report["loopback"] = True
    if client:
        preview, review = [json.loads(line)["data"] for line in data.splitlines() if line.startswith('{"data":')]
        [change] = preview["nativeChanges"]
        [installed] = review["packages"]
        if (change["target"]!="linux_x64" or change["sha256"]!=member or installed["sha256"]!=member
                or not installed["native"] or review["target"]!="linux_x64"):
            raise ValueError("Linux did not use the expected native member")
        report["packageManager"] = dict(client=sha256(client.read_bytes()).hexdigest(),
            archive=sha256(variants.read_bytes()).hexdigest(), package=installed["name"], member=member,
            checks=["preview","reject-unapproved","add","restore-locked","review"])
    (output/"guest.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf8")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vm",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("program",type=Path)
    parser.add_argument("--client",type=Path)
    parser.add_argument("--variants",type=Path)
    options=parser.parse_args()
    run(options.vm.resolve(),options.program,options.output.resolve(),options.client,options.variants)
