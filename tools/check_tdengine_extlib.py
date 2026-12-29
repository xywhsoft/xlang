"""Check the Windows TDengine REST client against an isolated Linux server in QEMU."""
import argparse
import base64
from contextlib import contextmanager
import hashlib
import io
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import platform
import shutil
import sys
import tarfile
import tempfile
import threading
import time
import urllib.request

from check_ml_extlibs import EXPECTED, PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify
from core_linux_guest import SETUP, initrd, prepare_guest, start


BINDING = ROOT / "lib/bindings/tdengine"
VERSION = "3.3.6.13"
FILENAME = f"TDengine-server-{VERSION}-Linux-x64.tar.gz"
URL = f"https://www.tdengine.com/assets-download/3.0/{FILENAME}"
BASE_URL = "https://cdimage.ubuntu.com/ubuntu-base/releases/22.04/release/"
BASE_FILE = "ubuntu-base-22.04.5-base-amd64.tar.gz"
BASE_SHA256 = "242cd8898b33ea806ef5f13b1076ed7c76f9f989d18384452f7166692438ff1a"
DIGEST = "3fa7cecb23349af4e1fb18656012d70dd11728a5619b96d9e4ea2508c61fb5c3"


def build(work):
    package = work / "extlibs/tdengine"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def download(path, url, digest, fetch):
    if not path.exists() and fetch:
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=1200) as response:
            payload = response.read(200 * 1024 * 1024)
        if hashlib.sha256(payload).hexdigest() != digest:
            raise ValueError(f"Unexpected or incomplete payload from {url}")
        with path.open("xb") as file:
            file.write(payload)
    if not path.is_file() or sha(path) != digest:
        raise ValueError(f"Need {path} with SHA-256 {digest} from {url}")
    return path


def binaries(cache, fetch):
    userland = download(cache / BASE_FILE, BASE_URL + BASE_FILE, BASE_SHA256, fetch)
    path = download(cache / FILENAME, URL, DIGEST, fetch)
    root = f"TDengine-server-{VERSION}"
    with tarfile.open(path) as archive:
        package = archive.extractfile(f"{root}/package.tar.gz").read()
        native = archive.extractfile(f"{root}/driver/libtaosnative.so.{VERSION}").read()
    with tarfile.open(fileobj=io.BytesIO(package)) as archive:
        return {"base.tar.gz": userland.read_bytes(), "taosd": archive.extractfile("bin/taosd").read(),
                "taosadapter": archive.extractfile("bin/taosadapter").read(), "libtaosnative.so": native}


BOOT = SETUP + """set -e
hostname xl-test
mkdir /ubuntu
tar -xzf /base.tar.gz -C /ubuntu
cd /ubuntu
for d in dev proc sys; do mount -o bind /$d $d; done
echo "127.0.0.1 localhost xl-test" >etc/hosts
mkdir -p var/lib/taos var/log/taos etc/taos tmp
mount -t tmpfs -o size=2G tmpfs var/lib/taos
mount -t tmpfs -o size=1280m tmpfs var/log/taos
cp /taos.cfg etc/taos/
mv /taosadapter.toml /taosadapter /taosd .
mv /libtaosnative.so usr/lib/x86_64-linux-gnu/
export TZ=UTC LANG=C.UTF-8 LC_ALL=C.UTF-8 GOMAXPROCS=2
ulimit -n 65536
echo Launching TDengine
chroot /ubuntu /taosd -c /etc/taos &
pid=$!
chroot /ubuntu /taosadapter -c /taosadapter.toml &
adapter=$!
while kill -0 $pid && kill -0 $adapter; do sleep 2; done
echo "Guest service stopped"
tail -n 8 var/log/taos/taosdlog.0 || true
poweroff -f
"""

CONFIG = """fqdn xl-test
firstEp xl-test:6030
dataDir /var/lib/taos
logDir /var/log/taos
timezone UTC
charset UTF-8
udf 0
monitor 0
telemetryReporting 0
supportVnodes 8
minimalDataDirGB 0.1
minimalLogDirGB 0.1
minimalTmpDirGB 0.1
"""

ADAPTER = """debug = false
taosConfigDir = "/etc/taos"
port = 6041
httpCodeServerError = false
[log]
level = "error"
[monitor]
disable = true
[uploadKeeper]
enable = false
[opentsdb]
enable = false
[influxdb]
enable = false
[prometheus]
enable = false
"""


def api(port, sql, database=""):
    url = f"http://127.0.0.1:{port}/rest/sql"
    if database:
        url += "/" + database
    # Only used with the fresh stock instance in the memory-only guest.
    auth = base64.b64encode(b"root:taosdata").decode("ascii")
    headers = {"Authorization": "Basic " + auth, "Content-Type": "text/plain"}
    req = urllib.request.Request(url, sql.encode(), headers)
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    with opener.open(req, timeout=60) as response:
        return json.load(response)


@contextmanager
def server(folder, qemu, boot, binaries):
    image = folder / "guest.img"
    try:
        initrd(folder, {"test-init": BOOT.encode(), "taos.cfg": CONFIG.encode(),
                        "taosadapter.toml": ADAPTER.encode(), **binaries}, boot)
        with start(folder, qemu, boot, 6041, 4096) as (proc, port):
            deadline = time.monotonic() + 420
            while True:
                if proc.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError(f"TDengine failed to start. Inspect {folder / 'serial.log'}")
                try:
                    data = api(port, "SELECT SERVER_VERSION()")
                    if data.get("code") == 0:
                        break
                except OSError:
                    pass
                time.sleep(1)
            if data["data"] != [[VERSION]]:
                raise ValueError("Wrong TDengine release")
            yield port
    finally:
        image.unlink(missing_ok=True)


WEST = "`west` VALUES (11, 2) (12, 3)"
EAST = "`east` (`ts`, `memo`) VALUES (13, '东')"
MULTI = f"INSERT INTO {WEST} {EAST}"
LOST = f"INSERT INTO {EAST} {WEST}"
FAULTS = [MULTI, LOST, "badjson", "truncated", "denied", "redirect", "meta", "rows", "width", "sqlerror", "code",
          "mime", "noack", "negative", "lost", "recovered"]


class BadResponse(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        name = self.rfile.read(int(self.headers["Content-Length"])).decode()
        if (self.headers.get("Authorization") != "Basic Zml4dHVyZTpmaXh0dXJl" or self.path != "/rest/sql/meters"):
            self.send_error(400)
            return
        self.server.seen.append(name)
        if name in ("lost", LOST):
            self.close_connection = True
            return
        data = {"code": 0, "column_meta": [["n", "INT", 4]], "data": [[42]], "rows": 1}
        if name == MULTI:
            data["column_meta"][0][0] = "affected_rows"
            data["data"] = [[3]]
        if name == "meta":
            data["column_meta"][0].pop()
        if name == "width":
            data["data"][0].append(None)
        if name == "rows":
            data["rows"] = 0
        if name == "sqlerror":
            data["code"] = 9731
        if name == "code":
            del data["code"]
        if name == "negative":
            data["column_meta"][0][0] = "affected_rows"
            data["data"] = [[-1]]
        raw = b"{" if name == "badjson" else json.dumps(data).encode()
        self.send_response({"denied": 403, "redirect": 307}.get(name, 200))
        if name == "redirect":
            self.send_header("Location", "/other")
        self.send_header("Content-Type", "text/plain" if name == "mime" else "application/json")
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


def exercise(work, package, args):
    qemu, guest = prepare_guest(work, args.vm.resolve(), args.seven.resolve())
    services = binaries(work.parent / "downloads", args.fetch)
    modes = []
    timestamp = int(time.time() // 3600) * 3600000
    EXPECTED["tdengine"]["examples/meters.xl"] = "4\n"

    def prepare(case, source):
        if source.name == "responses.xl":
            return [str(peer.server_address[1])]
        if source.name == "count.xl":
            return [str(port), "root", str(key), "xl_test", "seed"]
        if source.name == "meters.xl":
            def meters(mode):
                tables = [f"sample_{mode}_{place}" for place in ("west", "east")]
                for table in tables:
                    sql(f"CREATE TABLE xl_test.{table} (ts TIMESTAMP, watts INT, memo NCHAR(32))")
                return [str(port), "root", str(key), "xl_test", *tables, str(timestamp)]
            return meters
        if source.name == "service.xl":
            def arguments(mode):
                modes.append(mode)
                return [str(port), str(key), mode, str(timestamp)]
            return arguments
        return []

    def sql(statement):
        response = api(port, statement)
        if response.get("code") != 0:
            raise ValueError(f"TDengine fixture error {response.get('code')}")
        return response["data"]

    expected = [
        [timestamp, 10, 211.5, True, "入口 'data' \\图; +? #", 9007199254740993, "西'区", 1],
        [timestamp + 250, 40, 204.5, True, "aux", 8, "东", 2],
        [timestamp + 500, 20, 223.0, False, None, 80, "西'区", 1],
        [timestamp + 1000, 30, 229.5, True, "end", 90, "西'区", 1],
    ]
    with server(work, qemu, work, services) as port, faults() as peer:
        sql("CREATE DATABASE xl_test VGROUPS 1 BUFFER 16")
        sql("CREATE TABLE xl_test.seed (ts TIMESTAMP, watts INT)")
        sql(f"INSERT INTO xl_test.seed VALUES ({timestamp}, 10) ({timestamp + 1}, 20)")
        key = work / "fixture.key"
        try:
            key.write_text("taosdata", encoding="ascii")
            tests = verify(package, None, work, prepare=prepare)
        finally:
            key.unlink(missing_ok=True)
        samples = {"west": [[timestamp, 21, "西'站"], [timestamp + 100, 27, None]],
                   "east": [[timestamp + 50, 31, None], [timestamp + 150, 42, "东站"]]}
        for mode in modes:
            for place, points in samples.items():
                actual = sql(f"SELECT CAST(ts AS BIGINT), watts, memo FROM xl_test.sample_{mode}_{place} ORDER BY ts")
                if actual != points:
                    raise ValueError("Multi-table or named-column insert differs from reference")
            rows = sql(f"SELECT CAST(ts AS BIGINT), watts, voltage, ok, memo, total, room, zone "
                       f"FROM xl_test.meters_{mode} ORDER BY ts")
            if rows != expected:
                raise ValueError("Unexpected sensor values or tags")
    if modes != ["jit", "aot"] or peer.seen != FAULTS * 2:
        raise RuntimeError("Missing operations or automatic retry")
    return tests, {"version": VERSION, "url": URL, "sha256": DIGEST, "guest": guest,
                   "ubuntu": BASE_URL + BASE_FILE,
                   "checkedSampleRows": sum(map(len, samples.values())) * len(modes),
                   "binaries": {name: hashlib.sha256(data).hexdigest() for name, data in services.items()},
                   "checkedRows": len(expected) * len(modes), "scriptedRequestsPerMode": FAULTS}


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
        parser.error("Use Windows x64 for the pinned TDengine fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"tdengine-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_tdengine_extlib.py", "core_linux_guest.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "tdengine", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "Linux TDengine in RAM with local port forwarding and no host disks",
                   "supertables, tagged subtables, multi-row insert and independent Python time series readback",
                   "half-open ranges, per-window sums, tag grouping, nulls, BIGINT and invalid SQL",
                   "malformed and partial results, redirects, dropped acknowledgement without automatic retry"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"tdengine-{PLATFORM}-repeat-", dir=base))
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
