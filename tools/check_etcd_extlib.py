"""Exercise an unpacked etcd client against a local single-member cluster and etcdctl."""
import argparse
import base64
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import platform
import shutil
import socket
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import urllib.request
import zipfile

from check_ml_extlibs import (PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/etcd"
VERSION = "v3.6.7"
ARCHIVE = "etcd-" + VERSION + ("-windows-amd64.zip" if WINDOWS else "-linux-amd64.tar.gz")
URL = f"https://storage.googleapis.com/etcd/{VERSION}/{ARCHIVE}"
DIGEST = ("ff5afa4051477d415132648e0e0a2a97dae485f37eeefb365edd3c1d269e9343" if WINDOWS else
          "cf8af880c5a01ee5363cefa14a3e0cb7e5308dcf4ed17a6973099c9a7aee5a9a")


def build(work):
    package = work / "extlibs/etcd"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def free_ports():
    with socket.socket() as client, socket.socket() as peer:
        for sock in (client, peer):
            sock.bind(("127.0.0.1", 0))
        return client.getsockname()[1], peer.getsockname()[1]


@contextmanager
def server(work, exe):
    port, peer_port = free_ports()
    client = f"http://127.0.0.1:{port}"
    peer = f"http://127.0.0.1:{peer_port}"
    args = [exe, "--name=fixture", f"--data-dir={work/'data'}", "--log-level=info",
            "--listen-client-urls=" + client, "--advertise-client-urls=" + client,
            "--listen-peer-urls=" + peer, "--initial-advertise-peer-urls=" + peer,
            "--initial-cluster=fixture=" + peer, "--initial-cluster-state=new"]
    env = {key: val for key, val in os.environ.items() if not key.upper().startswith(("ETCD_", "ETCDCTL_"))}
    env.update(GOMAXPROCS="2", NO_PROXY="127.0.0.1,localhost")
    with (work / "etcd.log").open("wb") as log:
        with subprocess.Popen(args, cwd=work, env=env, stdout=log, stderr=log) as proc:
            try:
                deadline = time.monotonic() + 480
                opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
                while True:
                    if proc.poll() is not None:
                        raise RuntimeError(f"etcd exited during startup, see {log.name}")
                    try:
                        with opener.open(client + "/health", timeout=10) as response:
                            if json.load(response)["health"] == "true":
                                break
                    except OSError:
                        pass
                    if time.monotonic() >= deadline:
                        raise TimeoutError(f"etcd health check timed out, see {log.name}")
                    time.sleep(0.5)
                yield port
                if proc.poll() is not None:
                    raise RuntimeError("etcd stopped unexpectedly")
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=8)
                    except subprocess.TimeoutExpired:
                        proc.kill()


def ctl(exe, port, *args, value=None):
    env = {key: val for key, val in os.environ.items() if not key.upper().startswith("ETCDCTL_")}
    env.update(GOMAXPROCS="2", NO_PROXY="127.0.0.1,localhost")
    command = [exe, f"--endpoints=http://127.0.0.1:{port}", "--dial-timeout=60s", "--command-timeout=120s",
               "--write-out=json", *args]
    # Only the independent readback can be repeated. A second seed write would alter its version.
    attempts = 2 if args[0] == "get" else 1
    for attempt in range(attempts):
        output = subprocess.run(command, input=value, env=env, timeout=180, capture_output=True, cwd=exe.parent)
        if output.returncode == 0:
            return json.loads(output.stdout)
        error = output.stderr.decode("utf-8", "replace")
        if attempt + 1 == attempts or "DeadlineExceeded" not in error:
            raise RuntimeError(error)
        print("etcdctl readback timed out, repeating the read", flush=True)


FAULTS = ["unavailable", "missing", "badjson", "content", "revision", "base64", "other",
          "count", "truncated", "invalid", "version", "duplicate", "no-retry", "absent"]


class BadResponse(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        data = self.rfile.read(int(self.headers["Content-Length"]))
        encoded = json.loads(data)["key"]
        key = base64.b64decode(encoded, validate=True).decode("ascii")
        if self.path == "/v3/kv/put" and key == "no-retry":
            self.server.seen.append(key)
            self.close_connection = True
            return
        if self.path != "/v3/kv/range" or key not in FAULTS:
            self.send_error(400)
            return
        self.server.seen.append(key)
        row = {"key": encoded, "value": "YQ==", "create_revision": "1", "mod_revision": "2", "version": "2"}
        reply = {"header": {"revision": "2"}, "count": "1", "kvs": [row]}
        if key == "missing":
            reply = {}
        elif key == "revision":
            row["mod_revision"] = "3"
        elif key == "base64":
            row["value"] = "!bad"
        elif key == "other":
            row["key"] = "eA=="
        elif key == "count":
            reply["count"] = "2"
        elif key == "invalid":
            reply["kvs"] = {"value": 12}
        elif key == "version":
            row["version"] = True
        elif key == "absent":
            reply = {"header": {"revision": "2"}}
        raw = json.dumps(reply).encode("ascii")
        if key == "badjson":
            raw = b"{"
        if key == "duplicate":
            raw = b'{"header":{"revision":"1","revision":"2"}}'
        self.send_response(503 if key == "unavailable" else 200)
        self.send_header("Content-Type", "text/plain" if key == "content" else "application/json")
        self.send_header("Content-Length", str(len(raw) + (key == "truncated")))
        self.end_headers()
        self.wfile.write(raw)


@contextmanager
def faults():
    with HTTPServer(("127.0.0.1", 0), BadResponse) as peer:
        peer.seen = []
        worker = threading.Thread(target=peer.serve_forever, args=(0.05,))
        worker.start()
        try:
            yield peer
        finally:
            peer.shutdown()
            worker.join()


def exercise(work, package, fetch):
    path = work.parent / "downloads" / ARCHIVE
    download(path, URL, DIGEST, fetch)
    folder = work / "server"
    if WINDOWS:
        with zipfile.ZipFile(path) as z:
            z.extractall(folder)
    else:
        with tarfile.open(path) as tar:
            tar.extractall(folder, filter="data")
    exe = next(folder.glob("*/etcd.exe" if WINDOWS else "*/etcd"))
    cli = exe.with_name("etcdctl.exe" if WINDOWS else "etcdctl")
    expected = {}

    def prepare(case, source):
        if source.name == "responses.xl":
            return [str(peer.server_address[1])]
        if source.name == "register.xl":
            return [str(port), "/example"]
        if source.name == "store.xl":
            def arguments(mode):
                key = f"/seed/{mode}"
                result = ctl(cli, port, "put", key, value=b"\x00\x01\xfffrom-cli")
                expected[key] = result["header"]["revision"]
                return [str(port), key]
            return arguments
        return []

    with server(work, exe) as port, faults() as peer:
        tests = verify(package, None, work, prepare=prepare)
        result = ctl(cli, port, "get", "", "--from-key")
    if peer.seen != FAULTS * 2:
        raise ValueError(f"Unexpected REST request sequence: {peer.seen}")
    if len(expected) != 2 or result["count"] != 2 or len(result["kvs"]) != 2:
        raise ValueError("Expected only the two independently seeded keys")
    revisions = {}
    for row in result["kvs"]:
        key = base64.b64decode(row["key"], validate=True).decode("ascii")
        value = base64.b64decode(row["value"], validate=True)
        if value != b"\xfffrom-xl\x00" or row["version"] != 2 or key in revisions:
            raise ValueError(f"Wrong stored value or version at {key}")
        if row["create_revision"] != expected[key] or row["mod_revision"] <= expected[key]:
            raise ValueError(f"Unexpected revision at {key}")
        revisions[key] = {"created": expected[key], "updated": row["mod_revision"]}
    return tests, {"version": VERSION, "archiveUrl": URL, "sha256": DIGEST, "etcdSha256": sha(exe),
                   "etcdctlSha256": sha(cli), "revisions": revisions, "scriptedRequestsPerMode": FAULTS}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"etcd-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_etcd_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args.fetch)
    report = {
        "name": "etcd", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "isolated etcd and etcdctl cross-check via JSON gateway and gRPC",
                   "binary keys, empty values, past revisions and prefix pagination under concurrent change",
                   "conditional create and update, rejected stale write, lease grant, revoke and rejected reuse",
                   "malformed HTTP responses, wrong keys, invalid metadata, lost write reply without retry"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"etcd-{PLATFORM}-repeat-", dir=base))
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
