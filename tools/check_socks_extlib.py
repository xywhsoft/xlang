"""Verify SOCKS5 with a fixed route to a private loopback echo service."""
import argparse
from contextlib import contextmanager, ExitStack
import json
from pathlib import Path
import platform
import shutil
import socket
import socketserver
import sys
import tempfile
import threading
import time

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify


BINDING = ROOT / "lib/bindings/socks"


def build(work):
    package = work / "extlibs/socks"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def take(sock, count):
    data = bytearray()
    while len(data) < count:
        block = sock.recv(count - len(data))
        if not block:
            raise EOFError(f"Missing {count - len(data)} bytes")
        data.extend(block)
    return bytes(data)


class Echo(socketserver.BaseRequestHandler):
    def handle(self):
        sock = self.request
        sock.settimeout(30)
        sock.sendall(b"hi\0!")
        size = int.from_bytes(take(sock, 4), "big")
        if size not in (4, 65536):
            raise ValueError("Unexpected echo length")
        expected = b"ping" if size == 4 else b"\0\xffabcdefghijklmn" * 4096
        value = take(sock, size)
        if value != expected:
            raise ValueError("Unexpected application data")
        self.server.seen.append(size)
        sock.sendall(value)


class FixedRoute(socketserver.BaseRequestHandler):
    """Test peer with exactly one hardwired destination in this process."""
    def handle(self):
        sock = self.request
        sock.settimeout(30)
        if take(sock, 3) != b"\x05\x01\x00":
            raise ValueError("Unexpected greeting")
        if self.server.mode == "unsupported":
            self.server.seen.append("unsupported")
            sock.sendall(b"\x05\xff")
            return
        sock.sendall(b"\x05")
        time.sleep(0.01)
        sock.sendall(b"\x00")
        prefix = take(sock, 4)
        if prefix == b"\x05\x01\x00\x01" and take(sock, 4) == b"\x7f\0\0\x01":
            target = "ipv4"
        elif prefix == b"\x05\x01\x00\x03" and take(sock, 10) == b"\x09localhost":
            target = "domain"
        else:
            raise ValueError("Only the loopback fixture is allowed")
        if int.from_bytes(take(sock, 2), "big") != self.server.origin[1]:
            raise ValueError("Wrong fixed target port")
        if self.server.mode == "decline":
            self.server.seen.append("decline")
            sock.sendall(b"\x05\x05\0\x01\0\0\0\0\0\0")
            return
        if self.server.mode == "truncated":
            self.server.seen.append("truncated")
            sock.sendall(b"\x05\x00\0\x01\x7f")
            return
        with socket.create_connection(self.server.origin, timeout=30) as origin:
            self.server.seen.append(target)
            if target == "domain":
                reply = b"\x05\x00\0\x03\x09localhost"
            else:
                reply = b"\x05\x00\0\x01\x7f\0\0\x01"
            tail = origin.getsockname()[1].to_bytes(2, "big") + take(origin, 4)
            sock.sendall(reply[:3])
            time.sleep(0.01)
            sock.sendall(reply[3:] + tail)
            size = 4 if target == "ipv4" else 65536
            origin.sendall(take(sock, size + 4))
            echoed = take(origin, size)
            sock.sendall(echoed[:1])
            sock.sendall(echoed[1:])


@contextmanager
def listener(handler, origin=None, mode="normal"):
    with socketserver.TCPServer(("127.0.0.1", 0), handler) as server:
        server.seen = []
        server.origin = origin
        server.mode = mode
        thread = threading.Thread(target=server.serve_forever, args=(0.05,), daemon=True)
        thread.start()
        try:
            yield server
        finally:
            server.shutdown()
            thread.join(5)


def exercise(work, package):
    def prepare(case, source):
        if source.name in ("echo.xl", "transfer.xl"):
            return [str(route.server_address[1]), str(origin.server_address[1])]
        if source.name == "failures.xl":
            return [str(s.server_address[1]) for s in failures] + [str(origin.server_address[1])]
        return []

    modes = ("decline", "unsupported", "truncated")
    with ExitStack() as stack:
        origin = stack.enter_context(listener(Echo))
        route = stack.enter_context(listener(FixedRoute, origin.server_address))
        failures = [stack.enter_context(listener(FixedRoute, origin.server_address, mode)) for mode in modes]
        tests = verify(package, None, work, prepare=prepare)
    if route.seen != ["ipv4"] * 2 + ["domain"] * 2 or origin.seen != [4, 4, 65536, 65536]:
        raise RuntimeError("Incorrect application payload or connection count")
    if any(s.seen != [mode, mode] for s, mode in zip(failures, modes, strict=True)):
        raise RuntimeError("Missing negotiation error cases")
    return tests, {"fixedTarget": "127.0.0.1", "addressTypes": route.seen, "echoedBytes": origin.seen,
                   "failureModes": modes}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the SOCKS5 fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"socks-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_socks_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package)
    report = {
        "name": "socks", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "fixed loopback TCP target, IPv4 and domain SOCKS5 CONNECT",
                   "fragmented negotiation, coalesced initial application data, 64 KiB binary echo",
                   "IPv6 frame round trip, long domain, declined, unsupported and truncated negotiation"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"socks-{PLATFORM}-repeat-", dir=base))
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
