"""Linux RAM guest for IPv4 and IPv6 SNTP tests with local scripted sources."""
import hashlib
import subprocess

from check_canbus_extlib import KERNEL, SOURCES, deb_files
from check_ml_extlibs import ROOT, sha
from check_ntp_extlib import SCENARIOS, consensus_file, vector_file
from core_device_guest import CLANG, SYSROOT, obtain

PEER = ROOT / "tools/fixtures/ntp_peer.c"
ARGUMENTS = {"agreement.xl": " /consensus.txt", "vectors.xl": " /vectors.txt",
             "loopback.xl": " 18123 18124 18125"}

START = """mount -t devtmpfs devtmpfs /dev || failed devices
ifconfig lo 127.0.0.1 up || failed loopback
grep -q lo /proc/net/if_inet6 || failed ipv6
"""

BEFORE = """/ntp-peer >peer.log 2>&1 &
peer=$!
i=0
until test -f peer-ready; do
    i=$((i+1))
    if [ "$i" -ge 30 ] || ! kill -0 "$peer" 2>/dev/null; then
        cat peer.log >current
        failed peer-init
    fi
    sleep 1
done"""

AFTER = """wait "$peer" || { cat peer.log >current; failed peer-exit; }
test ! -s peer.log || { cat peer.log >current; failed peer-output; }"""


def kernel(work, guest, fetch):
    # The default Tiny Core kernel lacks IPv6. Reuse the CAN test's pinned Debian kernel.
    archive = obtain(work.parent / "downloads", KERNEL, *SOURCES[KERNEL], fetch)
    name = "vmlinuz-6.1.0-50-amd64"
    image = deb_files(archive, {name})[name]
    (work / "vmlinuz64").write_bytes(image)
    guest["kernelArchive"] = KERNEL
    guest["kernelArchiveSha256"] = SOURCES[KERNEL][1]
    guest["bootSha256"] = {**guest["bootSha256"], "vmlinuz64": hashlib.sha256(image).hexdigest()}


def inputs(work, files):
    peer = work / "ntp-peer"
    subprocess.run([CLANG, "--target=x86_64-linux-gnu", f"--sysroot={SYSROOT}", "-fuse-ld=lld", "-O2",
                    "-std=c11", "-Wall", "-Wextra", "-Werror", PEER, "-o", peer],
                   cwd=work, check=True, timeout=120)
    stamps = vector_file(work)
    sets, counts = consensus_file(work)
    for path in (peer, stamps, sets):
        files[path.name] = path.read_bytes()
    return {"peerSha256": sha(peer), "scenarios": SCENARIOS, "vectors": 512, "vectorsSha256": sha(stamps),
            "consensus": counts, "consensusSha256": sha(sets)}
