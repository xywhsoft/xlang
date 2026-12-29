"""Check the Windows ClickHouse HTTP client against an isolated Linux server in QEMU."""
import argparse
from contextlib import contextmanager
from decimal import Decimal
import hashlib
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import platform
import secrets
import shutil
import sys
import tarfile
import tempfile
import threading
import time
import urllib.parse
import urllib.request

from check_ml_extlibs import EXPECTED, PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify
from core_linux_guest import SETUP, initrd, prepare_guest, start


BINDING = ROOT / "lib/bindings/clickhouse"
VERSION = "25.8.9.20"
FILENAME = f"clickhouse-common-static-{VERSION}-amd64.tgz"
URL = f"https://github.com/ClickHouse/ClickHouse/releases/download/v{VERSION}-lts/{FILENAME}"
SHA512 = ("eca202e5fa9539f4f4813f78bc01dc4e26088478bc693295e49592000680c356"
          "e3ae22ad028dbb6d44a1d5146238a9570ec97ee05d1c56d4d5ec8473134b48b7")


def build(work):
    package = work / "extlibs/clickhouse"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def executable(path, fetch):
    if not path.exists() and fetch:
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(URL, timeout=1500) as response:
            payload = response.read(320 * 1024 * 1024)
        if hashlib.sha512(payload).hexdigest() != SHA512:
            raise ValueError("Unexpected ClickHouse release")
        with path.open("xb") as file:
            file.write(payload)
    if not path.is_file() or hashlib.sha512(path.read_bytes()).hexdigest() != SHA512:
        raise ValueError(f"Need {path} from {URL}")
    with tarfile.open(path) as archive:
        entry = next(m for m in archive if m.name.endswith("/usr/bin/clickhouse") and m.isfile())
        return archive.extractfile(entry).read()


BOOT = SETUP + """hostname xl-test
echo "127.0.0.1 localhost xl-test" >/etc/hosts
mkdir -p /data/tmp /data/user_files /data/format_schemas /var/log
export TZ=UTC
echo "Launching ClickHouse"
/clickhouse server --config-file=/config.xml
echo "Guest exit $?"
poweroff -f
"""

CONFIG = """<clickhouse>
    <logger><level>warning</level><console>true</console></logger>
    <listen_host>10.0.2.15</listen_host>
    <http_port>8123</http_port>
    <path>/data/</path>
    <tmp_path>/data/tmp/</tmp_path>
    <user_files_path>/data/user_files/</user_files_path>
    <format_schema_path>/data/format_schemas/</format_schema_path>
    <timezone>UTC</timezone>
    <background_schedule_pool_size>4</background_schedule_pool_size>
    <background_message_broker_schedule_pool_size>2</background_message_broker_schedule_pool_size>
    <background_distributed_schedule_pool_size>2</background_distributed_schedule_pool_size>
    <background_buffer_flush_schedule_pool_size>2</background_buffer_flush_schedule_pool_size>
    <max_server_memory_usage>1300000000</max_server_memory_usage>
    <mark_cache_size>16777216</mark_cache_size>
    <uncompressed_cache_size>16777216</uncompressed_cache_size>
    <profiles><default><max_threads>2</max_threads><max_insert_threads>1</max_insert_threads></default></profiles>
    <users><default><password_sha256_hex>{digest}</password_sha256_hex>
        <profile>default</profile><quota>default</quota></default></users>
    <quotas><default></default></quotas>
</clickhouse>"""


def api(port, password, sql):
    url = f"http://127.0.0.1:{port}/?wait_end_of_query=1"
    headers = {"X-ClickHouse-User": "default", "X-ClickHouse-Key": password, "Content-Type": "text/plain"}
    req = urllib.request.Request(url, sql.encode(), headers)
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    with opener.open(req, timeout=60) as response:
        return response.read().decode("utf-8")


@contextmanager
def server(folder, qemu, boot, binary):
    password = secrets.token_hex(24)
    digest = hashlib.sha256(password.encode()).hexdigest()
    path = folder / "fixture.key"
    image = folder / "guest.img"
    try:
        initrd(folder, {"test-init": BOOT.encode(), "config.xml": CONFIG.format(digest=digest).encode(),
                        "clickhouse": binary}, boot)
        with start(folder, qemu, boot, 8123, 4096) as (proc, port):
            deadline = time.monotonic() + 420
            opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
            while True:
                if proc.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError(f"ClickHouse failed to start. Inspect {folder / 'serial.log'}")
                try:
                    with opener.open(f"http://127.0.0.1:{port}/ping", timeout=3) as response:
                        if response.read() == b"Ok.\n":
                            break
                except OSError:
                    pass
                time.sleep(0.3)
            if api(port, password, "SELECT version()").strip() != VERSION:
                raise ValueError("Wrong ClickHouse version")
            path.write_text(password, encoding="ascii")
            yield port, password, path
    finally:
        path.unlink(missing_ok=True)
        image.unlink(missing_ok=True)


FAULTS = ["badjson", "truncated", "denied", "redirect", "meta", "rows", "width", "exception", "code",
          "mime", "errortext", "lost", "recovered"]


BATCHES = [("items", [{"label": "甲"}, {"label": "乙"}]), ("items", [{"label": "丙"}]),
           ("events", [{"id": 1}, {"id": 2}]), ("events", [{"id": 3}]), ("events", [{"id": 3}])]


class BadResponse(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        name = self.rfile.read(int(self.headers["Content-Length"])).decode()
        fields = urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
        if (self.headers.get("X-ClickHouse-Key") != "fixture" or fields.get("wait_end_of_query") != ["1"]
                or fields.get("default_format") != ["JSONCompact"] or "fixture" in self.path):
            self.send_error(400)
            return
        if name.startswith("INSERT INTO "):
            index = len(self.server.batches) % len(BATCHES)
            table, expected = BATCHES[index]
            lines = name.split("\n")
            rows = [json.loads(line) for line in lines[1:-1]]
            if lines[0] != f"INSERT INTO `{table}` FORMAT JSONEachRow" or lines[-1] or rows != expected:
                self.send_error(400)
                return
            self.server.batches.append(name)
            if index == 2:
                self.close_connection = True
                return
            self.send_response(503 if index == 3 else 200)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        self.server.seen.append(name)
        if name == "lost":
            self.close_connection = True
            return
        data = {"meta": [{"name": "n", "type": "UInt8"}], "data": [[42]], "rows": 1}
        if name == "meta":
            del data["meta"][0]["type"]
        if name == "width":
            data["data"][0].append(None)
        if name == "rows":
            data["rows"] = 0
        if name == "exception":
            data["exception"] = "partial response"
        raw = {"badjson": b"{", "errortext": b"DB::Exception"}.get(name, json.dumps(data).encode())
        self.send_response({"denied": 403, "redirect": 307}.get(name, 200))
        if name == "redirect":
            self.send_header("Location", "/other")
        if name == "code":
            self.send_header("X-ClickHouse-Exception-Code", "47")
        self.send_header("Content-Type", "text/plain" if name == "mime" else "application/json")
        self.send_header("Content-Length", str(len(raw) + (name == "truncated")))
        self.end_headers()
        self.wfile.write(raw)


@contextmanager
def faults():
    with HTTPServer(("127.0.0.1", 0), BadResponse) as peer:
        peer.seen = []
        peer.batches = []
        worker = threading.Thread(target=peer.serve_forever, args=(0.05,))
        worker.start()
        try:
            yield peer
        finally:
            peer.shutdown()
            worker.join()


def exercise(work, package, args):
    qemu, guest = prepare_guest(work, args.vm.resolve(), args.seven.resolve())
    binary = executable(work.parent / "downloads" / FILENAME, args.fetch)
    modes = []
    EXPECTED["clickhouse"]["examples/load.xl"] = "11\n"

    def prepare(case, source):
        if source.name in ("responses.xl", "batch.xl"):
            return [str(peer.server_address[1])]
        if source.name == "load.xl":
            def load(mode):
                table = f"batch_{mode}"
                api(port, password, f"CREATE TABLE xl_test.{table} (id UInt32, site String, reading Decimal(24, 2)) "
                                    "ENGINE=MergeTree ORDER BY id")
                return [str(port), str(key), table]
            return load
        if source.name == "sum.xl":
            return [str(port), str(key)]
        if source.name == "service.xl":
            def arguments(mode):
                modes.append(mode)
                return [str(port), str(key), mode]
            return arguments
        return []

    label = "西湖 ' ?+&%#\t\n\\N\r末"
    expected = [
        dict(id=3, label="东站", amount=Decimal("-19.25"), note="你好", tags=[]),
        dict(id=7, label=label, amount=40, note='"ok"', tags=[65535]),
        dict(id=2**64-1, label=label, amount=Decimal("9007199254740993.17"), note=None, tags=[1, 2]),
    ]
    with server(work, qemu, work, binary) as (port, password, key), faults() as peer:
        api(port, password, "CREATE DATABASE xl_test")
        tests = verify(package, None, work, prepare=prepare)
        for mode in modes:
            sql = f"SELECT * FROM xl_test.items_{mode} ORDER BY id FORMAT JSONEachRow"
            rows = [json.loads(line, parse_float=Decimal) for line in api(port, password, sql).splitlines()]
            if rows != expected:
                raise ValueError("Unexpected rows after batch insert")
            sql = f"SELECT * FROM xl_test.batch_{mode} ORDER BY id FORMAT JSONEachRow"
            streamed = [json.loads(line, parse_float=Decimal) for line in api(port, password, sql).splitlines()]
            wanted = [dict(id=i, site=f"东站\n{i}", reading=Decimal(f"{2**53 + 1 + i}.01")) for i in range(11)]
            if streamed != wanted:
                raise ValueError("Unexpected streamed readings or duplicate inserts")
    if len(peer.batches) != 2 * len(BATCHES) or any(
            peer.batches[end - 2] != peer.batches[end - 1] for end in (len(BATCHES), 2 * len(BATCHES))):
        raise RuntimeError("Unexpected request count or changed retry payload")
    if modes != ["jit", "aot"] or peer.seen != FAULTS * 2:
        raise RuntimeError("Missing operations or automatic retry")
    return tests, {"version": VERSION, "url": URL, "sha512": SHA512, "guest": guest,
                   "serverSha256": hashlib.sha256(binary).hexdigest(), "checkedRows": len(expected) * len(modes),
                   "streamedRows": len(wanted) * len(modes), "controlledBatchSizes": [len(v) for _, v in BATCHES],
                   "identicalExplicitRetries": len(modes),
                   "scriptedRequestsPerMode": FAULTS}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    parser.add_argument("--vm", type=Path, default=Path("D:/linux"))
    parser.add_argument("--seven", type=Path, default=Path("C:/Program Files/7-Zip/7z.exe"))
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the pinned ClickHouse fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"clickhouse-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_clickhouse_extlib.py", "core_linux_guest.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "clickhouse", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "Linux ClickHouse in RAM with local port forwarding and no host disks",
                   "MergeTree, typed parameters, JSONEachRow insert and independent Decimal/UInt64 readback",
                   "bounded batches, UTF-8 byte limits, lost acknowledgement, discard and identical explicit retry",
                   "metadata, arrays, nulls, aggregate and empty results, rejected inserts and invalid SQL",
                   "malformed and partial results, redirects, dropped acknowledgement without automatic retry"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"clickhouse-{PLATFORM}-repeat-", dir=base))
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
