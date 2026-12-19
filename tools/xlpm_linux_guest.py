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

from check_cross import check_binary


def emit(stream, number, name, content):
    path = name.encode("ascii")+b"\0"
    header = b"070701"+b"".join(b"%08X"%v for v in (
        number,0o100755 if content else 0,0,0,1,0,len(content),0,0,0,0,len(path),0))
    stream.write(header+path+b"\0"*((-len(header)-len(path))%4))
    stream.write(content+b"\0"*((-len(content))%4))


def run(vm, program, output):
    program = program.resolve(strict=True)
    check_binary(program,"linux_x64")
    payload = program.read_bytes()
    qemu = vm/"QEMU"/("qemu-system-x86_64.exe" if os.name=="nt" else "qemu-system-x86_64")
    output.mkdir(parents=True,exist_ok=False)
    boot = b"""#!/bin/bash
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
mount -t tmpfs -o size=96m tmpfs /tmp
export HOME=/tmp LANG=C.UTF-8
cd /tmp
echo XLPM_BOOT
(ulimit -c 0 -f 8192 -t 120 -v 393216; /xlpm-test </dev/null)
echo XLPM_EXIT=$?
/bin/busybox poweroff -f
"""
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        init = Path(tmp)/"initramfs"
        with init.open("wb") as stream:
            for name in ("initrd.gz","user.gz"):
                with (vm/name).open("rb") as source:
                    shutil.copyfileobj(source,stream)
            stream.write(bytes(-stream.tell()%4))
            emit(stream,1,"xlpm-init",boot)
            emit(stream,2,"xlpm-test",payload)
            emit(stream,3,"TRAILER!!!",b"")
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
    expected={"XLPM_BOOT","XLPM_NATIVE_OK","XLPM_EXIT=0"}
    if proc.returncode or not expected.issubset(data.splitlines()):
        raise RuntimeError("guest did not complete the behavior test")
    report=dict(target="linux_x64",environment="Debian amd64 / QEMU TCG",network=False,ran=True,
                artifact=sha256(payload).hexdigest(),behavior="XLPM_NATIVE_OK",log=sha256(log.read_bytes()).hexdigest(),
                guest={n:sha256((vm/n).read_bytes()).hexdigest() for n in ("linux","initrd.gz","user.gz")})
    (output/"guest.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf8")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vm",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("program",type=Path)
    options=parser.parse_args()
    run(options.vm.resolve(),options.program,options.output.resolve())
