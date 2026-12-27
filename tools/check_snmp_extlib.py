"""Check SNMPv2c GET in both directions against PySNMP on loopback."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import json
from pathlib import Path
import platform
import secrets
import shutil
import socket
import socketserver
import sys
import tempfile
import threading
import time
import zipfile

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, download, sha, tree, verify


BINDING = ROOT / "lib/bindings/snmp"
WHEELS = {
    "pysnmp-7.1.22-py3-none-any.whl": (
        "25/da/9b6bc9517f6a69d03b70f43c4cfd1cca6289fdccabcf648204f2b0c6bc9b",
        "57e704a6ba2bbf571d16cd5dc08b89bb3fa0ebeb5f4f26b87fececad3b3de7a6"),
    "pyasn1-0.6.2-py3-none-any.whl": (
        "44/b5/a96872e5184f354da9c84ae119971a0a4c221fe9b27a4d94bd43f2596727",
        "1eb26d860996a18e9b6ed05e7aae0e9fc21619fcee6af91cca9bad4fbea224bf"),
}


def install_test_dependencies(work, fetch):
    packages = work / "python"
    packages.mkdir(exist_ok=True)
    for name, (path, digest) in WHEELS.items():
        cached = work.parent / "downloads" / name
        download(cached, f"https://files.pythonhosted.org/packages/{path}/{name}", digest, fetch)
        with zipfile.ZipFile(cached) as wheel:
            wheel.extractall(packages)
    sys.path.insert(0, str(packages))


def build(work):
    package = work / "extlibs/snmp"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


PREFIX = "1.3.6.1.4.1.32473."


def oid(index):
    return f"{PREFIX}{index}.0"


def decode(data, community, response=False):
    from pyasn1.codec.ber import decoder
    from pysnmp.proto.api import v2c as sn

    msg, rest = decoder.decode(data, asn1Spec=sn.Message())
    if rest or int(sn.apiMessage.get_version(msg)) != 1 or bytes(sn.apiMessage.get_community(msg)) != community:
        raise ValueError("Incorrect SNMPv2c message")
    pdu = sn.apiMessage.get_pdu(msg)
    expected = sn.ResponsePDU if response else sn.GetRequestPDU
    if pdu.tagSet != expected.tagSet or int(sn.apiPDU.get_error_status(pdu)) or int(sn.apiPDU.get_error_index(pdu)):
        raise ValueError("Unexpected SNMP PDU")
    return msg, int(sn.apiPDU.get_request_id(pdu)), sn.apiPDU.get_varbinds(pdu)


class Agent(socketserver.BaseRequestHandler):
    def handle(self):
        from pyasn1.codec.ber import encoder
        from pysnmp.proto.api import v2c as sn

        data, sock = self.request
        msg, request_id, items = decode(data, self.server.community)
        names = [str(k) for k, v in items]
        if not all(value.tagSet == sn.Null.tagSet for key, value in items):
            raise ValueError("GET requires NULL values")
        reply = sn.apiMessage.get_response(msg)
        pdu = sn.apiMessage.get_pdu(reply)
        if names == [oid(1)]:
            self.server.events.append("example")
            values = [sn.Integer32(42)]
        elif names == [oid(i) for i in range(1, 12)]:
            self.server.events.append("batch")
            values = [sn.Integer32(42), sn.Counter64((1 << 64) - 1), sn.OctetString(b"X" * 300 + b"\0\xff"),
                      sn.TimeTicks(123456), sn.Counter32(4294967295), sn.Gauge32(0), sn.IpAddress("127.0.0.1"),
                      sn.ObjectIdentifier(PREFIX[:-1]), sn.NoSuchObject(""), sn.NoSuchInstance(""),
                      sn.Integer32(-2147483648)]
            # The client must ignore both an incomplete packet and an unrelated response.
            sock.sendto(b"\x30\x82\xff", self.client_address)
            sn.apiPDU.set_request_id(pdu, request_id ^ 1)
            sn.apiPDU.set_varbinds(pdu, [(n, sn.Integer32(0)) for n in names])
            sock.sendto(encoder.encode(reply), self.client_address)
            sn.apiPDU.set_request_id(pdu, request_id)
        elif names == [oid(12)]:
            if self.server.dropped is None:
                self.server.dropped = (data, self.client_address)
                self.server.events.append("loss")
                return
            if (data, self.client_address) != self.server.dropped:
                raise ValueError("GET retry changed")
            self.server.dropped = None
            self.server.events.append("retry")
            values = [sn.Integer32(-129)]
        elif names == [oid(13)]:
            self.server.events.append("error")
            sn.apiPDU.set_error_status(pdu, 5)
            sn.apiPDU.set_error_index(pdu, 1)
            values = [sn.Null("")]
        elif names == [oid(14)]:
            self.server.events.append("timeout")
            return
        else:
            raise ValueError("Unexpected application metric")
        sn.apiPDU.set_varbinds(pdu, list(zip(names, values, strict=True)))
        sock.sendto(encoder.encode(reply), self.client_address)


@contextmanager
def agent(community):
    with socketserver.UDPServer(("127.0.0.1", 0), Agent) as server:
        server.events = []
        server.dropped = None
        server.community = community
        thread = threading.Thread(target=server.serve_forever, args=(0.05,), daemon=True)
        thread.start()
        try:
            yield server
        finally:
            server.shutdown()
            thread.join(5)


def read_metrics(file, community):
    from pyasn1.codec.ber import encoder
    from pysnmp.proto.api import v2c as sn

    deadline = time.monotonic() + 90
    while not file.exists() or not file.stat().st_size:
        if time.monotonic() >= deadline:
            raise TimeoutError("Local responder did not start")
        time.sleep(0.05)
    address = ("127.0.0.1", int(file.read_text("utf-8-sig")))
    packet, pdu = sn.Message(), sn.GetRequestPDU()
    sn.apiMessage.set_defaults(packet)
    sn.apiMessage.set_community(packet, community)
    sn.apiPDU.set_defaults(pdu)
    sn.apiPDU.set_request_id(pdu, 456)
    names = [oid(i) for i in (2, 3, 1, 9)]
    sn.apiPDU.set_varbinds(pdu, [(n, sn.Null("")) for n in names])
    sn.apiMessage.set_pdu(packet, pdu)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.settimeout(15)
        sock.connect(address)
        sock.send(encoder.encode(packet))
        _, request_id, pairs = decode(sock.recv(65535), community, True)
    actual = [n for n, value in pairs]
    if request_id != 456 or [str(n) for n in actual] != names:
        raise ValueError("Incorrect reply to Python request")
    values = [v for k, v in pairs]
    types = [sn.Counter64, sn.OctetString, sn.Integer32, sn.NoSuchObject]
    if any(t.tagSet != v.tagSet for t, v in zip(types, values, strict=True)):
        raise ValueError("Incorrect response types")
    if (int(values[0]), bytes(values[1]), int(values[2])) != ((1 << 64) - 1, b"\0\xff", -129):
        raise ValueError("Incorrect application metrics")
    return len(pairs)


def exercise(work, package, args):
    install_test_dependencies(work, args.fetch)
    import pysnmp
    import pyasn1
    if any(not Path(m.__file__).is_relative_to(work / "python") for m in (pysnmp, pyasn1)):
        raise RuntimeError("Unexpected SNMP test dependency")
    observations = {}
    community = secrets.token_bytes(16)

    def prepare(case, source):
        if source.name == "read.xl":
            return [str(srv.server_address[1]), str(key), oid(1)]
        if source.name == "metrics.xl":
            return [str(srv.server_address[1]), str(key)]
        if source.name == "respond.xl":
            def arguments(mode):
                path = case / (mode + ".port")
                observations[mode] = pool.submit(read_metrics, path, community)
                return [str(key), str(path)]
            return arguments
        return []

    with tempfile.TemporaryDirectory(dir=work) as folder, ThreadPoolExecutor(2) as pool, agent(community) as srv:
        key = Path(folder) / "community.bin"
        key.write_bytes(community)
        tests = verify(package, None, work, prepare=prepare)
    expected = ["example"] * 2 + ["batch", "loss", "retry", "error", "timeout"] * 2
    if srv.events != expected or [observations[m].result() for m in ("jit", "aot")] != [4, 4]:
        raise RuntimeError("Unexpected loopback request sequence")
    return tests, {"pysnmp": pysnmp.__version__, "pyasn1": pyasn1.__version__,
                   "sha256": {k: v[1] for k, v in WHEELS.items()},
                   "interface": "127.0.0.1", "events": srv.events, "readBack": 8}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the pinned SNMP fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"snmp-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_snmp_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "snmp", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "PySNMP loopback GetRequest and Response in both directions",
                   "11 application metrics, exception values, signed and unsigned limits and long BER lengths",
                   "malformed, unrelated and lost datagrams, retries, timeout, error status, tooBig"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"snmp-{PLATFORM}-repeat-", dir=base))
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
