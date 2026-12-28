"""Verify CoAP with an isolated aiocoap resource, a client and a scripted IPv6 UDP peer."""
import argparse
import asyncio
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack, contextmanager
import json
from pathlib import Path
import platform
import shutil
import socket
import sys
import tempfile
import threading
import time
import zipfile

from check_ml_extlibs import PLATFORM, ROOT, archive_package, compiler_identity, download, sha, tree, verify


BINDING = ROOT / "lib/bindings/coap"
URL = ("https://files.pythonhosted.org/packages/4a/9a/"
       "265fd29af28ed2f775a9618421d3334e921767585819b337b5552f69b4aa/aiocoap-0.4.18-py3-none-any.whl")
DIGEST = "e07847c516ab4b5b90a92cd436ffe43b8b11198b14246a690d7e7b3ec0cd49c6"


LARGE = bytes((i * 37 + 9) % 256 for i in range(70013))
SMALL = LARGE[:4097]


def build(work):
    package = work / "extlibs/coap"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def reference(work, fetch):
    wheel = work.parent / "downloads" / URL.rsplit("/", 1)[1]
    download(wheel, URL, DIGEST, fetch)
    target = work / "aiocoap-dist"
    with zipfile.ZipFile(wheel) as archive:
        for entry in archive.infolist():
            if entry.filename.startswith("aiocoap/") and entry.filename.endswith(".py"):
                if not (target / entry.filename).resolve().is_relative_to(target):
                    raise ValueError("Unexpected wheel path")
                archive.extract(entry, target)
    sys.path.insert(0, str(target))
    import aiocoap
    if not Path(aiocoap.__file__).resolve().is_relative_to(target):
        raise RuntimeError("Expected the pinned aiocoap package")


def expect(actual, expected):
    if actual != expected:
        raise ValueError(f"Expected {expected!r}, received {actual!r}")


async def resource_server(ready, stop, results):
    import aiocoap as coap
    from aiocoap import resource

    class Sensor(resource.Resource):
        value = b"25.5"

        async def render_get(self, request):
            results.append(("GET", list(request.opt.uri_query), request.opt.accept))
            if self.value is None:
                return coap.Message(code=coap.NOT_FOUND)
            return coap.Message(payload=self.value, content_format=0)

        async def render_post(self, request):
            results.append(("POST", request.payload.hex(), request.opt.content_format))
            return coap.Message(code=coap.CREATED, payload=request.payload, location_path=("items", "7"))

        async def render_put(self, request):
            self.value = request.payload
            results.append(("PUT", self.value.hex(), request.opt.content_format))
            return coap.Message(code=coap.CHANGED)

        async def render_delete(self, request):
            self.value = None
            results.append(("DELETE",))
            return coap.Message(code=coap.DELETED)

    class Archive(resource.Resource):
        async def render_get(self, request):
            expect((list(request.opt.uri_query), request.opt.accept), (["rev=1", "tag=a&b"], 42))
            results.append(("GET archive", len(LARGE)))
            return coap.Message(payload=LARGE, content_format=42, etag=b"v1")

        async def render_put(self, request):
            expect((request.opt.uri_query, request.opt.accept, request.opt.content_format), (("rev=2", "tag=a&b"), 0, 42))
            if request.payload != LARGE:
                raise ValueError("Block1 PUT failed to reassemble the original bytes")
            results.append(("PUT archive", len(request.payload)))
            return coap.Message(code=coap.CHANGED, payload=b"stored", content_format=0)

        async def render_post(self, request):
            expect((request.opt.content_format, request.payload), (42, b"0123456789abcdef" * 2))
            results.append(("POST archive", len(request.payload)))
            return coap.Message(code=coap.CREATED, payload=b"accepted")

    site = resource.Site()
    site.add_resource(("archive",), Archive())
    site.add_resource(("sensors", "茶"), Sensor())
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        address = sock.getsockname()
    server = await coap.Context.create_server_context(site, bind=address, transports=["simplesocketserver"])
    try:
        ready.set_result(address[1])
        while not stop.is_set():
            await asyncio.sleep(0.1)
    finally:
        await server.shutdown()


async def resource_client(port_file, stop, blocks=False, upload=False):
    import aiocoap as coap

    while not stop.is_set():
        if port_file.exists():
            data = port_file.read_bytes()
            if data.endswith(b"\n"):
                break
        await asyncio.sleep(0.05)
    else:
        raise RuntimeError("No xlang UDP endpoint")
    port = int(data)
    context = await coap.Context.create_client_context(transports=["simple6"])
    try:
        if upload:
            request = coap.Message(code=coap.PUT, uri=f"coap://127.0.0.1:{port}/store",
                                   payload=SMALL, content_format=42)
            response = await asyncio.wait_for(context.request(request).response, 45)
            expect((response.code, response.payload, response.opt.content_format), (coap.CHANGED, b"stored", 0))
            return {"bytes": len(SMALL), "maxBlockSize": 128, "response": "stored"}
        if blocks:
            request = coap.Message(code=coap.GET, uri=f"coap://127.0.0.1:{port}/chunk", accept=42)
            response = await asyncio.wait_for(context.request(request).response, 35)
            expect((response.code, response.opt.content_format, response.opt.etag), (coap.CONTENT, 42, b"bin"))
            expect(response.payload, SMALL)
            return {"bytes": len(response.payload), "blocks": 33, "etag": "bin"}
        request = coap.Message(code=coap.PUT, uri=f"coap://127.0.0.1:{port}/light/level?u=1",
                               payload=b"\x00\xffon", content_format=42)
        response = await asyncio.wait_for(context.request(request).response, 20)
        expect((response.code, response.payload, response.opt.content_format), (coap.CHANGED, request.payload, 42))
        return "PUT 2.04, binary Content-Format 42"
    finally:
        await context.shutdown()


@contextmanager
def live_resource(pool):
    from concurrent.futures import Future

    ready = Future()
    stop = threading.Event()
    events = []

    def run():
        try:
            asyncio.run(resource_server(ready, stop, events))
        except Exception as error:
            if not ready.done():
                ready.set_exception(error)
            raise

    task = pool.submit(run)
    try:
        yield ready.result(timeout=40), events
    finally:
        stop.set()
        task.result(timeout=20)
    expect(events, [("GET", ["unit=C", "label=a&b"], 0), ("POST", "00ff", 42), ("PUT", "32362e30", 0),
                    ("GET", [], None), ("DELETE",), ("GET", [], None), ("GET archive", len(LARGE)),
                    ("PUT archive", len(LARGE)), ("POST archive", 32)])


def frame(kind, code, mid, token=b"", suffix=b""):
    return bytes([0x40 | kind << 4 | len(token), code]) + mid.to_bytes(2, "big") + token + suffix


def scripted_udp(peer, other, stop):
    import aiocoap as coap

    def receive():
        while not stop.is_set():
            try:
                return peer.recvfrom(65535)
            except socket.timeout:
                continue
        raise RuntimeError("UDP peer stopped early")

    def incoming(path):
        wire, source = receive()
        msg = coap.Message.decode(wire)
        expect((msg.opt.uri_path, len(msg.token)), ((path,), 8))
        return msg, source, wire

    msg, addr, wire = incoming("retry")
    expect(msg.mtype, coap.CON)
    # Drop the first request. A retransmission must keep all bytes and its source port.
    expect(receive(), (wire, addr))
    other.sendto(frame(2, 69, msg.mid, msg.token, b"\xffwrong peer"), addr)
    peer.sendto(b"\x40", addr)
    peer.sendto(frame(2, 69, msg.mid ^ 1, msg.token, b"\xffwrong id"), addr)
    peer.sendto(frame(2, 69, msg.mid, bytes([msg.token[0] ^ 1]) + msg.token[1:], b"\xffwrong token"), addr)
    peer.sendto(frame(2, 69, msg.mid, msg.token, b"\xffretried"), addr)

    msg, addr, _ = incoming("later")
    expect((msg.code, msg.payload), (coap.POST, b"ok"))
    peer.sendto(frame(2, 0, msg.mid), addr)
    # Longer than the maximum first retransmission timer. No retransmission after an empty ACK.
    if stop.wait(3.3):
        raise RuntimeError("Separate response cancelled")
    new_mid = msg.mid ^ 0x8000
    peer.sendto(frame(0, 68, new_mid, msg.token, b"\xffdone"), addr)
    expect(receive(), (frame(2, 0, new_mid), addr))

    msg, addr, _ = incoming("reset")
    peer.sendto(frame(3, 0, msg.mid), addr)
    msg, addr, _ = incoming("critical")
    peer.sendto(frame(2, 69, msg.mid, msg.token, b"\xd0\x56"), addr)
    msg, addr, _ = incoming("badetag")
    peer.sendto(frame(2, 0, msg.mid), addr)
    # A matched separate CON with an empty ETag must be rejected, not acknowledged.
    new_mid = msg.mid ^ 0x8000
    peer.sendto(frame(0, 69, new_mid, msg.token, b"\x40"), addr)
    expect(receive(), (frame(3, 0, new_mid), addr))
    msg, _, _ = incoming("silent")
    expect(msg.mtype, coap.NON)
    msg, addr, _ = incoming("last")
    peer.sendto(frame(2, 69, msg.mid, msg.token, b"\xfflast"), addr)
    return ["loss and retransmission", "peer, token and ID matching", "separate CON after empty ACK",
            "reset", "critical option", "RST for invalid separate ETag", "NON timeout", "recovery"]


def block_udp(peer, other, stop):
    import aiocoap as coap

    def receive():
        while not stop.is_set():
            try:
                return peer.recvfrom(65535)
            except socket.timeout:
                continue
        raise RuntimeError("Block2 peer stopped early")

    def incoming(path, block=(0, False, 1), previous=None):
        wire, remote = receive()
        msg = coap.Message.decode(wire)
        expect((msg.mtype, msg.code, msg.opt.uri_path, msg.opt.block2), (coap.CON, coap.GET, (path,), block))
        if previous is not None:
            first, addr = previous
            expect(remote, addr)
            expect(msg.mid, (first.mid + 1) & 65535)
            if msg.token == first.token:
                raise ValueError("Repeated Block2 token")
        if path == "data":
            expect((msg.opt.uri_query, msg.opt.accept), (("a=1", "a=2"), 42))
        return msg, remote

    def reply(pair, block=(0, True, 0), body=b"0123456789abcdef", tag=b"abc", fmt=42, separate=False):
        req, remote = pair
        message = coap.Message(code=coap.CONTENT, payload=body, content_format=fmt)
        message.mid = req.mid
        message.token = req.token
        message.mtype = coap.ACK
        message.opt.etag = tag
        message.opt.block2 = block
        # Deliberately low estimate. It does not determine the end of a transfer.
        message.opt.size2 = 10
        if separate:
            peer.sendto(frame(2, 0, req.mid), remote)
            message.mtype = coap.CON
            message.mid ^= 0x8000
        peer.sendto(message.encode(), remote)
        return message

    first = incoming("data", (0, False, 4))
    con = reply(first, separate=True)
    expect(receive(), (frame(2, 0, con.mid), first[1]))
    second = incoming("data", (1, False, 0), first)
    peer.sendto(con.encode(), second[1])
    expect(receive(), (frame(2, 0, con.mid), first[1]))
    reply(second, (1, False, 0), b"\x00\xffok")

    for path in ("etag", "losttag", "format", "order", "missing", "resize", "short", "large",
                 "szx", "repeat", "long", "over", "limit", "duplicatetag", "plain", "gone", "timeout"):
        first = incoming(path, None if path == "plain" else (0, False, 1))
        req, remote = first
        malformed = {
            "szx": b"\xd1\x0a\x07", "repeat": b"\xd0\x0a\x00", "long": b"\xd4\x0a\x00\x00\x00\x00",
            "duplicatetag": b"\x41a\x01a\xd0\x06",
        }
        if path in malformed:
            peer.sendto(frame(2, 69, req.mid, req.token, malformed[path]), remote)
        elif path == "short":
            reply(first, body=b"short")
        elif path == "large":
            reply(first, (0, False, 2), b"large")
        elif path == "over":
            reply(first, (0, False, 0), b"z" * 17)
        elif path == "plain":
            reply(first)
        else:
            reply(first)
            second = incoming(path, (1, False, 0), first)
            if path == "timeout":
                continue
            if path == "gone":
                req, remote = second
                peer.sendto(frame(2, 132, req.mid, req.token, b"\xffgone"), remote)
                continue
            block = {"order": (2, False, 0), "missing": None, "resize": (1, False, 1)}.get(path, (1, False, 0))
            tag = {"etag": b"xyz", "losttag": None}.get(path, b"abc")
            reply(second, block, b"abc" if path == "limit" else b"ab", tag, 0 if path == "format" else 42)
    req, remote = incoming("final")
    peer.sendto(frame(2, 69, req.mid, req.token, b"\xffdone"), remote)
    return ["Block2 negotiation, same endpoint, distinct MID and token", "size estimate, duplicate CON",
            "ETag, format, missing block, number and size changes", "malformed options, length and byte budget",
            "single exchange still rejects Block2", "error response, timeout and recovery"]


def upload_udp(peer, other, stop):
    import aiocoap as coap

    body = b"0123456789abcdef" * 3 + b"\x00\xff"
    tags = set()

    def receive():
        while not stop.is_set():
            try:
                return peer.recvfrom(65535)
            except socket.timeout:
                continue
        raise RuntimeError("Block1 peer stopped early")

    def incoming(path, block=(0, True, 1), previous=None):
        wire, remote = receive()
        msg = coap.Message.decode(wire)
        method = coap.PUT if path in ("store", "timeout", "small") else coap.POST
        expect((msg.mtype, msg.code, msg.opt.uri_path, msg.opt.block1), (coap.CON, method, (path,), block))
        if block is None:
            expect((msg.opt.size1, tuple(msg.opt.request_tag)), (None, ()))
            return msg, remote
        if path == "store":
            expect((msg.opt.uri_query, msg.opt.content_format, msg.opt.accept), (("a=1", "a=2"), 42, 0))
        number, more, exponent = block
        size = 16 << exponent
        expect(msg.payload, body[number * size:(number + 1) * size])
        expect(msg.opt.size1, len(body))
        tag, = msg.opt.request_tag
        expect(len(tag), 8)
        if previous is not None:
            last, addr = previous
            expect(remote, addr)
            expect(msg.mid, (last.mid + 1) & 65535)
            expect(msg.opt.request_tag, last.opt.request_tag)
            if msg.token == last.token:
                raise ValueError("Repeated Block1 token")
        elif tag in tags:
            raise ValueError("Repeated Request-Tag between uploads")
        else:
            tags.add(tag)
        return msg, remote

    def reply(pair, block=(0, True, 1), code=95, payload=b"", separate=False, **options):
        req, remote = pair
        msg = coap.Message(code=code, payload=payload, **options)
        msg.mtype, msg.mid, msg.token = coap.ACK, req.mid, req.token
        if block is not None:
            msg.opt.block1 = block
        if separate:
            peer.sendto(frame(2, 0, req.mid), remote)
            msg.mtype = coap.CON
            msg.mid ^= 0x8000
        peer.sendto(msg.encode(), remote)
        return msg

    first = incoming("store")
    con = reply(first, (0, True, 0), separate=True)
    expect(receive(), (frame(2, 0, con.mid), first[1]))
    second = incoming("store", (2, True, 0), first)
    peer.sendto(con.encode(), second[1])
    expect(receive(), (frame(2, 0, con.mid), first[1]))
    reply(second, (2, True, 0))
    last = incoming("store", (3, False, 0), second)
    reply(last, (3, False, 0), 68, b"done")

    reply(incoming("number"), (1, True, 1))
    reply(incoming("missing"), None)
    reply(incoming("size"), (0, True, 2))
    for path, suffix in (("szx", b"\xd1\x0e\x0f"), ("duplicate", b"\xd1\x0e\x09\x01\x09"),
                         ("wide", b"\xd4\x0e\x00\x00\x00\x09")):
        msg, remote = incoming(path)
        peer.sendto(frame(2, 95, msg.mid, msg.token, suffix), remote)
    reply(incoming("early"), (0, False, 1), 68)
    reply(incoming("flag"), (0, False, 1))
    reply(incoming("tag"), request_tag=(b"invalid",))
    reply(incoming("partial"), block2=(0, True, 0))
    for path, block, code in (("continue", (1, False, 1), 95), ("more", (1, True, 1), 68),
                              ("last", (0, False, 1), 68), ("lastmissing", None, 68)):
        first = incoming(path)
        reply(first)
        reply(incoming(path, (1, False, 1), first), block, code)
    first = incoming("limit")
    reply(first)
    reply(incoming("limit", (1, False, 1), first), (1, False, 1), 141, b"too big")
    reply(incoming("plain", None), (0, False, 1), 68)
    first = incoming("timeout")
    reply(first)
    incoming("timeout", (1, False, 1), first)
    small = incoming("small", None)
    expect(small[0].payload, body[:16])
    reply(small, None, 68, b"small")
    empty = incoming("empty", None)
    expect(empty[0].payload, b"")
    reply(empty, None, 65)
    return {"blockwiseUploads": len(tags), "negotiatedSizes": [32, 16], "numbers": [0, 2, 3],
            "malformedResponses": 14, "error": "4.13", "plainRequests": 3,
            "checks": ["new tokens, stable Request-Tag, MID and endpoint", "duplicate separate CON",
                       "timeout, recovery, exact block and empty payload"]}


@contextmanager
def udp_peer(pool, stop, script=scripted_udp):
    with socket.socket(socket.AF_INET6, socket.SOCK_DGRAM) as peer, \
            socket.socket(socket.AF_INET6, socket.SOCK_DGRAM) as other:
        peer.bind(("::1", 0))
        other.bind(("::1", 0))
        peer.settimeout(0.25)
        task = pool.submit(script, peer, other, stop)
        try:
            yield peer.getsockname()[1], task
        finally:
            stop.set()
            task.result(timeout=10)


def check_legacy(path):
    from aiocoap import Message

    cases = [(1, 0, ("a", "b"), b""), (1, 0, ("1234567890123",), b""),
             (3, 0, ("sensors", "茶"), b"a\x00b"), (69, 2, (), b"25.5")]
    lines = path.read_text(encoding="utf-8").splitlines()
    expect(len(lines), len(cases))
    for index, line in enumerate(lines, 1):
        wire = bytes.fromhex(line)
        item = Message.decode(wire)
        expect((item.code, item.mtype, item.opt.uri_path, item.payload), cases[index - 1])
        expect((item.mid, item.token), (index, b""))
        # Incoming aiocoap messages cannot be encoded. Build an independent outbound fixture.
        code, kind, parts, payload = cases[index - 1]
        outbound = Message(code=code, payload=payload, uri_path=parts)
        outbound.mtype = kind
        outbound.mid = index
        expect(outbound.encode(), wire)
    return len(lines)


def exercise(work, package):
    results = {"jit": {}, "aot": {}}
    with ThreadPoolExecutor(max_workers=8) as pool, ExitStack() as stack:
        def prepare(case, source):
            def arguments(mode):
                data = results[mode]
                if source.name == "compat.xl":
                    path = case / f"{mode}.hex"
                    data["legacy"] = path
                    return [str(path)]
                if source.name == "resource.xl":
                    (case / "archive.bin").write_bytes(LARGE)
                    port, data["sensor"] = stack.enter_context(live_resource(pool))
                    return [str(port)]
                stop = threading.Event()
                if source.name == "upload.xl":
                    port, data["uploadPeer"] = stack.enter_context(udp_peer(pool, stop, upload_udp))
                    return [str(port)]
                if source.name == "blocks.xl":
                    port, data["blockPeer"] = stack.enter_context(udp_peer(pool, stop, block_udp))
                    return [str(port)]
                if source.name == "matching.xl":
                    port, data["matching"] = stack.enter_context(udp_peer(pool, stop))
                    return [str(port)]
                path = case / f"{mode}.port"
                stack.callback(stop.set)
                blocks = source.name == "blockserver.xl"
                upload = source.name == "receiver.xl"
                if blocks or upload:
                    (case / "body.bin").write_bytes(SMALL)
                key = "uploadClient" if upload else "blockClient" if blocks else "client"
                data[key] = pool.submit(asyncio.run, resource_client(path, stop, blocks, upload))
                return [str(path)]
            network = ("compat.xl", "resource.xl", "matching.xl", "server.xl", "blocks.xl", "blockserver.xl",
                       "upload.xl", "receiver.xl")
            return arguments if source.name in network else []

        tests = verify(package, None, work, prepare=prepare)
        for data in results.values():
            data["legacy"] = check_legacy(data["legacy"])
            for key in ("matching", "client", "blockPeer", "blockClient", "uploadPeer", "uploadClient"):
                data[key] = data[key].result(timeout=30)
    return tests, results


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
    work = Path(tempfile.mkdtemp(prefix=f"coap-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    reference(work, args.fetch)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_coap_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, scenarios = exercise(work, package)
    report = {
        "name": "coap", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": {"aiocoapVersion": "0.4.18", "wheelUrl": URL, "wheelSha256": DIGEST, "modes": scenarios},
        "builders": builders,
        "checks": ["check", "JIT", "AOT", "legacy helpers, binary codec, extended and repeated options",
                   "aiocoap IPv4 resource GET POST PUT DELETE and reverse-direction binary PUT",
                   "IPv6 loss and retransmission, source/MID/token matching and separate response ACK",
                   "Block2: 70013 bytes from aiocoap and 4097 bytes to aiocoap, scripted IPv6 edge cases",
                   "Block1: aiocoap PUT 70013 bytes, POST 32 bytes, scripted IPv6 negotiation, limits and recovery",
                   "4097 byte PUT from aiocoap to xlang with 128 byte negotiation and exact server-side comparison",
                   "reset, unsupported critical option, timeout and recovery, bad packets and size bounds"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"coap-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical source archive in another directory")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
