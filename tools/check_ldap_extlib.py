"""Check LDAPv3 over TLS with an independent UnboundID in-memory directory and broken peers."""
import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import platform
import secrets
import shutil
import socketserver
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
import zipfile

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify


BINDING = ROOT / "lib/bindings/ldap"
FIXTURE = "fixtures/ldap/DirectoryFixture.java"
JAVA = ("https://github.com/adoptium/temurin21-binaries/releases/download/jdk-21.0.11%2B10/"
        "OpenJDK21U-jre_x64_windows_hotspot_21.0.11_10.zip")
MAVEN = "https://repo.maven.apache.org/maven2/"
SDK = MAVEN + "com/unboundid/unboundid-ldapsdk/7.0.7/unboundid-ldapsdk-7.0.7.jar"
ECJ = MAVEN + "org/eclipse/jdt/ecj/3.40.0/ecj-3.40.0.jar"
ARTIFACTS = {
    JAVA: "be26677aaa20b39a62edcaab4c8857a8b76673b0f45abc0b6143b142b62717e4",
    SDK: "b74d715785e2264549637b1a4edd20160e9ff8e4a96fc2811d58bfe98bb94997",
    ECJ: "05cc22a24e7982970f63a405fc6c820bc80b806f27f3c5a6236fc475f8f7152b",
}


def build(work):
    package = work / "extlibs/ldap"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def download(work, url, fetch):
    path = work.parent / "downloads" / url.split("/")[-1]
    if not path.exists() and fetch:
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=600) as response:
            payload = response.read(90 * 1024 * 1024)
        if hashlib.sha256(payload).hexdigest() != ARTIFACTS[url]:
            raise ValueError(f"Unexpected artifact from {url}")
        with path.open("xb") as file:
            file.write(payload)
    if not path.is_file() or sha(path) != ARTIFACTS[url]:
        raise ValueError(f"Need {path} from {url}")
    return path


def compile_fixture(work, fetch):
    with zipfile.ZipFile(download(work, JAVA, fetch)) as archive:
        archive.extractall(work)
    java = work / "jdk-21.0.11+10-jre/bin/java.exe"
    sdk = download(work, SDK, fetch)
    compiler = download(work, ECJ, fetch)
    command = [java, "-jar", compiler, "-17", "-proc:none", "-encoding", "UTF-8", "-d", work,
               "-cp", sdk, ROOT / "tools" / FIXTURE]
    subprocess.run(command, cwd=work, check=True, timeout=150)
    return java, sdk


def identity(home, openssl):
    def invoke(*args):
        subprocess.run([openssl, *args], cwd=home, check=True, stdout=subprocess.DEVNULL, timeout=30)

    for name in ("root","leaf"):
        invoke("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", name + ".key")
    invoke("req", "-new", "-x509", "-sha256", "-days", "2", "-key", "root.key",
           "-subj", "/CN=XL fixture root", "-out", "root.pem",
           "-addext", "basicConstraints=critical,CA:TRUE", "-addext", "keyUsage=critical,keyCertSign,cRLSign")
    invoke("req", "-new", "-sha256", "-key", "leaf.key", "-subj", "/CN=127.0.0.1", "-out", "leaf.csr")
    (home / "ext.conf").write_text("subjectAltName=IP:127.0.0.1\nbasicConstraints=critical,CA:FALSE\n"
                                    "keyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n", "ascii")
    invoke("x509", "-req", "-in", "leaf.csr", "-CA", "root.pem", "-CAkey", "root.key",
           "-CAcreateserial", "-days", "2", "-sha256", "-extfile", "ext.conf", "-out", "leaf.pem")
    invoke("x509", "-in", "root.pem", "-outform", "DER", "-out", "root.der")
    (home / "store.key").write_text(secrets.token_hex(20), "ascii")
    invoke("pkcs12", "-export", "-in", "leaf.pem", "-inkey", "leaf.key", "-certfile", "root.pem",
           "-out", "store.p12", "-passout", "file:store.key")


@contextmanager
def directory(work, java, sdk, openssl):
    with tempfile.TemporaryDirectory(prefix="directory-", dir=work) as folder:
        home = Path(folder)
        identity(home, openssl)
        key = home / "fixture.key"
        key.write_text(secrets.token_hex(24), "ascii")
        args = [java, "-Xmx128m", "-Dfile.encoding=UTF-8", "-cp", os.pathsep.join(map(str, (sdk, work))),
                "DirectoryFixture"]
        with (home / "server.log").open("wb") as log:
            with subprocess.Popen(args, stdin=subprocess.PIPE, stdout=log, stderr=log,
                                  cwd=home, creationflags=subprocess.CREATE_NO_WINDOW) as proc:
                try:
                    deadline = time.monotonic() + 90
                    while True:
                        lines = (home / "server.log").read_text("utf-8", errors="replace").splitlines()
                        ready = [line for line in lines if line.startswith("READY ")]
                        if ready:
                            break
                        if proc.poll() is not None or time.monotonic() >= deadline:
                            raise RuntimeError("LDAPS fixture failed to start")
                        time.sleep(0.1)
                    yield int(ready[0].split()[1]), key, home / "root.der"
                    proc.communicate(b"v", timeout=40)
                    if proc.returncode or "VERIFIED" not in (home / "server.log").read_text("utf-8").splitlines():
                        raise ValueError("Backing directory verification failed")
                finally:
                    if proc.poll() is None:
                        proc.terminate()
                        try:
                            proc.wait(timeout=15)
                        except subprocess.TimeoutExpired:
                            proc.kill()


FAULTS = ["length", "oversize", "id", "short", "type", "partial", "referral", "lost", "ok"]


def message(channel):
    def read(size):
        result = bytearray()
        while len(result) < size:
            data = channel.recv(size - len(result))
            if not data:
                raise EOFError("Missing LDAP message")
            result.extend(data)
        return bytes(result)

    tag, size = read(2)
    if tag != 48 or size >= 128:
        raise ValueError("Expected short fixture message")
    return read(size)


class BadResponse(socketserver.BaseRequestHandler):
    def handle(self):
        self.request.settimeout(15)
        with self.server.context.wrap_socket(self.request, server_side=True) as channel:
            bind = message(channel)
            if not bind.startswith(bytes.fromhex("02010160")):
                return
            ack = bytes.fromhex("300c02010161070a010004000400")
            channel.sendall(ack[:1])
            channel.sendall(ack[1:5])
            channel.sendall(ack[5:])
            req = message(channel)
            name = next((x for x in FAULTS if f"cn={x},dc=test".encode() in req), None)
            if not name or not req.startswith(bytes.fromhex("02010266" if name == "lost" else "02010263")):
                return
            self.server.seen.append(name)
            data = {
                "length": "3080", "oversize": "3083400001", "id": "300c02010365070a010004000400",
                "short": "30050201026500", "type": "300c02010261070a010004000400",
                "partial": "300c020102", "referral": "30050201027300", "lost": "",
                "ok": "300c02010265070a012004000400",
            }
            if data[name]:
                channel.sendall(bytes.fromhex(data[name]))
            if name == "ok" and message(channel) == bytes.fromhex("0201034200"):
                self.server.unbinds += 1
            if name in ("partial", "lost"):
                try:
                    channel.unwrap().close()
                except OSError:
                    pass


@contextmanager
def faults(work, openssl):
    with tempfile.TemporaryDirectory(prefix="replies-", dir=work) as folder:
        home = Path(folder)
        identity(home, openssl)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(home / "leaf.pem", home / "leaf.key")
        with socketserver.TCPServer(("127.0.0.1", 0), BadResponse) as peer:
            peer.context = context
            peer.seen = []
            peer.unbinds = 0
            worker = threading.Thread(target=peer.serve_forever, args=(0.05,))
            worker.start()
            try:
                yield peer, home / "root.der"
            finally:
                peer.shutdown()
                worker.join()


def exercise(work, package, args):
    java, sdk = compile_fixture(work, args.fetch)
    openssl = args.openssl.resolve()
    modes = []

    def prepare(case, source):
        if source.name == "responses.xl":
            return [str(peer.server_address[1]), str(ca)]
        if source.name == "errors.xl":
            return [str(root)]
        if source.name in ("name.xl", "service.xl"):
            argv = [str(port), str(key), str(root), "cn=writer,dc=xl,dc=test"]
            if source.name == "name.xl":
                return argv + ["uid=sample,ou=people,dc=xl,dc=test"]

            def arguments(mode):
                modes.append(mode)
                return argv + [mode]
            return arguments
        return []

    with directory(work, java, sdk, openssl) as (port, key, root), faults(work, openssl) as (peer, ca):
        tests = verify(package, None, work, prepare=prepare)
    if modes != ["jit", "aot"] or peer.seen != FAULTS * 2 or peer.unbinds != 2:
        raise RuntimeError("Missing LDAP commands, automatic retry or missing Unbind")
    return tests, {"version": "7.0.7", "provider": "UnboundID LDAP SDK", "sha256": ARTIFACTS,
                   "checkedEntries": len(modes), "scriptedRequestsPerMode": FAULTS,
                   "unbinds": peer.unbinds}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    parser.add_argument("--openssl", type=Path, default=Path("C:/Program Files/Git/usr/bin/openssl.exe"))
    args = parser.parse_args()
    if not args.openssl.is_file():
        parser.error("Provide --openssl for temporary fixture certificates")
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the pinned LDAPS fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"ldap-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_ldap_extlib.py", FIXTURE, "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "ldap", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "UnboundID LDAPS fixture, temporary CA and isolated directory",
                   "simple bind, explicit DN and equality searches, add, replace, delete, unbind",
                   "BER long and split frames, multi-valued, binary and UTF-8 data, directory readback",
                   "size limit, duplicate entry, malformed replies, message ID mismatch, lost write response"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"ldap-{PLATFORM}-repeat-", dir=base))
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
