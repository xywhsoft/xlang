"""Exercise both local SocketCAN and the socketcand client on an isolated RAM guest."""
import hashlib
import re

from check_canbus_extlib import ECHO, FD, KERNEL, SOURCES, device_files
from check_ml_extlibs import sha


# No Ethernet device, port forwarding or access to any host bus. Linux
# integration cases run before the gateway is started on guest loopback.
START = """mount -t devtmpfs devtmpfs /dev || failed devtmpfs
for mod in can can-dev can-bcm can-raw vcan; do insmod /$mod.ko || failed "$mod"; done
ifconfig lo 127.0.0.1 up || failed loopback
/busybox ip link add vcan0 type vcan || failed add-fd
/busybox ip link set vcan0 mtu 72 || failed fd-mtu
ifconfig vcan0 up || failed vcan0
/busybox ip link add vcan1 type vcan || failed add-classic
/busybox ip link set vcan1 mtu 16 || failed classic-mtu
ifconfig vcan1 up || failed vcan1
""" + ECHO

GATEWAY = """sleep 1
echo SOCKETCAND-START
/socketcand -n -l lo -i vcan0 -v >gateway.log 2>&1 &
gateway=$!
i=0
until awk '$2 == "0100007F:7360" && $4 == "0A" {up=1} END {exit !up}' /proc/net/tcp; do
    i=$((i+1))
    if [ "$i" -gt 30 ] || ! kill -0 "$gateway" 2>/dev/null; then
        cat gateway.log >current
        failed gateway-start
    fi
    sleep 1
done"""

STOP = """kill -0 "$gateway" || failed gateway-exit
sleep 1
echo VCAN-END"""


def inputs(work, files, fetch):
    kernel, tools = device_files(work, fetch, ethernet=False)
    (work / "vmlinuz64").write_bytes(kernel)
    files.update(tools)
    return {"inputs": {name: spec[1] for name, spec in SOURCES.items()},
            "socketcandSha256": hashlib.sha256(tools["socketcand"]).hexdigest(),
            "interfaces": {"vcan0": 72, "vcan1": 16}}


def kernel_metadata(work, guest):
    guest["kernelArchive"] = KERNEL
    guest["kernelArchiveSha256"] = SOURCES[KERNEL][1]
    guest["bootSha256"] = {**guest["bootSha256"], "vmlinuz64": sha(work / "vmlinuz64")}


def traffic(log):
    """Reject missing, reordered, duplicate or malformed candump output in either phase."""
    lines = log.read_text(encoding="utf8", errors="replace").splitlines()
    if lines.count("SOCKETCAND-START") != 1 or lines.count("VCAN-END") != 1:
        raise ValueError("Incomplete virtual CAN run")
    boundary, end = lines.index("SOCKETCAND-START"), lines.index("VCAN-END")
    if end <= boundary or any(l.startswith("OBSERVED") for l in lines[end:]):
        raise ValueError("Out-of-order virtual CAN traffic")

    def observed(group):
        frames = []
        for line in group:
            if line.startswith("OBSERVED"):
                m = re.fullmatch(r"OBSERVED ([A-F0-9#]+)", line)
                if not m:
                    raise ValueError("Malformed candump output")
                frames.append(m.group(1))
        return frames

    direct, gateway = observed(lines[:boundary]), observed(lines[boundary:end])
    exchange = ["123#00AB7FFF", "456#FE00CAFE", "00000123#", "00000456#", "7FF#FF00010203040506",
                "1FFFFFFF#0102030405060708", "00000012##5" + FD, "012##5" + FD]
    filters = ["0000012A#41", "130#42", "125#43", "125#44", "00000125#45", "000##4", "000#46", "701#47"]
    if direct != ["321#000102FF", *exchange, *filters] or gateway != exchange:
        raise ValueError(f"Incorrect virtual CAN traffic: {direct}, {gateway}")
    return {"socketCAN": direct, "socketcand": gateway}
