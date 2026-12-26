"""Check the offline PCAP and PCAPNG source package against dpkt."""
import argparse
import io
import json
from pathlib import Path
import platform
import shutil
import struct
import sys
import tempfile
import zipfile

from check_ml_extlibs import ROOT, PLATFORM, archive_package, compiler_identity, download, sha, tree, verify

BINDING = ROOT / "lib/bindings/pcap"
WHEEL = "dpkt-1.9.8-py3-none-any.whl"
WHEEL_SHA = "4da4d111d7bf67575b571f5c678c71bddd2d8a01a3d57d489faf0a92c748fbfd"
URL = "https://files.pythonhosted.org/packages/11/79/479e2194c9096b92aecdf33634ae948d2be306c6011673e98ee1917f32c2/"
COUNT = 1024
NAMES = ("le-us.pcap", "le-ns.pcap", "be-us.pcap", "be-ns.pcap", "le-ns.pcapng", "be-us.pcapng")


def build(work):
    package = work / "extlibs/pcap"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def reference(work, fetch):
    path = work.parent / "downloads" / WHEEL
    download(path, URL + WHEEL, WHEEL_SHA, fetch)
    with zipfile.ZipFile(path) as wheel:
        wheel.extractall(work / "reference")
    sys.path.insert(0, str(work / "reference"))
    import dpkt
    if not Path(dpkt.__file__).is_relative_to(work / "reference"):
        raise ValueError("Unexpected dpkt import")
    return dpkt


def interface(ng, big, link, snap, resolution, offset=0):
    block = ng.InterfaceDescriptionBlock if big else ng.InterfaceDescriptionBlockLE
    option = ng.PcapngOption if big else ng.PcapngOptionLE
    opts = [option(code=9, data=bytes([resolution]))]
    if offset:
        opts.append(option(code=14, data=struct.pack(">q" if big else "<q", offset)))
    return bytes(block(linktype=link, snaplen=snap, opts=opts + [option()]))


def enhanced(ng, big, index, ticks, data, original):
    block = ng.EnhancedPacketBlock if big else ng.EnhancedPacketBlockLE
    raw = bytearray(bytes(block(iface_id=index, ts_high=ticks >> 32, ts_low=ticks & 0xffffffff, pkt_data=data)))
    # dpkt 1.9.8 emits identical captured and wire lengths by default.
    struct.pack_into(">I" if big else "<I", raw, 24, original)
    return bytes(raw)


def sections(ng):
    le = interface(ng, False, 101, 0, 128 + 10, -2)
    le += enhanced(ng, False, 0, 3584, b"test", 4)
    le += struct.pack("<III", 0x40001234, 12, 12)
    le += interface(ng, False, 1, 65535, 12, 7)
    le += enhanced(ng, False, 1, 5_123_456_789_321, b"other", 5)
    be = interface(ng, True, 228, 3, 128 + 40)
    be += enhanced(ng, True, 0, 9 << 38, b"abc", 8)
    be += struct.pack(">III4sI", 3, 20, 14, b"abc\0", 20)
    # Obsolete Packet Block, distinct from Enhanced Packet Block.
    ticks = 49 << 37
    options = struct.pack(">HH4sI", 1, 3, b"abc\0", 0)
    be += struct.pack(">IIHHIIII4s", 2, 48, 0, 0xffff, ticks >> 32, ticks & 0xffffffff, 3, 3, b"xyz\0")
    be += options + struct.pack(">I", 48)
    header = ng.SectionHeaderBlock(opts=[ng.PcapngOption(code=4, data=b"dpkt"), ng.PcapngOption()])
    return bytes(ng.SectionHeaderBlockLE(sec_len=len(le))) + le + bytes(header) + be


def captures(dpkt, name):
    ng, pc = dpkt.pcapng, dpkt.pcap
    big, nano, modern = name.startswith("be"), "-ns" in name, name.endswith("ng")
    if modern:
        header = ng.SectionHeaderBlock if big else ng.SectionHeaderBlockLE
        yield bytes(header()) + interface(ng, big, 1, 65535, 9 if nano else 6)
    else:
        header = pc.FileHdr if big else pc.LEFileHdr
        record = pc.PktHdr if big else pc.LEPktHdr
        magic = pc.TCPDUMP_MAGIC_NANO if nano else pc.TCPDUMP_MAGIC
        yield bytes(header(magic=magic, snaplen=65535, linktype=1))
    for i in range(COUNT):
        data = bytes.fromhex("02000000000102000000000288b5") + i.to_bytes(2, "big") + b"\xff" * (i % 103)
        length = len(data) + (20 if i % 3 == 0 else 0)
        seconds = 1700000000 + i
        fraction = (123456 + i) * 1000 + 789 if nano else 123456 + i
        if modern:
            ticks = seconds * (10**9 if nano else 10**6) + fraction
            yield enhanced(ng, big, 0, ticks, data, length)
        else:
            yield bytes(record(tv_sec=seconds, tv_usec=fraction, caplen=len(data), len=length)) + data


def compare(dpkt, case):
    result = {}
    for name in NAMES:
        reference = case / name
        digest = sha(reference)
        reader = dpkt.pcapng.Reader if name.endswith("ng") else dpkt.pcap.Reader
        expected = list(reader(io.BytesIO(reference.read_bytes())))
        if len(expected) != COUNT:
            raise ValueError(f"Unexpected number of records in {name}")
        for mode in ("jit", "aot"):
            output = case / f"{mode}-{name}"
            with output.open("rb") as stream:
                if list(reader(stream)) != expected or sha(output) != digest:
                    raise ValueError(f"Timestamps, metadata or data differ for {output}")
        result[name] = digest
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Choose a directory outside the repository")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"pcap-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    dpkt = reference(work, args.fetch)
    archive, package = build(work)
    exchanges = []

    def prepare(case, source):
        if source.name == "exchange.xl":
            exchanges.append(case)
            for name in NAMES:
                (case / name).write_bytes(b"".join(captures(dpkt, name)))
            (case / "mixed.pcapng").write_bytes(sections(dpkt.pcapng))
            return lambda mode: [mode]
        return []

    tests = verify(package, None, work, prepare=prepare)
    case, = exchanges
    report = {
        "name": "pcap", "platform": PLATFORM, "compiler": compiler, "sources": sources,
        "tests": tests, "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": {"wheel": WHEEL, "wheelSha256": WHEEL_SHA, "packetsPerFile": COUNT,
                      "identicalOutputs": compare(dpkt, case), "mixedSectionsSha256": sha(case / "mixed.pcapng")},
        "builders": {name: sha(ROOT / "tools" / name)
                     for name in ("check_pcap_extlib.py", "check_ml_extlibs.py")},
        "checks": ["check", "JIT", "AOT", "dpkt read and byte-identical write in six formats",
                   "mixed sections, multiple interfaces, decimal and binary resolutions, timestamp offset",
                   "enhanced, simple and legacy packet blocks, truncation, staged write and cancellation"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"pcap-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical package rebuild in another directory")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
