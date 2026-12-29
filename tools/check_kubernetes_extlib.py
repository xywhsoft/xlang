"""Check the xlang Kubernetes client with kube-apiserver and etcd in an isolated guest."""
import argparse
from contextlib import contextmanager
import hashlib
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
import urllib.parse
import urllib.request

from check_ml_extlibs import EXPECTED, PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify
from core_linux_guest import SETUP, initrd, prepare_guest, start


BINDING = ROOT / "lib/bindings/kubernetes"
VERSION = "1.36.2"
FILENAME = f"envtest-v{VERSION}-linux-amd64.tar.gz"
URL = f"https://github.com/kubernetes-sigs/controller-tools/releases/download/envtest-v{VERSION}/{FILENAME}"
SHA512 = ("ea743186c8a799f5cf8faf16969f86189d003cb7d130e0ac4b58789f1e5748dc"
          "f30ebe91c837a10d5ac415383da3e10b9e64d65785c938c23e739781cfb76f08")


def build(work):
    package = work / "extlibs/kubernetes"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def executables(path, fetch):
    if not path.exists() and fetch:
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(URL, timeout=900) as response:
            payload = response.read(90 * 1024 * 1024)
        if hashlib.sha512(payload).hexdigest() != SHA512:
            raise ValueError("Unexpected envtest archive")
        with path.open("xb") as file:
            file.write(payload)
    if not path.is_file() or hashlib.sha512(path.read_bytes()).hexdigest() != SHA512:
        raise ValueError(f"Need {path} from {URL}")
    with tarfile.open(path) as archive:
        return {n: archive.extractfile(f"controller-tools/envtest/{n}").read() for n in ("kube-apiserver", "etcd")}


BOOT = SETUP + """set -e
hostname xl-cluster
echo "127.0.0.1 localhost" >/etc/hosts
echo "10.0.2.15 xl-cluster" >>/etc/hosts
export GOMAXPROCS=2 HOME=/tmp TZ=UTC
mount -t tmpfs -o size=1G tmpfs /tmp
mkdir /tmp/cert
ulimit -n 65536
/etcd --name=fixture --data-dir=/tmp/etcd --log-level=warn --client-cert-auth=true --trusted-ca-file=/root.pem --cert-file=/leaf.pem --key-file=/leaf.key --listen-client-urls=https://127.0.0.1:2379 --advertise-client-urls=https://127.0.0.1:2379 --listen-peer-urls=http://127.0.0.1:2380 --initial-advertise-peer-urls=http://127.0.0.1:2380 --initial-cluster=fixture=http://127.0.0.1:2380 &
db=$!
sleep 3
/kube-apiserver --bind-address=10.0.2.15 --advertise-address=10.0.2.15 --secure-port=6443 --anonymous-auth=false --authorization-mode=RBAC --token-auth-file=/users.csv --etcd-servers=https://127.0.0.1:2379 --etcd-cafile=/root.pem --etcd-certfile=/client.pem --etcd-keyfile=/client.key --tls-cert-file=/leaf.pem --tls-private-key-file=/leaf.key --service-cluster-ip-range=10.42.0.0/24 --service-account-key-file=/sa.pub --service-account-issuer=https://kubernetes.default.svc --service-account-signing-key-file=/sa.key --cert-dir=/tmp/cert &
service=$!
while kill -0 $db && kill -0 $service; do sleep 2; done
poweroff -f
"""


def certificates(home, openssl):
    def invoke(*args):
        subprocess.run([openssl, *args], cwd=home, check=True, stdout=subprocess.DEVNULL, timeout=30)

    for name in ("root", "leaf", "client"):
        invoke("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", name + ".key")
    invoke("req", "-new", "-x509", "-sha256", "-days", "2", "-key", "root.key",
           "-subj", "/CN=XL fixture root", "-out", "root.pem",
           "-addext", "basicConstraints=critical,CA:TRUE", "-addext", "keyUsage=critical,keyCertSign,cRLSign")
    invoke("req", "-new", "-sha256", "-key", "leaf.key", "-subj", "/CN=127.0.0.1", "-out", "leaf.csr")
    (home / "ext.conf").write_text("subjectAltName=IP:127.0.0.1,IP:10.0.2.15\nbasicConstraints=critical,CA:FALSE\n"
                                    "keyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth,clientAuth\n", "ascii")
    invoke("x509", "-req", "-in", "leaf.csr", "-CA", "root.pem", "-CAkey", "root.key",
           "-CAcreateserial", "-days", "2", "-sha256", "-extfile", "ext.conf", "-out", "leaf.pem")
    invoke("req", "-new", "-sha256", "-key", "client.key", "-subj", "/CN=fixture", "-out", "client.csr")
    (home / "ext.conf").write_text("basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=clientAuth\n", "ascii")
    invoke("x509", "-req", "-in", "client.csr", "-CA", "root.pem", "-CAkey", "root.key",
           "-CAcreateserial", "-days", "2", "-sha256", "-extfile", "ext.conf", "-out", "client.pem")
    invoke("x509", "-in", "root.pem", "-outform", "DER", "-out", home / "root.der")
    invoke("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", "sa.key")
    invoke("ec", "-in", "sa.key", "-pubout", "-out", "sa.pub")


def ready(proc, url, opener, token):
    deadline = time.monotonic() + 600
    headers = {"Authorization": "Bearer " + token}
    while True:
        if time.monotonic() >= deadline or proc.poll() is not None:
            raise RuntimeError(f"Fixture failed to start at {url}")
        try:
            with opener.open(urllib.request.Request(url, headers=headers), timeout=15) as response:
                if response.status == 200:
                    return
        except OSError:
            pass
        time.sleep(0.3)


@contextmanager
def server(work, qemu, boot, executables, openssl):
    image = work / "guest.img"
    with tempfile.TemporaryDirectory(prefix="cluster-", dir=work) as folder:
        home = Path(folder)
        certificates(home, openssl)
        admin, client = secrets.token_hex(32), secrets.token_hex(32)
        key = home / "fixture.key"
        key.write_text(client, "ascii")
        users = f"{admin},fixture-admin,101,system:masters\n{client},xl-fixture,102,xl-clients\n"
        pem = {name: (home / name).read_bytes() for name in
               ("root.pem", "leaf.pem", "leaf.key", "client.pem", "client.key", "sa.pub", "sa.key")}
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        context.load_verify_locations(cafile=home / "root.pem")
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}),
                                              urllib.request.HTTPSHandler(context=context))

        def api(path, doc=None):
            headers = {"Authorization": "Bearer " + admin, "Content-Type": "application/json"}
            body = json.dumps(doc).encode() if doc else None
            with opener.open(urllib.request.Request(root + path, body, headers), timeout=60) as response:
                return json.load(response)

        try:
            initrd(work, {"test-init": BOOT.encode(), "users.csv": users.encode(), **pem, **executables}, boot)
            with start(work, qemu, boot, 6443, 4096) as (proc, port):
                root = f"https://127.0.0.1:{port}"
                ready(proc, root + "/readyz", opener, admin)
                if api("/version")["gitVersion"] != "v" + VERSION:
                    raise ValueError("Wrong test API server version")
                api("/api/v1/namespaces", {"apiVersion": "v1", "kind": "Namespace", "metadata": {"name": "xl-test"}})
                group = "rbac.authorization.k8s.io"
                meta = {"name": "xl-role", "namespace": "xl-test"}
                prefix = "/apis/" + group + "/v1/namespaces/xl-test/"
                verbs = ["create", "get", "list", "update", "patch", "delete"]
                api(prefix + "roles", {"apiVersion": group + "/v1", "kind": "Role", "metadata": meta,
                                       "rules": [{"apiGroups": [""], "resources": ["configmaps"], "verbs": verbs + ["watch"]},
                                                 {"apiGroups": ["apps"], "resources": ["deployments"], "verbs": verbs}]})
                api(prefix + "rolebindings", {"apiVersion": group + "/v1", "kind": "RoleBinding", "metadata": meta,
                                             "subjects": [{"kind": "User", "apiGroup": group, "name": "xl-fixture"}],
                                             "roleRef": {"kind": "Role", "apiGroup": group, "name": "xl-role"}})
                yield port, key, home / "root.der", api
        finally:
            image.unlink(missing_ok=True)


FAULTS = ["badjson", "partial", "denied", "redirect", "status", "mime", "namespace", "wrongname", "revision",
          "ambiguous", "continuation", "lost", "absent"]
WATCHES = ["v+/=", "empty", "early", "callback", "gone", "expired", "denied", "mime", "status", "object",
           "namespace", "revision", "bookmark", "unknown", "duplicate", "partial", "oversize", "split-large",
           "recovered"]


def watch_payloads(name):
    def event(action, version, namespace="xl-test"):
        meta = {"resourceVersion": version}
        obj = {"apiVersion": "v1", "kind": "ConfigMap", "metadata": meta}
        if action != "BOOKMARK":
            meta.update(name="city", namespace=namespace, uid="abcd")
            obj["data"] = {"city": "武汉"}
        return json.dumps({"type": action, "object": obj}, ensure_ascii=False).encode() + b"\n"

    added = event("ADDED", "r1")
    if name == "v+/=":
        offset = added.index("武".encode()) + 1
        return [added[:offset], added[offset:-1], b"\r\n\n" + event("BOOKMARK", "r2") +
                event("MODIFIED", "r3") + event("DELETED", "r4")]
    if name in ("status", "expired"):
        error = {"kind": "Status", "status": "Failure", "code": 410 if name == "expired" else 500}
        return ([added] if name == "expired" else []) + [json.dumps({"type": "ERROR", "object": error}).encode() + b"\n"]
    if name in ("early", "callback"):
        return [added + b"not-an-event\n"]
    bad = {"object": b'{"type":"ADDED","object":null}\n', "namespace": event("ADDED", "r2", "other"),
           "revision": event("ADDED", ""), "bookmark": event("BOOKMARK", ""), "unknown": event("BAD", "r1"),
           "duplicate": added.replace(b'"ADDED"', b'"ADDED","type":"ADDED"'), "partial": added[:-1],
           "oversize": b" " * 512 + added}
    if name == "split-large":
        return [b" " * 300, b" " * 213]
    if name in ("empty", "denied", "mime", "gone"):
        return []
    return [bad.get(name, added)]


class BadResponse(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def watch(self, query):
        name = query.get("resourceVersion", [""])[0]
        expected = {"watch": ["true"], "allowWatchBookmarks": ["true"], "timeoutSeconds": ["10"],
                    "resourceVersion": [name]}
        if name == "v+/=":
            expected.update(labelSelector=["app in (a,b)"], fieldSelector=["metadata.name=city"], timeoutSeconds=["7"])
        if name not in WATCHES or query != expected:
            self.send_error(400)
            return
        self.server.watches.append(name)
        self.send_response({"gone": 410, "denied": 403}.get(name, 200))
        self.send_header("Content-Type", "text/plain" if name == "mime" else "application/json;stream=watch")
        self.send_header("Transfer-Encoding", "chunked")
        self.end_headers()
        try:
            for chunk in watch_payloads(name):
                self.wfile.write(f"{len(chunk):x}\r\n".encode() + chunk + b"\r\n")
            if name in ("early", "callback"):
                # Never send the final chunk. Both callback exits must close the socket immediately.
                self.connection.settimeout(8)
                if not self.connection.recv(1):
                    self.server.closed.append(name)
            else:
                self.wfile.write(b"0\r\n\r\n")
        except ConnectionError:
            if name in ("early", "callback"):
                self.server.closed.append(name)
        except TimeoutError:
            self.close_connection = True

    def do_GET(self):
        url = urllib.parse.urlsplit(self.path)
        name = url.path.rsplit("/", 1)[-1]
        if url.path == "/api/v1/namespaces/xl-test/configmaps":
            return self.watch(urllib.parse.parse_qs(url.query, keep_blank_values=True))
        if name == "deployments":
            query = {"continue": ["+a=b/c"], "limit": ["1"], "labelSelector": ["app in (a,b)"]}
            if url.path != "/apis/apps/v1/namespaces/xl-test/deployments" or urllib.parse.parse_qs(url.query) != query:
                self.send_error(400)
                return
            name = "continuation"
        elif url.path != "/api/v1/namespaces/xl-test/configmaps/" + name:
            self.send_error(400)
            return
        self.server.seen.append(name)
        meta = {"name": name, "namespace": "xl-test", "resourceVersion": "11", "uid": "abcd"}
        record = {"kind": "ConfigMap", "apiVersion": "v1", "metadata": meta}
        if name == "namespace":
            meta["namespace"] = "other"
        if name == "wrongname":
            meta["name"] = "other"
        if name == "revision":
            del meta["resourceVersion"]
        if name in ("absent", "ambiguous", "status"):
            record = {"kind": "Status", "apiVersion": "v1", "status": "Failure", "reason": "NotFound",
                      "code": 404, "details": {"name": "absent"}}
        if name == "continuation":
            record = {"kind": "DeploymentList", "apiVersion": "apps/v1", "items": [],
                      "metadata": {"resourceVersion": "11", "continue": 123}}
        data = b"{" if name == "badjson" else json.dumps(record).encode()
        self.send_response({"denied": 403, "redirect": 307, "absent": 404, "ambiguous": 404}.get(name, 200))
        if name == "redirect":
            self.send_header("Location", "/other")
        self.send_header("Content-Type", "text/plain" if name == "mime" else "application/json")
        self.send_header("Content-Length", str(len(data) + (name == "partial")))
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path == "/api/v1/namespaces/xl-test/configmaps" and json.loads(body)["metadata"]["name"] == "lost":
            self.server.seen.append("lost")
        self.close_connection = True


@contextmanager
def faults():
    with HTTPServer(("127.0.0.1", 0), BadResponse) as peer:
        peer.seen = []
        peer.watches = []
        peer.closed = []
        worker = threading.Thread(target=peer.serve_forever, args=(0.05,))
        worker.start()
        try:
            yield peer
        finally:
            peer.shutdown()
            worker.join()


def exercise(work, package, args):
    qemu, guest = prepare_guest(work, args.vm.resolve(), args.seven.resolve())
    tools = executables(work.parent / "downloads" / FILENAME, args.fetch)
    modes = []
    EXPECTED["kubernetes"]["examples/watch.xl"] = "ADDED city\n"

    def prepare(case, source):
        if source.name == "watch.xl":
            if source.parent.name == "examples":
                return [str(port), str(key), str(root), "xl-test", "track=city", version]
            return [str(peer.server_address[1])]
        if source.name == "responses.xl":
            return [str(peer.server_address[1])]
        if source.name in ("names.xl", "service.xl"):
            argv = [str(port), str(key), str(root), "xl-test"]
            if source.name == "names.xl":
                return argv + ["example=yes"]

            def arguments(mode):
                modes.append(mode)
                return argv + [mode]
            return arguments
        return []

    with server(work, qemu, work, tools, args.openssl.resolve()) as (port, key, root, api), faults() as peer:
        configs = "/api/v1/namespaces/xl-test/configmaps"
        jobs = "/apis/apps/v1/namespaces/xl-test/deployments"
        api(configs, {"kind": "ConfigMap", "apiVersion": "v1", "metadata": {"name": "hello", "labels": {"example": "yes"}}})
        version = api(configs)["metadata"]["resourceVersion"]
        api(configs, {"kind": "ConfigMap", "apiVersion": "v1", "metadata": {"name": "city", "labels": {"track": "city"}}})
        tests = verify(package, None, work, prepare=prepare)
        actual = {item["metadata"]["name"]: item for item in api(configs)["items"]}
        if set(actual) != {"hello", "city", "first-jit", "first-aot"}:
            raise ValueError("Unexpected ConfigMaps after UID-conditional deletes")
        for mode in modes:
            obj = actual["first-" + mode]
            if obj["data"] != {"message": "已更新", "keep": "yes", "extra": "42"}:
                raise ValueError("Stored map changed after stale update or merge patch")
            obj = api(jobs + "/meter-" + mode)
            if obj["spec"]["replicas"] != 2 or obj["metadata"]["generation"] != 2:
                raise ValueError("Unexpected Deployment desired state")
    if modes != ["jit", "aot"] or peer.seen != FAULTS * 2:
        raise RuntimeError("Missing requests or automatic retry")
    if peer.watches != WATCHES * 2 or peer.closed != ["early", "callback"] * 2:
        raise RuntimeError("Missing watch requests or client did not close the live stream")
    return tests, {"version": VERSION, "url": URL, "sha512": SHA512, "guest": guest,
                   "binaries": {name: hashlib.sha256(data).hexdigest() for name, data in tools.items()},
                   "checkedConfigMaps": len(modes), "checkedDeployments": len(modes),
                   "watchedChangesPerMode": ["ADDED", "MODIFIED", "MODIFIED", "DELETED"],
                   "scriptedWatchesPerMode": WATCHES, "earlyCloses": len(peer.closed),
                   "scriptedRequestsPerMode": FAULTS}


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
        parser.error("Use Windows x64 for the pinned Kubernetes fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"kubernetes-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_kubernetes_extlib.py", "core_linux_guest.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "kubernetes", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "QEMU envtest kube-apiserver with TLS, RBAC and mTLS etcd",
                   "ConfigMap create, label and field selectors, continue token and consistent pagination",
                   "streaming watch, resume from a processed change, split UTF-8, bookmarks and HTTP/in-stream 410",
                   "replace with stale version conflict, merge patch, delete precondition and permission denial",
                   "independent stored ConfigMap and Deployment desired state readback, no scheduler or kubelet",
                   "response identities, invalid JSON, status errors and lost write acknowledgement"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"kubernetes-{PLATFORM}-repeat-", dir=base))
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
