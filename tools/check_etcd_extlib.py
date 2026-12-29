"""Exercise an unpacked etcd client against a local single-member cluster and etcdctl."""
import argparse
import base64
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, HTTPServer
import hashlib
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

from check_ml_extlibs import (EXPECTED, PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/etcd"
VERSION = "v3.6.7"
WINDOWS_SHA = "ff5afa4051477d415132648e0e0a2a97dae485f37eeefb365edd3c1d269e9343"
LINUX_SHA = "cf8af880c5a01ee5363cefa14a3e0cb7e5308dcf4ed17a6973099c9a7aee5a9a"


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


TXN = ["lost", "short", "extra", "header", "conflict", "type", "mixed", "delete-count", "ok"]
PAGES = ["empty", "before", "upper", "reverse", "duplicate", "first",
         "old-header", "future-value", "count", "replay", "last"]
FAULTS = ["unavailable", "missing", "badjson", "content", "revision", "base64", "other",
          "count", "truncated", "invalid", "version", "duplicate", "no-retry", *("txn-" + k for k in TXN), "absent",
          *("scan-" + page for page in PAGES)]


class BadResponse(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def transaction(self, obj):
        key = base64.b64decode(obj["compare"][0]["key"], validate=True).decode("ascii")
        expected = {"compare": [{"key": base64.b64encode(key.encode()).decode(), "target": "MOD",
                                 "result": "EQUAL", "mod_revision": "9007199254740993"}],
                    "success": [{"request_put": {"key": "YQ==", "value": ""}},
                                {"request_delete_range": {"key": "Yg=="}}]}
        if obj != expected or key not in TXN:
            self.send_error(400)
            return
        self.server.seen.append("txn-" + key)
        if key == "lost":
            self.close_connection = True
            return
        header = {"revision": "9007199254740994"}
        put = {"response_put": {"header": header}}
        remove = {"response_delete_range": {"header": header, "deleted": "1"}}
        rows = [put, remove]
        if key == "short":
            rows.pop()
        if key == "extra":
            rows.append(put)
        if key == "header":
            put["response_put"]["header"] = {"revision": "9007199254740993"}
        if key == "type":
            rows.reverse()
        if key == "mixed":
            put.update(remove)
        if key == "delete-count":
            remove["response_delete_range"]["deleted"] = "2"
        raw = json.dumps({"header": header, "succeeded": key != "conflict", "responses": rows}).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def scan(self, obj):
        # Each error must leave the same cursor position for the next caller attempt.
        step = len(self.server.seen) % len(FAULTS) - (len(FAULTS) - len(PAGES))
        if not 0 <= step < len(PAGES):
            self.send_error(400)
            return
        scenario = PAGES[step]
        revision = 9007199254740993
        first = step < 6
        expected = {"key": "cA==" if first else "cGEA", "range_end": "cQ==", "limit": "2",
                    "sort_order": "ASCEND", "sort_target": "KEY"}
        if not first:
            expected["revision"] = str(revision)
        if obj != expected:
            self.send_error(400)
            return
        self.server.seen.append("scan-" + scenario)
        keys = {"empty": [], "before": [b"o"], "upper": [b"q"], "reverse": [b"pb", b"pa"],
                "duplicate": [b"p", b"p"], "replay": [b"pa"]}.get(scenario)
        if keys is None:
            keys = [b"p", b"pa"] if first else [b"pa\0"]
        header = revision if first else revision + 7
        if scenario == "old-header":
            header = revision - 1
        modified = revision + 1 if scenario == "future-value" else 2
        rows = [{"key": base64.b64encode(key).decode(), "create_revision": "1", "mod_revision": str(modified),
                 "version": "2"} for key in keys]
        total = 3 if first else 2 if scenario == "count" else 1
        raw = json.dumps({"header": {"revision": str(header)}, "count": str(total), "more": total > len(rows),
                          "kvs": rows}).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def do_POST(self):
        data = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path == "/v3/kv/txn":
            return self.transaction(json.loads(data))
        obj = json.loads(data)
        if self.path == "/v3/kv/range" and "range_end" in obj:
            return self.scan(obj)
        encoded = obj["key"]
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


@contextmanager
def guest_server(work, qemu, path, expected, fixture):
    from core_linux_guest import SETUP, initrd, start

    files = {}
    with tarfile.open(path) as tar:
        for cmd in ("etcd", "etcdctl"):
            files[cmd] = tar.extractfile(f"etcd-{VERSION}-linux-amd64/{cmd}").read()
            fixture[cmd + "Sha256"] = hashlib.sha256(files[cmd]).hexdigest()
    # Seed both modes before any client tests. After the host signals completion, read the
    # full keyspace via gRPC. The guest has no host filesystem or outbound network access.
    script = SETUP + r"""mkdir /data
mount -t tmpfs -o size=900m tmpfs /data
export GOMAXPROCS=2 HOME=/tmp
/etcd --data-dir=/data --log-level=error --listen-client-urls=http://0.0.0.0:2379 --advertise-client-urls=http://127.0.0.1:2379 &
pid=$!
ctl() { /etcdctl --command-timeout=90s --dial-timeout=60s "$@"; }
for mode in jit aot; do
    seed=$(printf '\000\001\377from-cli' | ctl -w json put /seed/$mode) || exit 1
    echo "SEED $mode $seed"
done
echo "FIXTURE READY"
while [ "$(ctl get /fixture/finish --print-value-only)" != "yes" ]; do sleep 5; done
ctl del /fixture/finish >/dev/null || exit 1
rows=$(ctl -w json get "" --from-key) || exit 1
echo "READBACK $rows"
wait $pid
"""
    files["test-init"] = script.encode("ascii")
    initrd(work, files, work)
    log = work / "serial.log"
    with start(work, qemu, work, 2379, ram=2048) as (proc, port):
        def wait_for(prefix):
            deadline = time.monotonic() + 420
            while proc.poll() is None and time.monotonic() < deadline:
                if log.exists():
                    for line in log.read_text(encoding="utf-8", errors="replace").splitlines(keepends=True):
                        if line.startswith(prefix) and line.endswith("\n"):
                            return line[len(prefix):].strip()
                time.sleep(0.5)
            raise RuntimeError(f"Missing {prefix} in {log}")

        wait_for("FIXTURE READY")
        for mode in ("jit", "aot"):
            expected[f"/seed/{mode}"] = json.loads(wait_for(f"SEED {mode} "))["header"]["revision"]
        result = {}
        yield port, result
        signal = json.dumps({"key": base64.b64encode(b"/fixture/finish").decode(), "value": "eWVz"}).encode()
        request = urllib.request.Request(f"http://127.0.0.1:{port}/v3/kv/put", data=signal,
                                         headers={"Content-Type": "application/json"})
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        with opener.open(request, timeout=30) as response:
            if "header" not in json.load(response):
                raise RuntimeError("Could not request etcdctl readback")
        result.update(json.loads(wait_for("READBACK ")))


def exercise(work, package, args):
    guest, qemu = {}, None
    if args.linux_server:
        from core_linux_guest import prepare_guest
        qemu, guest = prepare_guest(work, args.linux_server.resolve(), args.seven.resolve())
    archive = f"etcd-{VERSION}-" + ("windows-amd64.zip" if WINDOWS and not qemu else "linux-amd64.tar.gz")
    digest = WINDOWS_SHA if WINDOWS and not qemu else LINUX_SHA
    url = f"https://storage.googleapis.com/etcd/{VERSION}/{archive}"
    path = work.parent / "downloads" / archive
    download(path, url, digest, args.fetch)
    expected = {}
    fixture = {"version": VERSION, "archiveUrl": url, "sha256": digest}
    if qemu:
        fixture["linuxGuest"] = guest
    else:
        folder = work / "server"
        if WINDOWS:
            with zipfile.ZipFile(path) as z:
                z.extractall(folder)
        else:
            with tarfile.open(path) as tar:
                tar.extractall(folder, filter="data")
        exe = next(folder.glob("*/etcd.exe" if WINDOWS else "*/etcd"))
        cli = exe.with_name("etcdctl.exe" if WINDOWS else "etcdctl")
        fixture.update(etcdSha256=sha(exe), etcdctlSha256=sha(cli))
    EXPECTED["etcd"]["examples/publish.xl"] = "published\n"
    EXPECTED["etcd"]["examples/scan.xl"] = "2\n"

    def prepare(case, source):
        if source.name == "pages.xl":
            return [str(port)]
        if source.name == "scan.xl":
            return [str(port), "/config/jit/"]
        if source.name == "responses.xl":
            return [str(peer.server_address[1])]
        if source.name == "register.xl":
            return [str(port), "/example"]
        if source.name in ("transaction.xl", "publish.xl"):
            prefix = "txn" if source.name == "transaction.xl" else "config"
            return lambda mode: [str(port), f"/{prefix}/{mode}"]
        if source.name == "store.xl":
            def arguments(mode):
                key = f"/seed/{mode}"
                if not qemu:
                    result = ctl(cli, port, "put", key, value=b"\x00\x01\xfffrom-cli")
                    expected[key] = result["header"]["revision"]
                return [str(port), key]
            return arguments
        return []

    with faults() as peer:
        if qemu:
            with guest_server(work, qemu, path, expected, fixture) as (port, result):
                tests = verify(package, None, work, prepare=prepare)
        else:
            with server(work, exe) as port:
                tests = verify(package, None, work, prepare=prepare)
                result = ctl(cli, port, "get", "", "--from-key")
    if peer.seen != FAULTS * 2:
        raise ValueError(f"Unexpected REST request sequence: {peer.seen}")
    if len(expected) != 2 or result["count"] != 10 or len(result["kvs"]) != 10:
        raise ValueError("Expected only two seeds, four transaction keys and four published settings")
    stored = {base64.b64decode(row["key"], validate=True).decode("ascii"): row for row in result["kvs"]}
    revisions = {}
    for key, created in expected.items():
        row = stored[key]
        if base64.b64decode(row["value"], validate=True) != b"\xfffrom-xl\x00" or row["version"] != 2:
            raise ValueError(f"Wrong stored value or version at {key}")
        if row["create_revision"] != created or row["mod_revision"] <= created:
            raise ValueError(f"Unexpected revision at {key}")
        revisions[key] = {"created": created, "updated": row["mod_revision"]}
    commits = {}
    for mode in ("jit", "aot"):
        for group, values in (("txn", (("left", b"20", 2), ("right", b"\0\xff10", 1))),
                              ("config", (("host", b"localhost", 1), ("port", b"8080", 1)))):
            prefix = f"/{group}/{mode}"
            for suffix, value, version in values:
                row = stored[f"{prefix}/{suffix}"]
                revision = row["mod_revision"]
                if (revision != commits.setdefault(prefix, revision) or row["version"] != version
                        or (row["create_revision"] == revision) != (version == 1)
                        or base64.b64decode(row["value"], validate=True) != value):
                    raise ValueError(f"Wrong transaction state at {prefix}/{suffix}")
    return tests, {**fixture, "revisions": revisions, "transactions": commits, "scriptedRequestsPerMode": FAULTS}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    parser.add_argument("--linux-server", type=Path, metavar="VM_ROOT",
                        help="Run Linux etcd and etcdctl with this directory's QEMU and Tiny Core ISO")
    parser.add_argument("--seven", type=Path, default=Path("C:/Program Files/7-Zip/7z.exe"))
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
    if args.linux_server:
        builders["core_linux_guest.py"] = sha(ROOT / "tools/core_linux_guest.py")
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "etcd", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "isolated etcd and etcdctl cross-check via JSON gateway and gRPC",
                   "binary keys, empty values, past revisions and prefix pagination under concurrent change",
                   "conditional create and update, rejected stale write, lease grant, revoke and rejected reuse",
                   "multi-key transactions, conflict, mixed put/delete, stale lease, etcdctl commit revisions",
                   "paged ranges, binary prefix snapshots, concurrent insert/update/delete and retry after bad pages",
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
