"""Check the xlang Docker client using a private Engine guest and mTLS gateway."""
import argparse
from contextlib import contextmanager
import hashlib
import http.client
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import platform
import secrets
import shutil
import ssl
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import urllib.request

from check_ml_extlibs import EXPECTED, PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify
from core_linux_guest import SETUP, initrd, prepare_guest, start


BINDING = ROOT / "lib/bindings/docker"
VERSION = "28.5.2"
FILENAME = f"docker-{VERSION}.tgz"
URL = f"https://download.docker.com/linux/static/stable/x86_64/{FILENAME}"
DIGEST = "ea90cfd12e1eeb12aa1c971741adb8bd4ed88e2a574eaac13f5029a1dbc6300d"


def build(work):
    package = work / "extlibs/docker"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def executables(path, fetch):
    if not path.exists() and fetch:
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(URL, timeout=900) as response:
            payload = response.read(100 * 1024 * 1024)
        if hashlib.sha256(payload).hexdigest() != DIGEST:
            raise ValueError("Unexpected Docker distribution")
        with path.open("xb") as file:
            file.write(payload)
    if not path.is_file() or sha(path) != DIGEST:
        raise ValueError(f"Need {path} with SHA-256 {DIGEST} from {URL}")
    names = ("docker", "dockerd", "containerd", "containerd-shim-runc-v2", "runc", "docker-init", "docker-proxy")
    with tarfile.open(path) as archive:
        return {n: archive.extractfile(f"docker/{n}").read() for n in names}


BOOT = SETUP + """set -e
mkdir /runtime
mount -t tmpfs -o size=1G tmpfs /runtime
cp -a /bin /lib /lib64 /sbin /usr /etc /var /opt /runtime/
cp /docker* /containerd* /runc /leaf.key /leaf.pem /root.pem /run-docker /runtime/
mkdir -p /runtime/run /runtime/tmp /runtime/root
cp -a /dev /runtime/
mkdir -p /runtime/dev/shm
mount -o move /dev/shm /runtime/dev/shm
for d in proc sys; do
    mkdir -p /runtime/$d
    mount -o move /$d /runtime/$d
done
exec /bin/busybox switch_root /runtime /run-docker
"""

RUN = """#!/bin/sh
set -e
hostname xl-docker
echo "127.0.0.1 localhost xl-docker" > /etc/hosts
echo "nameserver 127.0.0.1" > /etc/resolv.conf
echo "root:x:0:0:root:/root:/bin/sh" > /etc/passwd
echo "root:x:0:" > /etc/group
mkdir -p /dev/pts /sys/fs/cgroup /var/lib/docker /run /app/bin /app/lib /tmp /root
mount -t devpts devpts /dev/pts
mount -t tmpfs cgroup /sys/fs/cgroup
for c in cpu cpuacct blkio devices freezer net_cls perf_event net_prio pids; do
    mkdir /sys/fs/cgroup/$c
    mount -t cgroup -o $c cgroup /sys/fs/cgroup/$c
done
mount -t tmpfs -o size=1G tmpfs /var/lib/docker
mount -t tmpfs tmpfs /run
export GOMAXPROCS=2 HOME=/root
ulimit -n 65536
cp /bin/busybox /app/bin/
cp -L /lib/ld-linux-x86-64.so.2 /lib/libc.so.6 /lib/libm.so.6 /usr/lib/libcrypt.so.1 /app/lib/
ln -s lib /app/lib64
ln -s busybox /app/bin/sh
tar -cf /test.tar -C /app .
mv /docker /dockerd /containerd /containerd-shim-runc-v2 /runc /docker-init /docker-proxy /usr/bin/
echo Docker-start
dockerd -G root --host unix:///run/docker.sock --host tcp://10.0.2.15:2376 --tlsverify --tlscert=/leaf.pem --tlskey=/leaf.key --tlscacert=/root.pem --storage-driver=vfs --exec-opt native.cgroupdriver=cgroupfs --bridge=none --iptables=false --ip6tables=false --ip-forward=false --ip-masq=false --userland-proxy=false --log-level=warn &
pid=$!
while kill -0 $pid && [ ! -S /run/docker.sock ]; do sleep 1; done
export DOCKER_HOST=unix:///run/docker.sock
docker image import /test.tar xl-busybox:local
echo Docker-ready
wait $pid
"""


def certificates(folder, openssl):
    with tempfile.TemporaryDirectory(prefix="tls-", dir=folder) as directory:
        home = Path(directory)

        def invoke(*args):
            subprocess.run([openssl, *args], cwd=home, check=True, stdout=subprocess.DEVNULL, timeout=30)

        for name in ("root", "leaf", "client"):
            invoke("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", name + ".key")
        invoke("req", "-new", "-x509", "-sha256", "-days", "2", "-key", "root.key",
               "-subj", "/CN=XL fixture root", "-out", "root.pem",
               "-addext", "basicConstraints=critical,CA:TRUE", "-addext", "keyUsage=critical,keyCertSign,cRLSign")
        invoke("req", "-new", "-sha256", "-key", "leaf.key", "-subj", "/CN=127.0.0.1", "-out", "leaf.csr")
        (home / "ext.conf").write_text("subjectAltName=IP:127.0.0.1\nbasicConstraints=critical,CA:FALSE\n"
                                        "keyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n", "ascii")
        invoke("x509", "-req", "-in", "leaf.csr", "-CA", "root.pem", "-CAkey", "root.key",
               "-CAcreateserial", "-days", "2", "-sha256", "-extfile", "ext.conf", "-out", "leaf.pem")
        invoke("req", "-new", "-sha256", "-key", "client.key", "-subj", "/CN=fixture", "-out", "client.csr")
        (home / "ext.conf").write_text("basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=clientAuth\n", "ascii")
        invoke("x509", "-req", "-in", "client.csr", "-CA", "root.pem", "-CAkey", "root.key",
               "-CAcreateserial", "-days", "2", "-sha256", "-extfile", "ext.conf", "-out", "client.pem")
        invoke("x509", "-in", "root.pem", "-outform", "DER", "-out", folder / "root.der")
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        context.load_verify_locations(cafile=home / "root.pem")
        context.load_cert_chain(home / "client.pem", home / "client.key")
        frontend = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        frontend.load_cert_chain(home / "leaf.pem", home / "leaf.key")
        return context, frontend, {n: (home / n).read_bytes() for n in ("root.pem", "leaf.pem", "leaf.key")}


def daemon(port, context, verb, path, body=b""):
    remote = http.client.HTTPSConnection("127.0.0.1", port, timeout=90, context=context)
    try:
        headers = {"Content-Type": "application/json"} if body else {}
        remote.request(verb, path, body, headers)
        reply = remote.getresponse()
        return reply.status, reply.getheader("Content-Type"), reply.read()
    finally:
        remote.close()


# The current standard library can verify the server but cannot send a TLS client certificate.
# Only this authenticated loopback fixture has access to the disposable guest's client identity.
class Gateway(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def follow_timer(self):
        # The guest keeps running. Relay its first frame and wait for the visitor to disconnect.
        remote = http.client.HTTPSConnection("127.0.0.1", self.server.port, timeout=60, context=self.server.context)
        try:
            remote.request("GET", self.path)
            with remote.getresponse() as reply:
                self.server.seen.append(("GET", self.path, reply.status))
                expected = frame(1, b"ready\n")
                if reply.status != 200 or reply.read(len(expected)) != expected:
                    self.send_error(502)
                    return
                self.send_response(200)
                self.send_header("Content-Type", reply.getheader("Content-Type"))
                self.send_header("Transfer-Encoding", "chunked")
                self.end_headers()
                for block in (expected[:5], expected[5:]):
                    self.wfile.write(f"{len(block):x}\r\n".encode() + block + b"\r\n")
                self.connection.settimeout(25)
                try:
                    if not self.connection.recv(1):
                        self.server.closed.append(self.path)
                except (ConnectionError, ssl.SSLEOFError):
                    self.server.closed.append(self.path)
                except TimeoutError:
                    self.close_connection = True
        finally:
            remote.close()

    def forward(self):
        if not secrets.compare_digest(self.headers.get("Authorization", ""), "Bearer " + self.server.token):
            self.send_error(401)
            return
        size = int(self.headers["Content-Length"])
        if not 0 <= size <= 1048576 or not self.path.startswith(("/v1.48/", "/_ping", "/version")):
            self.send_error(400)
            return
        body = self.rfile.read(size)
        if self.command == "GET" and self.path.endswith("/logs?stdout=1&stderr=1&tail=1&follow=1"):
            return self.follow_timer()
        status, mime, data = daemon(self.server.port, self.server.context, self.command, self.path, body)
        self.server.seen.append((self.command, self.path, status))
        self.send_response(status)
        if mime:
            self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    do_GET = do_POST = do_DELETE = forward


@contextmanager
def serve(handler, frontend=None):
    with HTTPServer(("127.0.0.1", 0), handler) as peer:
        peer.seen = []
        peer.streams = []
        peer.closed = []
        if frontend is not None:
            peer.socket = frontend.wrap_socket(peer.socket, server_side=True)
        worker = threading.Thread(target=peer.serve_forever, args=(0.05,))
        worker.start()
        try:
            yield peer
        finally:
            peer.shutdown()
            worker.join()


@contextmanager
def server(folder, qemu, boot, openssl, tools):
    context, frontend, certs = certificates(folder, openssl)
    token = secrets.token_hex(32)
    key = folder / "fixture.key"
    try:
        initrd(folder, {"test-init": BOOT.encode(), "run-docker": RUN.encode(), **tools, **certs}, boot)
        with start(folder, qemu, boot, 2376) as (proc, port):
            deadline = time.monotonic() + 420
            log = folder / "serial.log"
            while not log.exists() or "Docker-ready" not in log.read_text("utf-8", errors="replace"):
                if proc.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError(f"Guest failed. See {log}")
                time.sleep(0.5)
            status, _, data = daemon(port, context, "GET", "/version")
            if status != 200 or json.loads(data)["Version"] != VERSION:
                raise ValueError("Wrong Docker Engine version")
            with serve(Gateway, frontend) as gateway:
                gateway.token = token
                gateway.context = context
                gateway.port = port
                key.write_text(token, encoding="ascii")
                yield gateway, key
    finally:
        key.unlink(missing_ok=True)
        (folder / "guest.img").unlink(missing_ok=True)


FAULTS = ["badjson", "partial", "wrongid", "nostate", "denied", "redirect", "mime", "failure", "lost", "_ping"]
STREAMS = ["frames", "short", "body", "missing", "limit", "reserved", "unknown", "wrongtype", "redirect",
           "forbidden", "callback", "terminal", "empty"]


def frame(channel, payload):
    return bytes([channel, 0, 0, 0]) + len(payload).to_bytes(4, "big") + payload


def stream_blocks(name):
    text = "北站".encode()
    first = frame(1, text[:2])
    if name == "frames":
        return [first[:1], first[1:5], first[5:9],
                first[9:] + frame(2, b"\0\xff") + frame(1, b"") + frame(1, text[2:])]
    bad = {"short": first[:7], "body": first[:-1], "missing": first[:8],
           "limit": frame(2, b"12345")[:8], "reserved": b"\1\1" + first[2:], "unknown": frame(3, b"x"),
           "terminal": frame(1, b"A")}
    return [] if name == "empty" else [bad.get(name, first)]


class BadResponse(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def stream(self, name):
        tail = {"frames": 7, "empty": 0}.get(name, 1000)
        suffix = "" if name == "terminal" else "&follow=1"
        if name not in STREAMS or self.path != f"/v1.48/containers/{name}/logs?stdout=1&stderr=1&tail={tail}{suffix}":
            self.send_error(400)
            return
        self.server.streams.append(name)
        self.send_response({"forbidden": 403, "redirect": 307}.get(name, 200))
        if name == "redirect":
            self.send_header("Location", "/_ping")
        mime = "application/vnd.docker." + ("raw-stream" if name == "terminal" else "multiplexed-stream")
        self.send_header("Content-Type", "application/json" if name == "wrongtype" else mime)
        self.send_header("Transfer-Encoding", "chunked")
        self.end_headers()
        try:
            for block in stream_blocks(name):
                self.wfile.write(f"{len(block):x}\r\n".encode() + block + b"\r\n")
            self.wfile.write(b"0\r\n\r\n")
        except ConnectionError:
            self.close_connection = True

    def do_GET(self):
        name = "_ping" if self.path == "/_ping" else self.path.split("/")[3]
        if "/logs?" in self.path:
            return self.stream(name)
        self.server.seen.append(name)
        record = {"Id": "1" * 64, "State": {"Status": "running"}}
        if name == "wrongid":
            record["Id"] = "???"
        if name == "nostate":
            del record["State"]
        if name == "failure":
            record = {"StatusCode": 0, "Error": {"Message": "failed"}}
        data = {"_ping": b"OK", "badjson": b"{"}.get(name, json.dumps(record).encode())
        self.send_response({"denied": 403, "redirect": 307}.get(name, 200))
        if name == "redirect":
            self.send_header("Location", "/_ping")
        self.send_header("Content-Type", "text/plain" if name == "mime" else "application/json")
        self.send_header("Content-Length", str(len(data) + (name == "partial")))
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        data = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path == "/v1.48/containers/create?name=lost":
            if json.loads(data) == {"Image": "xl-test", "Cmd": ["one", "two"], "Tty": False,
                                    "HostConfig": {"NetworkMode": "none"}}:
                self.server.seen.append("lost")
            self.close_connection = True
            return
        self.do_GET()


def exercise(work, package, args):
    qemu, guest = prepare_guest(work, args.vm.resolve(), args.seven.resolve())
    tools = executables(work.parent / "downloads" / FILENAME, args.fetch)
    modes = []
    EXPECTED["docker"]["examples/stream.xl"] = "stdout 5 stderr 8\n"

    def prepare(case, source):
        if source.name in ("responses.xl", "streaming.xl"):
            return [str(peer.server_address[1])]
        if source.name in ("ping.xl", "service.xl", "stream.xl"):
            argv = [str(gateway.server_address[1]), str(key), str(work / "root.der")]
            if source.name == "ping.xl":
                return argv
            if source.name == "stream.xl":
                return argv + ["xl-log-example"]

            def arguments(mode):
                modes.append(mode)
                return argv + [mode]
            return arguments
        return []

    def get(path):
        status, _, data = daemon(gateway.port, gateway.context, "GET", "/v1.48/containers/" + path)
        if status != 200:
            raise ValueError(f"Engine readback status {status}")
        return data

    with server(work, qemu, work, args.openssl.resolve(), tools) as (gateway, key), serve(BadResponse) as peer:
        def example(verb, path, expected, body=b""):
            status, _, data = daemon(gateway.port, gateway.context, verb, "/v1.48/containers/" + path, body)
            if status != expected:
                raise ValueError(f"Unexpected log fixture status {status}")
            return data

        spec = {"Image": "xl-busybox:local", "HostConfig": {"NetworkMode": "none"},
                "Cmd": ["/bin/sh", "-c", "echo info; echo warning >&2"]}
        example("POST", "create?name=xl-log-example", 201, json.dumps(spec).encode())
        example("POST", "xl-log-example/start", 204)
        if json.loads(example("POST", "xl-log-example/wait", 200))["StatusCode"] != 0:
            raise ValueError("Log fixture did not exit successfully")
        tests = verify(package, None, work, prepare=prepare)
        example("DELETE", "xl-log-example", 204)
        remaining = json.loads(get("json?all=1"))
        if len(remaining) != 2 or any(c["State"] != "exited" for c in remaining):
            raise ValueError("Expected only the two exited report jobs after removing timers and terminals")
        for mode in modes:
            name = f"xl-{mode}-report"
            info = json.loads(get(name + "/json"))
            if (info["State"]["ExitCode"] != 7 or info["HostConfig"]["NetworkMode"] != "none"
                    or info["Config"]["Image"] != "xl-busybox:local"):
                raise ValueError("Unexpected container configuration or exit code")
            for kind, channel, payload in (("stdout", 1, "传感器 23\n".encode()), ("stderr", 2, b"warning\n")):
                expected = bytes([channel, 0, 0, 0]) + len(payload).to_bytes(4, "big") + payload
                if get(name + f"/logs?{kind}=1") != expected:
                    raise ValueError(f"Unexpected {kind} frame")
    codes = [s for _, _, s in gateway.seen]
    if modes != ["jit", "aot"] or peer.seen != FAULTS * 2:
        raise RuntimeError("Missing requests or automatic retry")
    if peer.streams != STREAMS * 2 or len(set(gateway.closed)) != 2:
        raise RuntimeError("Unexpected stream requests or missing early disconnects")
    if codes.count(201) != 6 or codes.count(409) != 2 or codes.count(404) != 2 or codes.count(304) != 4:
        raise ValueError(f"Incomplete container lifecycle, HTTP status counts {[(s, codes.count(s)) for s in sorted(set(codes))]}")
    return tests, {"version": VERSION, "url": URL, "sha256": DIGEST, "guest": guest,
                   "api": "1.48", "engineSha256": hashlib.sha256(tools["dockerd"]).hexdigest(),
                   "created": codes.count(201), "checkedReports": len(remaining),
                   "scriptedStreamsPerMode": STREAMS, "activeContainerDisconnects": len(gateway.closed),
                   "gatewayRequests": len(codes), "scriptedRequestsPerMode": FAULTS}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    parser.add_argument("--vm", type=Path, default=Path("D:/linux"))
    parser.add_argument("--seven", type=Path, default=Path("C:/Program Files/7-Zip/7z.exe"))
    parser.add_argument("--openssl", type=Path, default=Path("C:/Program Files/Git/usr/bin/openssl.exe"))
    args = parser.parse_args()
    if not args.openssl.is_file():
        parser.error("Provide --openssl for temporary fixture certificates")
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the pinned Docker fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"docker-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_docker_extlib.py", "core_linux_guest.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "docker", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "Engine API 1.48 via HTTPS loopback gateway and mTLS to RAM-only dockerd",
                   "local image, create, inspect, start, wait, list, stop, logs and remove",
                   "direct Python readback of exited jobs, stdout and stderr, TTY and multiplexed logs",
                   "stream live timer logs over TLS, stop on first frame and verify the same container is still running",
                   "chunked binary frame boundaries, channel order, truncated frames, limits and callback errors",
                   "already started/stopped, name conflict, missing container, malformed replies and lost ACK"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"docker-{PLATFORM}-repeat-", dir=base))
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
