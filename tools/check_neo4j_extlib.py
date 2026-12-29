"""Verify Cypher queries and explicit transactions against a local Neo4j Community DBMS."""
import argparse
import base64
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
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
import zipfile

from check_minio_extlib import identity as local_identity
from check_ml_extlibs import EXPECTED, PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify


BINDING = ROOT / "lib/bindings/neo4j"
VERSION = "5.26.21"
NEO = "https://dist.neo4j.org/neo4j-community-5.26.21-windows.zip"
JAVA = ("https://github.com/adoptium/temurin21-binaries/releases/download/jdk-21.0.11%2B10/"
        "OpenJDK21U-jre_x64_windows_hotspot_21.0.11_10.zip")
DIST = {NEO: "122d68508a5f24762e76c9a40b14f54dc3d1f7fcb4892e8509cc66f172fbf9f6",
        JAVA: "be26677aaa20b39a62edcaab4c8857a8b76673b0f45abc0b6143b142b62717e4"}


def build(work):
    package = work / "extlibs/neo4j"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def unpack(work, url, fetch):
    path = work.parent / "downloads" / url.split("/")[-1]
    if fetch and not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=200) as response:
            data = response.read(150 * 1024 * 1024)
        if hashlib.sha256(data).hexdigest() != DIST[url]:
            raise ValueError(f"Unexpected download from {url}")
        with path.open("xb") as file:
            file.write(data)
    if not path.is_file() or sha(path) != DIST[url]:
        raise ValueError(f"Need {path} with SHA-256 {DIST[url]} from {url}")
    with zipfile.ZipFile(path) as archive:
        archive.extractall(work)


def api(port, password, path="", body=None, verb="POST"):
    auth = base64.b64encode(b"neo4j:" + password.encode()).decode()
    headers = {"Authorization": "Basic " + auth, "Content-Type": "application/json", "Accept": "application/json"}
    url = f"http://127.0.0.1:{port}/db/neo4j/query/v2" + path
    data = json.dumps(body or {}).encode() if verb == "POST" else None
    req = urllib.request.Request(url, data, headers, method=verb)
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    with opener.open(req, timeout=45) as response:
        raw = response.read()
        return response.status, json.loads(raw) if raw else None


@contextmanager
def server(work, java, dist):
    certs = work / "local/certificates/https"
    certs.mkdir(parents=True)
    try:
        local_identity(certs)
        with start_db(work, java, dist) as db:
            yield db
    finally:
        (certs / "private.key").unlink(missing_ok=True)


@contextmanager
def start_db(work, java, dist):
    with socket.socket() as http, socket.socket() as bolt, socket.socket() as tls:
        tls.bind(("127.0.0.1", 0))
        secure = tls.getsockname()[1]
        http.bind(("127.0.0.1", 0))
        bolt.bind(("127.0.0.1", 0))
        port, driver = http.getsockname()[1], bolt.getsockname()[1]
    home = work / "local"
    conf = home / "conf"
    conf.mkdir(parents=True)
    for config in (dist / "conf").glob("*.xml"):
        shutil.copy2(config, conf)
    settings = ["server.default_listen_address=127.0.0.1", "server.http.enabled=true",
                f"server.http.listen_address=127.0.0.1:{port}", "server.bolt.enabled=true",
                f"server.bolt.listen_address=127.0.0.1:{driver}", "server.https.enabled=true",
                f"server.https.listen_address=127.0.0.1:{secure}", "dbms.ssl.policy.https.enabled=true",
                "dbms.ssl.policy.https.base_directory=certificates/https", "dbms.ssl.policy.https.client_auth=NONE",
                "dbms.security.auth_enabled=true", "dbms.usage_report.enabled=false",
                "server.memory.pagecache.size=64m"]
    (conf / "neo4j.conf").write_text("\n".join(settings) + "\n", encoding="ascii")
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("NEO4J", "JAVA_", "_JAVA", "JDK_"))}
    env.update(NEO4J_HOME=str(home), NEO4J_CONF=str(conf), JAVA_HOME=str(java.parent.parent))
    java_cmd = [java, "-Xms128m", "-Xmx512m", "-XX:ActiveProcessorCount=2", "-Dfile.encoding=UTF-8",
                "--add-opens=java.base/java.nio=ALL-UNNAMED", "--add-opens=java.base/java.io=ALL-UNNAMED",
                "--add-opens=java.base/sun.nio.ch=ALL-UNNAMED", "-cp", str(dist / "lib/*")]
    password = secrets.token_hex(24)
    with (work / "neo4j.log").open("wb") as log:
        init = [*java_cmd, "org.neo4j.cli.AdminTool", "dbms", "set-initial-password", password]
        admin = subprocess.run(init, cwd=home, env=env, stdout=log, stderr=log, timeout=120)
        if admin.returncode:
            raise RuntimeError(f"Cannot initialize fixture. See {log.name}")
        args = [*java_cmd, "org.neo4j.server.CommunityEntryPoint", f"--home-dir={home}", f"--config-dir={conf}"]
        path = work / "fixture.key"
        with subprocess.Popen(args, cwd=home, env=env, stdout=log, stderr=log) as proc:
            try:
                deadline = time.monotonic() + 240
                opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
                while True:
                    if proc.poll() is not None or time.monotonic() > deadline:
                        raise RuntimeError(f"Neo4j did not start. See {log.name}")
                    try:
                        with opener.open(f"http://127.0.0.1:{port}/", timeout=6) as response:
                            if json.load(response).get("neo4j_version") == VERSION:
                                break
                    except OSError:
                        pass
                    time.sleep(0.2)
                status, result = api(port, password, body={"statement": "RETURN 1"})
                if status != 202 or result.get("data", {}).get("values") != [[1]]:
                    raise RuntimeError("Unexpected Neo4j health response")
                path.write_text(password, encoding="ascii")
                yield port, path, password, secure
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=12)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                path.unlink(missing_ok=True)


FAULTS = ["first", "second", "bad-list", "bad-item", "bad-empty", "begin-after", "inside", "rollback",
          "errors", "width", "truncated", "invalid", "redirect", "ok",
          "begin", "mismatch", "rollback", "first", "begin", "commit"]
BASE = "/db/neo4j/query/v2"


class BadResponse(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_DELETE(self):
        if self.path == BASE + "/tx/abcd":
            self.server.seen.append("rollback")
        self.send_response(200)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        result = {"data": {"fields": ["n"], "values": [[17]]}, "counters": {}}
        if self.path == BASE:
            name = body["statement"]
        elif self.path == BASE + "/tx":
            name = "begin-after" if "bookmarks" in body else "begin"
            result = {"transaction": {"id": "abcd"}}
        elif self.path == BASE + "/tx/abcd":
            name = body["statement"]
            result["transaction"] = {"id": "abcd" if name == "inside" else "other"}
            result["bookmarks"] = ["FB:uncommitted"]
        elif self.path == BASE + "/tx/abcd/commit":
            self.server.seen.append("commit" if not body else "unexpected commit body")
            self.close_connection = True
            return
        else:
            self.send_error(404)
            return
        self.server.seen.append(name)
        expected = {"second": ["FB:A+/=", "FB:B"], "begin-after": ["FB:C"]}
        if ("bookmarks" in body) != (name in expected) or body.get("bookmarks") != expected.get(name):
            self.send_error(400)
            return
        if name == "second" and body.get("parameters") != {"n": 17}:
            self.send_error(400)
            return
        replies = {"first": ["FB:A+/=", "FB:B"], "second": ["FB:C"], "bad-list": "FB:A",
                   "bad-item": ["FB:A", 9], "bad-empty": [""]}
        if name in replies:
            result["bookmarks"] = replies[name]
        if name == "errors":
            result["errors"] = [{"code": "Neo.ClientError.Statement.SyntaxError"}]
        if name == "width":
            result["data"]["values"] = [[]]
        data = b"{" if name == "invalid" else json.dumps(result).encode()
        self.send_response(307 if name == "redirect" else 202)
        if name == "redirect":
            self.send_header("Location", BASE)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data) + (name == "truncated")))
        self.end_headers()
        self.wfile.write(data)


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


def rows(port, password, query, **params):
    status, result = api(port, password, body={"statement": query, "parameters": params})
    if status != 202 or result.get("errors"):
        raise RuntimeError("Unexpected Cypher response")
    return result["data"]["values"]


def exercise(work, package, fetch):
    for url in DIST:
        unpack(work, url, fetch)
    dist = work / f"neo4j-community-{VERSION}"
    java = work / "jdk-21.0.11+10-jre/bin/java.exe"
    modes = []
    EXPECTED["neo4j"]["examples/handoff.xl"] = "签收\n"

    def prepare(case, source):
        if source.name == "responses.xl":
            return [str(peer.server_address[1])]
        if source.name == "station.xl":
            return [str(secure), str(key), str(work / "local/certificates/https/root.der")]
        if source.name == "handoff.xl":
            return lambda mode: [str(port), str(key), mode]
        if source.name == "service.xl":
            def seed(mode):
                modes.append(mode)
                values = rows(port, password, "CREATE (s:Seed {run:$mode, value:42}) RETURN s.value", mode=mode)
                if values != [[42]]:
                    raise ValueError("Missing Neo4j seed")
                return [str(port), str(key), mode]
            return seed
        return []

    with server(work, java, dist) as (port, key, password, secure), faults() as peer:
        tests = verify(package, None, work, prepare=prepare)
        graph = rows(port, password, "MATCH (a:Stop)-[r:ROUTE]->(b:Stop) "
                     "RETURN a.run, a.name, a.id, r.minutes, b.name ORDER BY a.run")
        totals = rows(port, password, "MATCH (s:Stop) RETURN count(s)")
        discarded = rows(port, password, "MATCH (a:Abandoned) RETURN count(a)")
        handoffs = rows(port, password, "MATCH (p:Parcel) RETURN p.batch, p.state ORDER BY p.batch")
    if modes != ["jit", "aot"] or peer.seen != FAULTS * 2:
        raise ValueError("Incomplete execution or unexpected transaction retry")
    expected = [[mode, "O'Neil\\图\n$name", 9007199254740993, 7, "西站"] for mode in sorted(modes)]
    if graph != expected or totals != [[4]] or discarded != [[0]]:
        raise ValueError("Committed graph or rollback differs from reference")
    if handoffs != [[mode, "签收"] for mode in sorted(modes)]:
        raise ValueError("Unexpected parcel state after bookmark handoff")
    return tests, {"version": VERSION, "downloads": DIST, "nodes": totals[0][0], "routes": len(graph),
                   "confirmedHandoffs": handoffs,
                   "uncommittedNodes": discarded[0][0], "scriptedRequestsPerMode": FAULTS}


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
        parser.error("Use Windows x64 for the pinned Neo4j fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"neo4j-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_neo4j_extlib.py", "check_minio_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args.fetch)
    report = {
        "name": "neo4j", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "authenticated Neo4j Community Query API v2 on loopback HTTP and HTTPS",
                   "parameters, exact 64-bit values, nodes, relationships, paths, nulls, counters and Python readback",
                   "explicit commit, rollback, close with uncommitted writes, query error and recovery",
                   "bookmark handoff across clients, two-bookmark requests, malformed results and snapshot isolation",
                   "malformed and truncated replies, HTTP 202 with errors, mismatched transaction and lost commit"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"neo4j-{PLATFORM}-repeat-", dir=base))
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
