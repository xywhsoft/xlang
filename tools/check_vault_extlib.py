"""Exercise the Vault KV v2 client against a disposable TLS-enabled development server."""
import argparse
from contextlib import contextmanager
import hashlib
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import platform
import secrets
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request
import zipfile

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify


BINDING = ROOT / "lib/bindings/vault"
VERSION = "1.21.4"
FILENAME = f"vault_{VERSION}_windows_amd64.zip"
BASE = f"https://releases.hashicorp.com/vault/{VERSION}/"
URL = BASE + FILENAME
DIGEST = "eaee599df806d467c14f572fdede45c7a5ae3948386343e9db0fe5ce921d4e0a"


def build(work):
    package = work / "extlibs/vault"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def binary(work, fetch):
    path = work.parent / "downloads" / FILENAME
    if not path.exists() and fetch:
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(URL, timeout=600) as response:
            data = response.read(240 * 1024 * 1024)
        if hashlib.sha256(data).hexdigest() != DIGEST:
            raise ValueError(f"Unexpected download from {URL}")
        with path.open("xb") as file:
            file.write(data)
    if not path.is_file() or sha(path) != DIGEST:
        raise ValueError(f"Need {path} with SHA-256 {DIGEST} from {URL}")
    with zipfile.ZipFile(path) as z:
        z.extract("vault.exe", work)
    return work / "vault.exe"


@contextmanager
def server(work, exe):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    with tempfile.TemporaryDirectory(prefix="instance-", dir=work) as folder:
        home = Path(folder)
        token = secrets.token_hex(32)
        addr = f"127.0.0.1:{port}"
        env = {k: v for k, v in os.environ.items() if not k.upper().startswith("VAULT")}
        env.update(HOME=folder, USERPROFILE=folder, GOMAXPROCS="2", VAULT_DEV_ROOT_TOKEN_ID=token)
        args = [exe, "server", "-dev", "-dev-no-store-token", "-dev-tls", "-dev-tls-cert-dir=" + folder,
                "-dev-listen-address=" + addr, "-log-level=error"]
        # Dev mode prints bootstrap credentials. Never retain or display that output.
        with subprocess.Popen(args, cwd=home, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) as proc:
            try:
                deadline = time.monotonic() + 150
                ca = home / "vault-ca.pem"
                url = "https://" + addr + "/v1/"
                while True:
                    if proc.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError("Vault fixture did not become ready")
                    if ca.is_file():
                        try:
                            context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
                            context.load_verify_locations(ca)
                            opener = urllib.request.build_opener(urllib.request.ProxyHandler({}),
                                                                 urllib.request.HTTPSHandler(context=context))
                            with opener.open(url + "sys/health", timeout=6) as response:
                                if json.load(response).get("version") == VERSION:
                                    break
                        except OSError:
                            pass
                    time.sleep(0.2)
                root = home / "root.der"
                root.write_bytes(ssl.PEM_cert_to_DER_cert(ca.read_text("ascii")))
                path = home / "fixture.key"
                path.write_text(token, encoding="ascii")

                def api(target, body=None):
                    req = urllib.request.Request(url + target, json.dumps(body).encode() if body else None,
                                                 {"X-Vault-Token": token, "Content-Type": "application/json"})
                    with opener.open(req, timeout=10) as response:
                        return json.load(response)["data"]

                yield port, path, root, api
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=10)
                    except subprocess.TimeoutExpired:
                        proc.kill()


FAULTS = ["badjson", "truncated", "hidden", "denied", "redirect", "version", "invalid", "errors", "lost", "recovered"]


class BadResponse(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        if self.path == "/v1/secret/data/lost" and body == {"data": {"color": "blue"}, "options": {"cas": 0}}:
            self.server.seen.append("lost")
        self.close_connection = True

    def do_GET(self):
        target = urllib.parse.urlsplit(self.path)
        name = target.path.rsplit("/", 1)[-1]
        if self.headers.get("X-Vault-Token") != "fixture" or (name != "recovered" and target.query != "version=3"):
            self.send_error(400)
            return
        self.server.seen.append(name)
        data = {"data": {"data": {"color": "blue"}, "metadata": {"version": 3, "created_time": "now"}}}
        if name == "version":
            data["data"]["metadata"]["version"] = 4
        if name == "invalid":
            data["data"]["data"] = []
        if name in ("hidden", "errors"):
            data = {"errors": ["simulated error"]}
        raw = b"{" if name == "badjson" else json.dumps(data).encode()
        self.send_response({"hidden": 404, "denied": 403, "redirect": 307}.get(name, 200))
        if name == "redirect":
            self.send_header("Location", "/v1/secret/data/recovered")
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw) + (name == "truncated")))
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
    exe = binary(work, fetch)
    modes = []

    def prepare(case, source):
        if source.name == "responses.xl":
            return [str(peer.server_address[1])]
        if source.name == "version.xl":
            return [str(port), str(key), str(root), "fixture/seed"]
        if source.name == "service.xl":
            def arguments(mode):
                modes.append(mode)
                return [str(port), str(key), str(root), mode]
            return arguments
        return []

    with server(work, exe) as (port, key, root, api), faults() as peer:
        api("secret/data/fixture/seed", {"data": {"count": 42}, "options": {"cas": 0}})
        tests = verify(package, None, work, prepare=prepare)
        for mode in modes:
            name = urllib.parse.quote(mode + "/位置 +#?%/配置")
            metadata = api("secret/metadata/" + name)
            if metadata["current_version"] != 2 or set(metadata["versions"]) != {"1", "2"}:
                raise ValueError("Unexpected version after stale CAS writes")
            if any(v["destroyed"] or v["deletion_time"] for v in metadata["versions"].values()):
                raise ValueError("The soft-deleted versions were not restored")
            first = api("secret/data/" + name + "?version=1")
            current = api("secret/data/" + name)
            if first["data"] != {"label": '测试\n"line"', "nested": {"active": True}, "items": [1, 2, 3]}:
                raise ValueError("First version changed")
            if current["data"] != {"count": 7, "active": False} or current["metadata"]["version"] != 2:
                raise ValueError("Stale CAS overwrote the current version")
    if modes != ["jit", "aot"] or peer.seen != FAULTS * 2:
        raise RuntimeError("Missing operations or automatic retry")
    return tests, {"version": VERSION, "url": URL, "sha256": DIGEST, "serverSha256": sha(exe),
                   "restoredVersions": 2 * len(modes), "scriptedRequestsPerMode": FAULTS}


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
        parser.error("Use Windows x64 for the pinned Vault fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"vault-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_vault_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args.fetch)
    report = {
        "name": "vault", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "disposable Vault dev TLS instance and Python KV v2 cross-check",
                   "nested data, encoded paths, metadata, subdirectories and explicit version reads",
                   "create-only and stale CAS rejection, soft deletion and recovery of historical versions",
                   "errors, redirection, truncation, missing-key ambiguity and dropped write response without retry"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"vault-{PLATFORM}-repeat-", dir=base))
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
