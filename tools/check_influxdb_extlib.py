"""Exercise the InfluxDB client against a disposable InfluxDB OSS v2 server."""
import argparse
import csv
import io
from contextlib import contextmanager
from datetime import datetime, timedelta
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import platform
import random
import secrets
import shutil
import socket
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import urllib.parse
import urllib.request
import zipfile

from check_ml_extlibs import (EXPECTED, PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/influxdb"
VERSION = "2.7.12"
ARCHIVE = "influxdb2-" + VERSION + ("-windows.zip" if WINDOWS else "_linux_amd64.tar.gz")
URL = f"https://dl.influxdata.com/influxdb/releases/v{VERSION}/{ARCHIVE}"
DIGEST = ("adb952c67eaeea742d81899367ec95defa26b47a0fa99dc773ab4de822e9072d" if WINDOWS else
          "825641e678b4a0f6e2094293f326b472269f30c3d02a989bee8c37bfa706f8d7")
ORG = "xl org+dev"
BUCKET = "xl tests"


def build(work):
    package = work / "extlibs/influxdb"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


@contextmanager
def server(work, exe):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    args = [exe, f"--http-bind-address=127.0.0.1:{port}", "--reporting-disabled", "--no-tasks",
            "--ui-disabled", "--log-level=error", f"--bolt-path={work/'influxd.bolt'}",
            f"--sqlite-path={work/'influxd.sqlite'}", f"--engine-path={work/'engine'}"]
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("INFLUX")}
    env.update(HOME=str(work), USERPROFILE=str(work), GOMAXPROCS="2", NO_PROXY="127.0.0.1")
    with (work / "influxd.log").open("wb") as log:
        with subprocess.Popen(args, cwd=work, env=env, stdout=log, stderr=log) as proc:
            try:
                # Keep cold startup and service I/O separate from the short fault-injection cases.
                deadline = time.monotonic() + 1200
                last_status = "no health response"
                opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
                url = f"http://127.0.0.1:{port}"
                while True:
                    if proc.poll() is not None or time.monotonic() >= deadline:
                        # The package checker removes this directory even after failure.
                        # Report startup state here, before any test credentials exist.
                        status = f"exit {proc.returncode}" if proc.returncode is not None else "startup timed out"
                        raise RuntimeError(f"influxd {status}, {last_status}, bolt file: {(work / 'influxd.bolt').exists()}")
                    try:
                        with opener.open(url + "/health", timeout=10) as response:
                            health = json.load(response)
                        last_status = f"health: {health['status']}"
                        if health["status"] == "pass" and (work / "influxd.bolt").exists():
                            break
                    except OSError as exc:
                        last_status = type(exc).__name__
                    time.sleep(0.15)
                token = secrets.token_urlsafe(40)
                body = {"username": "fixture", "password": secrets.token_urlsafe(24),
                        "org": ORG, "bucket": BUCKET, "token": token}
                req = urllib.request.Request(url + "/api/v2/setup", json.dumps(body).encode(),
                                             {"Content-Type": "application/json"})
                with opener.open(req, timeout=180) as response:
                    if response.status != 201:
                        raise RuntimeError("InfluxDB setup failed")
                yield port, token
                if proc.poll() is not None:
                    raise RuntimeError("influxd stopped unexpectedly")
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=8)
                    except subprocess.TimeoutExpired:
                        proc.kill()


def api(port, token, text, write=False):
    params = {"org": ORG}
    if write:
        params.update(bucket=BUCKET, precision="ns")
    path = ("write" if write else "query") + "?" + urllib.parse.urlencode(params)
    data = text if write else json.dumps({"query": text, "type": "flux"})
    req = urllib.request.Request(f"http://127.0.0.1:{port}/api/v2/" + path, data.encode(), {
        "Authorization": "Token " + token, "Accept": "application/csv",
        "Content-Type": "text/plain" if write else "application/json"})
    with urllib.request.build_opener(urllib.request.ProxyHandler({})).open(req, timeout=180) as response:
        return response.read().decode("utf8")


FAULTS = ["limited", "wrong-type", "in-stream", "truncated", "broken", "ns", "us", "s", "recovered"]


class BadResponse(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        url = urllib.parse.urlsplit(self.path)
        params = urllib.parse.parse_qs(url.query)
        if self.headers["Authorization"] != "Token fixture" or params.get("org") != ["org +"]:
            self.send_error(400)
            return
        if url.path == "/api/v2/write" and params.get("bucket") == ["bucket &"] and body == b"probe n=1i 1":
            name = params["precision"][0]
            self.server.seen.append(name)
            if name == "ns":
                self.close_connection = True
                return
            self.send_response(204 if name == "s" else 200)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if url.path != "/api/v2/query":
            self.send_error(400)
            return
        name = json.loads(body)["query"]
        self.server.seen.append(name)
        raw = (b"#datatype,string,long,long\n#group,false,false,false\n#default,_result,,\n"
               b",result,table,_value\n,,0,42\n")
        if name == "in-stream":
            raw += b"\n#datatype,string,long\n,error,reference\n,failed,0\n"
        if name == "broken":
            raw += b',,0,"oops'
        self.send_response(429 if name == "limited" else 200)
        self.send_header("Content-Type", "text/html" if name == "wrong-type" else "text/csv")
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


def read_rows(port, token, query):
    rows = []
    header = None
    for row in csv.reader(io.StringIO(api(port, token, query)), strict=True):
        if not row:
            header = None
        elif header is None:
            if row[:3] != ["", "result", "table"]:
                raise ValueError("Unexpected Flux query response")
            header = row
        else:
            rows.append(dict(zip(header, row, strict=True)))
    return rows


def timestamp_samples(work):
    """Format seconds using datetime, keeping subsecond integers out of datetime's microsecond field."""
    rng = random.Random(20241203)
    values = [-(1 << 63), -(1 << 63) + 1, -1_000_000_001, -1, 0, 1, (1 << 63) - 2, (1 << 63) - 1]
    for i in range(1016):
        ns = rng.randrange(-(1 << 63), 1 << 63)
        scale = 10 ** (i % 10)
        values.append(ns // scale * scale)
    epoch = datetime(1970, 1, 1)
    lines = ["#datatype,string,long,dateTime:RFC3339,long,string", "#group,false,false,false,false,false",
             "#default,_result,,,,", ",result,table,_time,nanos,utc"]
    for i, ns in enumerate(values):
        seconds, fraction = divmod(ns, 10 ** 9)
        utc = epoch + timedelta(seconds=seconds)
        digits = f".{fraction:09d}".rstrip("0").rstrip(".")
        canonical = utc.isoformat() + digits + "Z"
        shift = [-1439, 1439, -330, 345, 0, 480, -60][i % 7]
        local = utc + timedelta(minutes=shift)
        sign = "-" if shift < 0 else "+"
        suffix = f"{sign}{abs(shift) // 60:02d}:{abs(shift) % 60:02d}"
        clock = local.isoformat() + (digits if i % 2 else f".{fraction:09d}") + suffix
        lines.append(f",,0,{clock},{ns},{canonical}")
    path = work / "timestamps.csv"
    path.write_bytes(("\n".join(lines) + "\n").encode("ascii"))
    return path, {"rows": len(values), "sha256": sha(path)}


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
    exe = next(f for f in folder.rglob("influxd.exe" if WINDOWS else "influxd") if f.is_file())
    server_hash = sha(exe)
    EXPECTED["influxdb"]["examples/counter.xl"] = "meter,site=泵房 pulses=18446744073709551615u 1704067210000000000\n"
    modes = []
    key = work / "fixture.key"
    stamps, time_reference = timestamp_samples(work)

    def prepare(case, source):
        if source.name == "time_rows.xl":
            return [str(stamps)]
        if source.name == "responses.xl":
            return [str(peer.server_address[1])]
        if source.name == "service.xl":
            def arguments(mode):
                modes.append(mode)
                api(port, token, f"seed,run={mode} value=9007199254740993i 1704067200000000001", write=True)
                api(port, token, f"seed_uint,run={mode} pulses={2**64 - 1}u 1704067210000000000", write=True)
                return [str(port), str(key), mode]
            return arguments
        return []

    with server(work, exe) as (port, token), faults() as peer:
        try:
            key.write_text(token, encoding="ascii")
            tests = verify(package, None, work, prepare=prepare, run_timeout=600)
        finally:
            key.unlink(missing_ok=True)
        source = f'from(bucket: "{BUCKET}") |> range('
        readings = read_rows(port, token, source + 'start: -1, stop: 1)')
        recent = read_rows(port, token, source + 'start: 1704067200, stop: 1704067201)')
        counters = read_rows(port, token, source + 'start: 1704067210, stop: 1704067211)')
    if peer.seen != FAULTS * 2 or modes != ["jit", "aot"]:
        raise ValueError(f"Unexpected request sequence: {peer.seen}, {modes}")
    expected = []
    for mode in modes:
        for stamp, values in [("1969-12-31T23:59:59.999999998Z", ("18", "false", "")),
                              ("1970-01-01T00:00:00Z", ("19.125", "true", '他说 "hi",a\\b'))]:
            for field, value in zip(("温度", "active", "note"), values, strict=True):
                expected.append((mode, "sensor, 温度", "1,2=3", stamp, field, value))
    actual = [(r["run"], r["_measurement"], r["site="], r["_time"], r["_field"], r["_value"]) for r in readings]
    if sorted(actual) != sorted(expected):
        raise ValueError(f"Unexpected time series: {actual}")
    if sorted((r["run"], r["_measurement"], r["_value"]) for r in recent) != [
            (mode, "seed", "9007199254740993") for mode in sorted(modes)]:
        raise ValueError("Selective deletion did not preserve the seeds")
    pulse_values = [0, 2**53 + 1, 2**63, 2**64 - 1]
    expected_counters = []
    for mode in modes:
        expected_counters.append((mode, "seed_uint", "pulses", "2024-01-01T00:00:10Z", str(2**64 - 1)))
        for i, value in enumerate(pulse_values, 1):
            expected_counters.append((mode, "meter", "pulses", f"2024-01-01T00:00:10.{i:09d}Z", str(value)))
    actual_counters = [(r["run"], r["_measurement"], r["_field"], r["_time"], r["_value"]) for r in counters]
    if sorted(actual_counters) != sorted(expected_counters):
        raise ValueError(f"Unsigned field readback mismatch: {actual_counters}")
    if sha(exe) != server_hash:
        raise RuntimeError("Server executable changed during verification")
    return tests, {"version": VERSION, "url": URL, "sha256": DIGEST, "serverSha256": server_hash,
                   "timestamps": time_reference,
                   "unsignedValues": [str(v) for v in pulse_values], "checkedUnsignedRows": len(counters),
                   "checkedFieldValues": len(readings), "retainedSeeds": len(recent),
                   "scriptedRequestsPerMode": FAULTS}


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
    work = Path(tempfile.mkdtemp(prefix=f"influxdb-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_influxdb_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args.fetch)
    report = {
        "name": "influxdb", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "isolated InfluxDB OSS v2, Python HTTP and CSV cross-check",
                   "typed batch, escaping, explicit epoch and negative time, exact large integer and nanoseconds",
                   "Flux RFC3339 timestamps from InfluxDB and 1024 offset timestamps vs integer UTC nanoseconds",
                   "unsignedLong through 2**64-1, Python-to-xlang and xlang-to-Python with nanosecond timestamps",
                   "Flux aggregation, multiple tables, selective deletion, authentication and query errors",
                   "streamed error, malformed CSV, truncated body, lost write reply without retry and recovery"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"influxdb-{PLATFORM}-repeat-", dir=base))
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
