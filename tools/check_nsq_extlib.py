"""Run the pure xlang NSQ package against nsqd and an independent wire peer."""
import argparse
from concurrent.futures import Future, ThreadPoolExecutor
from contextlib import contextmanager
import json
from pathlib import Path
import platform
import re
import shutil
import socket
import struct
import subprocess
import tarfile
import tempfile
import time
import urllib.request

from check_ml_extlibs import (PLATFORM, ROOT, WINDOWS, archive_package, command, compiler_identity,
                              download, sha, tree, verify)

BINDING = ROOT / "lib/bindings/nsq"
DIST = "nsq-1.3.0." + ("windows" if WINDOWS else "linux") + "-amd64.go1.21.5"
URL = f"https://s3.amazonaws.com/bitly-downloads/nsq/{DIST}.tar.gz"
DIGEST = ("5c61e44bc0bb9b978e30fed1d5c739449c2a432dd749f2539836b7f2e15cc86b" if WINDOWS else
          "eeeb62e003ca7c514b6cb6ef1bbe9d3754f14657ef276e3ebb54b5d57bd7988a")


def build(work):
    package = work / "extlibs/nsq"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def reference(work, fetch):
    path = work.parent / "downloads" / (DIST + ".tar.gz")
    download(path, URL, DIGEST, fetch)
    binary = work / ("nsqd.exe" if WINDOWS else "nsqd")
    with tarfile.open(path) as archive:
        item = archive.getmember(f"{DIST}/bin/{binary.name}")
        if not item.isfile() or item.size > 32 << 20:
            raise ValueError("Invalid nsqd binary in archive")
        with archive.extractfile(item) as source, binary.open("xb") as out:
            shutil.copyfileobj(source, out)
    binary.chmod(0o700)
    version = command([binary, "--version"], work).strip()
    if not version.startswith("nsqd v1.3.0 "):
        raise ValueError(version)
    return binary, version


@contextmanager
def server(binary, work):
    data = work / "broker"
    data.mkdir()
    log = work / "nsqd.log"
    args = [binary, "--tcp-address=127.0.0.1:0", "--http-address=127.0.0.1:0", "--https-address=",
            "--broadcast-address=127.0.0.1", f"--data-path={data}", "--node-id=17", "--msg-timeout=4s"]
    with log.open("wb") as output:
        process = subprocess.Popen(args, cwd=work, stdout=output, stderr=subprocess.STDOUT,
                                   creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        try:
            until = time.monotonic() + 30
            while process.poll() is None and time.monotonic() < until:
                text = log.read_text(encoding="utf-8", errors="replace")
                ports = dict(re.findall(r"(TCP|HTTP): listening on 127\.0\.0\.1:(\d+)", text))
                if "TCP" in ports and "HTTP" in ports:
                    yield ports
                    return
                time.sleep(0.05)
            raise RuntimeError(f"nsqd startup failed, see {log}")
        finally:
            if process.poll() is None:
                process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=10)


def wire_peer(listener, mode):
    # Use an independent peer to split a frame at a deterministic boundary.
    def packet(kind, payload):
        return struct.pack(">II", len(payload) + 4, kind) + payload

    def exact(stream, expected):
        actual = stream.read(len(expected))
        if actual != expected:
            raise ValueError(f"Expected {expected!r}, got {actual!r}")

    def body(stream):
        size, = struct.unpack(">I", stream.read(4))
        if size > 4096:
            raise ValueError("Oversized test request")
        return stream.read(size)

    @contextmanager
    def connection(subscription=None):
        with listener.accept()[0] as conn:
            conn.settimeout(15)
            with conn.makefile("rb") as stream:
                exact(stream, b"  V2IDENTIFY\n")
                info = json.loads(body(stream))
                if info["feature_negotiation"] or info["client_id"] != "xlang":
                    raise ValueError("Unexpected NSQ negotiation")
                if (info.get("heartbeat_interval") == -1) != (subscription is None):
                    raise ValueError("Unexpected heartbeat setting")
                conn.sendall(ok)
                if subscription:
                    exact(stream, b"SUB " + subscription + b" test\n")
                    conn.sendall(ok)
                    exact(stream, b"RDY 1\n")
                yield conn, stream

    ok = packet(0, b"OK")
    heartbeat = packet(0, b"_heartbeat_")
    header = struct.pack(">QH", 1700000000123456789, 513) + b"0123456789abcdef"
    message = packet(2, header + b"\xff\0test")
    with connection(b"wire") as (consumer, reader):
        consumer.sendall(heartbeat + message[:13])
        exact(reader, b"NOP\n")
        with connection() as (publisher, writer):
            exact(writer, b"PUB ready\n")
            if body(writer) != b"continue":
                raise ValueError("Expected synchronization message")
            publisher.sendall(heartbeat + ok)
            exact(writer, b"NOP\n")
        consumer.sendall(message[13:])
        exact(reader, b"TOUCH 0123456789abcdef\nRDY 0\nFIN 0123456789abcdef\nCLS\n")
        consumer.sendall(packet(0, b"CLOSE_WAIT"))

    failures = {
        b"error": packet(1, b"E_PUB_FAILED rejected"),
        b"short": struct.pack(">I", 3) + b"abc",
        b"type": packet(7, b"OK"),
        b"partial": ok[:-1],
        b"unknown": packet(0, b"NOT_OK"),
        b"oversize": struct.pack(">I", 0x7fffffff),
    }
    for name, reply in failures.items():
        with connection() as (conn, stream):
            exact(stream, b"PUB bad\n")
            if body(stream) != name:
                raise ValueError("Unexpected retry")
            conn.sendall(reply)
    with connection() as (conn, stream):
        exact(stream, b"PUB bad\n")
        if body(stream) != b"lost ack" or stream.read(1):
            raise ValueError("Expected client timeout and close after an uncertain publication")
    invalid = {b"badid": header[:-1] + b"\nx", b"truncated": header[:25], b"large": header + b"1234567"}
    for name, payload in invalid.items():
        with connection(name) as (conn, stream):
            conn.sendall(packet(2, payload))
    with connection(b"interrupted") as (conn, stream):
        conn.sendall(message[:13])
    with connection(b"interrupted") as (conn, stream):
        conn.sendall(message)
        exact(stream, b"RDY 0\nFIN 0123456789abcdef\nCLS\n")
        conn.sendall(packet(0, b"CLOSE_WAIT"))
    with connection(b"window") as (conn, stream):
        conn.sendall(message)
        exact(stream, b"RDY 2\n")
        retry = struct.pack(">QH", 1700000000123456789, 514) + b"0123456789abcdef"
        conn.sendall(packet(2, retry + b"\xff\0test"))
        exact(stream, b"RDY 0\nTOUCH 0123456789abcdef\nRDY 0\nFIN 0123456789abcdef\nCLS\n")
        conn.sendall(packet(0, b"CLOSE_WAIT"))
    with connection(b"failed") as (conn, stream):
        conn.sendall(message)
        exact(stream, b"RDY 2\n")
        conn.sendall(message[:13])
    return {"mode": mode, "sameIdReplacement": True, "pendingEof": True, "heartbeats": 2, "ackTimeout": True, "badResponses": len(failures), "badDeliveries": len(invalid),
            "partialEofReconnect": True,
            "partialFrameBytes": 13, "verifiedControls": ["RDY", "TOUCH", "FIN", "CLS", "NOP"]}


def broker_stats(port, expected):
    http = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    fields = ("message_count", "requeue_count", "timeout_count", "depth", "in_flight_count", "deferred_count")
    with http.open(f"http://127.0.0.1:{port}/stats?format=json", timeout=10) as response:
        topics = json.load(response)["topics"]
    if {item["topic_name"] for item in topics} != set(expected) or len(topics) != len(expected):
        raise ValueError(f"Unexpected nsqd topics: {[topic['topic_name'] for topic in topics]}")
    result = {}
    for topic in topics:
        name = topic["topic_name"]
        channel, = topic["channels"]
        count, retries, expired = expected[name]
        counts = [channel[field] for field in fields]
        if (topic["depth"] or topic["message_count"] != count or
                counts != [count, retries, expired, 0, 0, 0]):
            raise ValueError(f"Unexpected broker stats for {name}: {counts}")
        result[name] = dict(zip(fields, counts))
    return dict(sorted(result.items()))


def exercise(package, binary, work):
    expected = {}
    jobs = []
    # Published, explicitly requeued, expired on a disconnected client.
    scenarios = {"delivery.xl": (1, 0, 0), "limits.xl": (1, 0, 0), "flow.xl": (6, 1, 1),
                 "jobs.xl": (2, 0, 0), "window.xl": (5, 1, 2)}

    def peer(mode):
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen(1)
            listener.settimeout(30)
            port = str(listener.getsockname()[1])
            ready[mode].set_result(port)
            return wire_peer(listener, mode)

    def prepare(case, script):
        def start(mode):
            if script.name == "wire.xl":
                jobs.append(pool.submit(peer, mode))
                return [ready[mode].result(timeout=10)]
            topic = script.stem + "_" + mode
            expected[topic] = scenarios[script.name]
            return [ports["TCP"], topic]
        return start if script.name in scenarios or script.name == "wire.xl" else []

    with server(binary, work) as ports, ThreadPoolExecutor(max_workers=2) as pool:
        ready = {mode: Future() for mode in ("jit", "aot")}
        tests = verify(package, None, work, prepare=prepare)
        peers = [job.result(timeout=35) for job in jobs]
        if [item["mode"] for item in peers] != ["jit", "aot"]:
            raise ValueError("Missing wire tests")
        if set(expected) != {Path(script).stem + "_" + mode for script in scenarios for mode in ("jit", "aot")}:
            raise ValueError("Missing nsqd scenario")
        stats = broker_stats(ports["HTTP"], expected)
    return tests, peers, stats


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Use an external work directory")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"nsq-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    binary, version = reference(work, args.fetch)
    archive, package = build(work)
    tests, peers, stats = exercise(package, binary, work)
    report = {
        "name": "nsq", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": {"nsqd": version, "url": URL, "distributionSha256": DIGEST, "executableSha256": sha(binary),
                      "messageTimeoutMs": 4000, "stats": stats, "wirePeers": peers},
        "builders": {name: sha(ROOT / "tools" / name) for name in ("check_nsq_extlib.py", "check_ml_extlibs.py")},
        "checks": ["check", "JIT", "AOT", "real nsqd PUB, MPUB, DPUB, SUB, RDY, FIN, REQ, TOUCH and CLS",
                   "1 MiB binary message, explicit requeue, disconnect redelivery, stale delivery rejection",
                   "out-of-order acknowledgement, bounded delivery window and same-ID replacement",
                   "heartbeat and timeout recovery, partial frames, malformed messages and lost publish reply"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"nsq-{PLATFORM}-repeat-", dir=base))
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
