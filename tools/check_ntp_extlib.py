"""Check the xlang NTP client against independent local IPv4 and IPv6 UDP peers."""
import argparse
from contextlib import ExitStack, contextmanager
from itertools import combinations
import json
import os
from pathlib import Path
import platform
import random
import shutil
import socket
import tempfile
import threading
import time

from check_ml_extlibs import PLATFORM, ROOT, XL, archive_package, command, compiler_identity, sha, tree, verify


BINDING = ROOT / "lib/bindings/ntp"


def build(work):
    package = work / "extlibs/ntp"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


SCENARIOS = ["filter", "v3-ipv6", "rate", "unsynced", "stratum16", "reversed", "timeout", "recovery",
             "clock-v4", "clock-v6", "clock-outlier"]


def timestamp(value):
    return (value & ((1 << 64) - 1)).to_bytes(8, "big")


def reply(head, stratum, request, received, sent, code=b"LOCL"):
    return bytes([head, stratum, 6, 0xec]) + bytes(8) + code + timestamp(received - (1 << 32)) + \
        request[40:] + timestamp(received) + timestamp(sent)


@contextmanager
def scripted_peer(mode):
    completed = []
    errors = []
    stop = threading.Event()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as ipv4, \
            socket.socket(socket.AF_INET6, socket.SOCK_DGRAM) as ipv6, \
            socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as other:
        ipv4.bind(("127.0.0.1", 0))
        ipv6.bind(("::1", 0))
        other.bind(("127.0.0.1", 0))
        ipv4.settimeout(0.25)
        ipv6.settimeout(0.25)
        other.settimeout(0.25)

        def serve():
            previous = set()
            for name in SCENARIOS:
                v6 = name in ("v3-ipv6", "clock-v6")
                endpoint = other if name == "clock-outlier" else ipv6 if v6 else ipv4
                while not stop.is_set():
                    try:
                        request, addr = endpoint.recvfrom(65535)
                        break
                    except socket.timeout:
                        continue
                else:
                    return
                prefix = bytes([0x1b if name == "v3-ipv6" else 0x23]) + bytes(39)
                if len(request) != 48 or request[:40] != prefix:
                    raise ValueError(f"Unexpected {name} request: {request.hex()}")
                t = int.from_bytes(request[40:], "big")
                if not t or t in previous:
                    raise ValueError("Zero or reused transmit timestamp")
                previous.add(t)
                local = time.time() + 2208988800
                delta = ((t / (1 << 32) - local + (1 << 31)) % (1 << 32)) - (1 << 31)
                if abs(delta) > 120:
                    raise ValueError(f"Transmit time differs from local UTC by {delta} seconds")
                if name in ("filter", "timeout"):
                    target = t + (1 << 31)
                    good = reply(0x24, 2, request, target, target)
                    other.sendto(reply(0x24, 7, request, t, t), addr)
                    endpoint.sendto(good[:-1], addr)
                    endpoint.sendto(good + bytes(4), addr)
                    stale = good[:24] + timestamp(t ^ 1) + good[32:]
                    endpoint.sendto(stale, addr)
                    if name == "filter":
                        endpoint.sendto(good, addr)
                elif name == "v3-ipv6":
                    target = t - (1 << 30)
                    endpoint.sendto(reply(0x9c, 1, request, target, target), addr)
                elif name == "rate":
                    endpoint.sendto(reply(0xe4, 0, request, 0, 0, b"RATE"), addr)
                elif name == "unsynced":
                    endpoint.sendto(reply(0xe4, 2, request, t, t), addr)
                elif name == "stratum16":
                    endpoint.sendto(reply(0x24, 16, request, t, t), addr)
                elif name == "reversed":
                    endpoint.sendto(reply(0x24, 2, request, t, t - (1 << 30)), addr)
                elif name == "recovery":
                    endpoint.sendto(reply(0x24, 3, request, t, t), addr)
                elif name.startswith("clock-"):
                    target = t + ((120 if name == "clock-outlier" else 0) << 32)
                    endpoint.sendto(reply(0x24, 2, request, target, target), addr)
                completed.append(name)

        def worker():
            try:
                serve()
            except Exception as error:
                errors.append(error)

        thread = threading.Thread(target=worker, daemon=True)
        thread.start()
        try:
            yield [str(peer.getsockname()[1]) for peer in (ipv4, ipv6, other)], completed
        finally:
            stop.set()
            thread.join(timeout=5)
            if thread.is_alive():
                raise RuntimeError(f"{mode} UDP peer did not stop")
            if errors:
                raise errors[0]


def vector_file(work):
    def stamp(ns):
        return (((ns + 2208988800 * 10**9) << 32) + 500_000_000) // 10**9

    rng = random.Random(5905)
    data = []
    for i in range(512):
        version = 3 + i % 2
        sent = rng.randrange(-2208988800000000000, 7000000000000000001)
        error = rng.randrange(-10000000000000, 10000000000000)
        outbound, inbound = rng.randrange(10**9), rng.randrange(10**9)
        processing = rng.randrange(10**8)
        remote = sent + outbound + error
        received = sent + outbound + processing + inbound
        request = bytes([version * 8 + 3]) + bytes(39) + timestamp(stamp(sent))
        response = reply(version * 8 + 4, 2, request, stamp(remote), stamp(remote + processing))
        twice = 2 * error + outbound - inbound
        offset = abs(twice) // 2 * (-1 if twice < 0 else 1)
        data.append(f"{sent} {received} {version} {request.hex()} {response.hex()} "
                    f"{remote} {remote + processing} {offset} {outbound + inbound}\n")
    path = work / "vectors.txt"
    path.write_bytes("".join(data).encode("ascii"))
    return path


def consensus_file(work):
    """Enumerate every source subset independently of the library's endpoint scan."""
    rng = random.Random(4627)
    sent = 1_700_000_000_000_000_000
    origin = ((sent // 10**9) + 2208988800) << 32
    request = bytes(40) + timestamp(origin)
    cases = {"accepted": 0, "ambiguous": 0, "insufficient": 0}
    lines = []
    for index in range(256):
        size = rng.randint(3, 8)
        minimum = rng.randint(2, size) if index % 3 == 0 else 2
        slack = rng.randint(0, 5) * 100_000
        records = []
        intervals = []
        latest = sent
        for i in range(size):
            delay = rng.randrange(0, 10_000_000)
            shift = rng.randint(-15, 15) * (1_000_000 if index % 2 else 150_000)
            ticks = ((shift + delay // 2) * (1 << 32) + 500_000_000) // 10**9
            target = origin + ticks
            root = rng.randrange(-64, 96)
            spread = rng.randrange(64)
            wire = reply(0x24, 2, request, target, target)
            wire = wire[:4] + root.to_bytes(4, "big", signed=True) + spread.to_bytes(4, "big") + wire[12:]
            records.append(f"{sent + delay} {wire.hex()}")
            latest = max(latest, sent + delay)
            twice = shift * 2 - delay % 2
            offset = abs(twice) // 2 * (-1 if twice < 0 else 1)
            margin = (delay + max(root, 0) * 10**9 // 65536 + 1) // 2 + spread * 10**9 // 65536 + slack
            intervals.append((offset - margin, offset + margin))
        winners = []
        for count in range(size, max(minimum, size // 2 + 1) - 1, -1):
            for subset in combinations(range(size), count):
                low = max(intervals[i][0] for i in subset)
                high = min(intervals[i][1] for i in subset)
                if low <= high:
                    winners.append((low, high, subset))
            if winners:
                break
        result = "reject"
        if len(winners) == 1:
            cases["accepted"] += 1
            low, high, subset = winners[0]
            result = f"{low} {high} {latest + (low + high) // 2} " + ",".join(map(str, subset))
        else:
            cases["ambiguous" if winners else "insufficient"] += 1
        lines.extend([f"{size} {slack} {minimum} {result}", *records])
    assert all(cases.values())
    path = work / "consensus.txt"
    path.write_bytes(("\n".join(lines) + "\n").encode("ascii"))
    return path, cases


def exercise(work, package):
    snippets = (package / "README.md").read_text(encoding="utf-8").split("```xl\n")[1:]
    if not snippets:
        raise ValueError("Missing NTP usage example")
    for index, snippet in enumerate(snippets):
        source = work / f"readme-{index}.xl"
        source.write_text(snippet.split("```", 1)[0], encoding="utf-8")
        command([XL, "check", source], work, dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent)))

    scenarios = {}
    agreement, cases = consensus_file(work)
    with ExitStack() as peers:
        def prepare(case, source):
            if source.name == "vectors.xl":
                return [str(vector_file(work))]
            if source.name == "agreement.xl":
                return [str(agreement)]

            def arguments(mode):
                ports, completed = peers.enter_context(scripted_peer(mode))
                scenarios[mode] = completed
                return ports
            return arguments if source.name == "loopback.xl" else []

        tests = verify(package, None, work, prepare=prepare)
    if scenarios != {"jit": SCENARIOS, "aot": SCENARIOS}:
        raise ValueError(f"Incomplete UDP scenarios: {scenarios}")
    return tests, scenarios, cases


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Use an external work directory")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"ntp-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    archive, package = build(work)
    tests, scenarios, cases = exercise(work, package)
    report = {
        "name": "ntp", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": {"peer": "local Python UDP IPv4 and IPv6", "scenarios": scenarios,
                      "consensus": cases, "consensusSha256": sha(work / "consensus.txt"),
                      "vectors": 512, "vectorsSha256": sha(work / "vectors.txt")},
        "builders": {name: sha(ROOT / "tools" / name)
                     for name in ("check_ntp_extlib.py", "check_ml_extlibs.py")},
        "checks": ["check", "JIT", "AOT", "xl check README samples from the unpacked archive",
                   "legacy request and decoder, independent UDP request inspection",
                   "SNTP v3/v4 timestamps, offset and delay, 2036 era rollover, negative Unix time",
                   "three UDP time sources and 256 packet sets vs exhaustive majority subset enumeration",
                   "source and origin filtering, truncated and oversized packets, RATE, LI, stratum and reversal",
                   "bounded timeout and successful follow-up query"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"ntp-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical source archive in another directory")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
