"""Check the xlang OTLP/HTTP client with an isolated OpenTelemetry Collector and a scripted HTTP peer."""
import argparse
from contextlib import ExitStack, contextmanager
import http.server
import json
import os
from pathlib import Path
import platform
import re
import shutil
import socket
import subprocess
import tarfile
import tempfile
import threading
import time

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, download, sha, tree, verify


BINDING = ROOT / "lib/bindings/opentelemetry"
VERSION = "0.141.0"
FILENAME = f"otelcol_{VERSION}_" + ("windows" if WINDOWS else "linux") + "_amd64.tar.gz"
URL = f"https://github.com/open-telemetry/opentelemetry-collector-releases/releases/download/v{VERSION}/{FILENAME}"
DIGEST = ("5477c4e53086784a905999116018bd53322ee85950ed1a8d151e328f555d151b" if WINDOWS else
          "1e9b61d243f03bd565f4c782e9c6e80f4a374df5095e611007ec4b21507235e5")


def build(work):
    package = work / "extlibs/opentelemetry"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def reference(work, fetch):
    path = work.parent / "downloads" / FILENAME
    download(path, URL, DIGEST, fetch)
    binary = work / ("otelcol.exe" if WINDOWS else "otelcol")
    with tarfile.open(path) as archive:
        item = archive.getmember(binary.name)
        if not item.isfile() or item.size > 256 << 20:
            raise ValueError("Unexpected Collector binary")
        with archive.extractfile(item) as src, binary.open("xb") as dest:
            shutil.copyfileobj(src, dest)
    binary.chmod(0o700)
    return binary



@contextmanager
def collector(binary, root):
    with socket.socket() as reservation:
        reservation.bind(("127.0.0.1", 0))
        port = reservation.getsockname()[1]
    signals = ("traces", "logs", "metrics")
    outputs = {signal: root / f"{signal}.jsonl" for signal in signals}
    config = {
        "receivers": {"otlp": {"protocols": {"http": {"endpoint": f"127.0.0.1:{port}"}}}},
        "exporters": {"file/" + key: {"path": path.as_posix(), "format": "json", "flush_interval": "100ms"}
                      for key, path in outputs.items()},
        "service": {
            "telemetry": {"metrics": {"level": "none", "readers": []}},
            "pipelines": {key: {"receivers": ["otlp"], "exporters": ["file/" + key]} for key in signals},
        },
    }
    (root / "collector.yaml").write_text(json.dumps(config, indent=2), encoding="utf-8")
    log = root / "collector.log"
    with log.open("wb") as out:
        proc = subprocess.Popen([binary, "--config=collector.yaml"], cwd=root, stdout=out, stderr=subprocess.STDOUT,
                                env=dict(os.environ, GOMAXPROCS="2"),
                                creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        try:
            until = time.monotonic() + 3600
            while time.monotonic() < until and proc.poll() is None:
                if "Everything is ready" in log.read_text(encoding="utf-8", errors="replace"):
                    yield port, outputs
                    return
                time.sleep(0.1)
            raise RuntimeError(f"Collector exited or timed out ({proc.poll()}), see {log}")
        finally:
            if proc.poll() is None:
                proc.terminate()
            try:
                proc.wait(timeout=15)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=10)


@contextmanager
def scripted_peer(mode):
    requests = []
    errors = []
    replies = [
        ("logs", 429, {"message": "slow down"}),
        ("logs", 503, {"message": "unavailable"}),
        ("logs", 200, {"partialSuccess": {"rejectedLogRecords": "1", "errorMessage": "dropped one"}}),
        ("logs", 400, {"message": "bad request"}),
        ("metrics", 200, {"partialSuccess": {"rejectedDataPoints": 0, "errorMessage": "deprecated"}}),
        ("traces", 200, b"invalid JSON"),
        ("traces", 200, []),
        ("traces", 200, {"partialSuccess": {"rejectedSpans": "3"}}),
        ("traces", 200, {"partialSuccess": {"rejectedSpans": -1}}),
        ("traces", 200, {}),
    ]

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *args):
            pass

        def do_POST(self):
            try:
                index = len(requests)
                signal, status, body = replies[index]
                if self.path != "/v1/" + signal or self.headers["Content-Type"] != "application/json":
                    raise ValueError("Unexpected request path or content type")
                length = int(self.headers["Content-Length"])
                if not 0 < length < 32768:
                    raise ValueError("Unexpected request length")
                data = self.rfile.read(length)
                if len(data) != length or ("retry-" + mode) not in json.dumps(json.loads(data)):
                    raise ValueError("Unexpected service or body")
                if (index in (1, 2) or index >= 6) and data != requests[-1]:
                    raise ValueError("The retained batch changed before retry")
                requests.append(data)
                encoded = body if isinstance(body, bytes) else json.dumps(body).encode()
                self.send_response(status)
                self.send_header("Content-Type", "Application/JSON; charset=utf-8")
                self.send_header("Connection", "close")
                if index == 0:
                    self.send_header("Retry-After", "2")
                if index == 9:
                    self.send_header("Transfer-Encoding", "chunked")
                    self.end_headers()
                    self.wfile.write(b"1\r\n{\r\n1\r\n}\r\n0\r\n\r\n")
                else:
                    self.send_header("Content-Length", str(len(encoded)))
                    self.end_headers()
                    self.wfile.write(encoded)
            except Exception as error:
                errors.append(error)
                self.close_connection = True

    with http.server.HTTPServer(("127.0.0.1", 0), Handler) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield server.server_port, requests
        finally:
            server.shutdown()
            thread.join(timeout=10)
        if errors:
            raise errors[0]
        if len(requests) != len(replies):
            raise ValueError(f"Expected {len(replies)} posts, received {len(requests)}")


def attributes(record):
    fields = record.get("attributes", [])
    values = {entry["key"]: entry["value"] for entry in fields}
    if len(fields) != len(values):
        raise ValueError("Duplicate attribute keys")
    return values


def expect(actual, expected):
    if actual != expected:
        raise ValueError(f"Expected {expected!r}, received {actual!r}")


def received(outputs):
    expected = {"traces": ("Spans", "spans", 4), "metrics": ("Metrics", "metrics", 2), "logs": ("Logs", "logRecords", 2)}
    result = {}
    for signal, (envelope, records, count) in expected.items():
        services = {}
        for line in outputs[signal].read_text(encoding="utf-8").splitlines():
            for resource in json.loads(line)["resource" + envelope]:
                fields = attributes(resource["resource"])
                name = fields["service.name"]["stringValue"]
                if name in services:
                    raise ValueError(f"Duplicate {signal} batch from {name}")
                scope, = resource["scope" + envelope]
                expect(scope["scope"]["name"], "checkout" if name.startswith("shop-") else "inventory")
                if name.startswith("shop-"):
                    expect(fields["deployment.environment.name"], {"stringValue": "test"})
                services[name] = scope[records]
        expect(len(services), count)
        result[signal] = services
    return result


def verify_mode(result, work, mode):
    service = "shop-" + mode
    child, order = result["traces"][service]
    remote, = result["traces"]["stock-" + mode]
    trace = "4bf92f3577b34da6a3ce929d0e0e4736"
    base = 1700000000123456789
    ids = set()
    for span, role, kind, start, stop, flags in (
        (order, "POST /orders", 2, 0, 9, 769), (child, "check stock", 3, 2, 8, 257),
        (remote, "read inventory", 2, 3, 5, 769)
    ):
        expect(span["name"], role)
        expect(span["kind"], kind)
        expect(span["traceId"], trace)
        expect(span["traceState"], "shop=tea")
        expect(span["flags"], flags)
        expect(span["startTimeUnixNano"], str(base + start))
        expect(span["endTimeUnixNano"], str(base + stop))
        if not re.fullmatch("[a-f0-9]{16}", span["spanId"]) or int(span["spanId"], 16) == 0:
            raise ValueError("Invalid span ID")
        ids.add(span["spanId"])
    expect(len(ids), 3)
    expect(order["parentSpanId"], "00f067aa0ba902b7")
    expect(child["parentSpanId"], order["spanId"])
    expect(remote["parentSpanId"], child["spanId"])
    expect((work / (mode + ".parent")).read_text(encoding="utf-8"), f"00-{trace}-{child['spanId']}-01")
    expect(order["status"]["code"], 1)
    expect(child["status"], {"code": 2, "message": "unavailable"})
    expect(attributes(order), {
        "http.request.method": {"stringValue": "POST"}, "order.id": {"intValue": "9007199254740993"},
        "confirmed": {"boolValue": True}, "price": {"doubleValue": 3.25}, "raw": {"bytesValue": "AP8="},
    })
    event, = order["events"]
    expect(event["name"], "validate")
    expect(event["timeUnixNano"], str(base + 1))
    expect(attributes(event)["region"], {"stringValue": "茶\"\n区"})
    failure, = child["events"]
    expect(failure["name"], "exception")
    expect(attributes(failure), {
        "exception.type": {"stringValue": "StockError"},
        "exception.message": {"stringValue": "out of stock"},
        "exception.stacktrace": {"stringValue": "line 1\nline 2"},
    })
    link, = child["links"]
    expect(link["spanId"], order["parentSpanId"])
    expect(link["traceId"], trace)
    expect(link["flags"], 769)
    log, = result["logs"][service]
    expect(log["traceId"], trace)
    expect(log["spanId"], child["spanId"])
    expect(log["severityNumber"], 17)
    expect(log["timeUnixNano"], str(base + 7))
    expect(log["body"]["stringValue"], "库存不足\0茶")
    expect(attributes(log)["region"], {"stringValue": "changed"})
    metrics = result["metrics"][service]
    expect(len(metrics), 3)
    for index, (kind, name, unit) in enumerate([("gauge", "temperature", "Cel"), ("sum", "orders", "{order}"),
                                                ("histogram", "duration", "s")]):
        metric = metrics[index]
        expect(metric["name"], "shop." + name)
        expect(metric["unit"], unit)
        value = metric[kind]
        point, = value["dataPoints"]
        expect(attributes(point)["region"], {"stringValue": "changed"})
        expect(point["timeUnixNano"], str(base + 10 + index))
        if kind != "gauge":
            expect(value["aggregationTemporality"], 2)
            expect(point["startTimeUnixNano"], str(base))
        if kind == "gauge":
            expect(point["asDouble"], -1.25)
        elif kind == "sum":
            expect(value["isMonotonic"], True)
            expect(point["asInt"], "9007199254740993")
        else:
            expect(point["count"], "4")
            expect(point["sum"], 1.85)
            expect(point["explicitBounds"], [0.1, 0.5])
            expect(point["bucketCounts"], ["1", "2", "1"])
            expect((point["min"], point["max"]), (0.1, 1.0))
    return {"mode": mode, "spans": 3, "links": 1, "events": 2, "logs": 1, "metrics": len(metrics),
            "downstreamParent": child["spanId"], "traceId": trace}


def exercise(work, package, binary):
    with collector(binary, work) as (port, outputs), ExitStack() as peers:
        print("Collector ready on loopback", flush=True)
        scripted = {}

        def prepare(case, source):
            def arguments(mode):
                if source.name == "responses.xl":
                    peer, requests = peers.enter_context(scripted_peer(mode))
                    scripted[mode] = requests
                    return [str(peer), mode]
                return [str(port), mode, str(work / (mode + ".parent"))]
            return arguments if source.name in ("collector.xl", "downstream.xl", "responses.xl") else []

        tests = verify(package, None, work, prepare=prepare)
        until = time.monotonic() + 20
        while time.monotonic() < until:
            if all(p.exists() and p.read_bytes().count(b"\n") >= (4 if signal == "traces" else 2)
                   for signal, p in outputs.items()):
                break
            time.sleep(0.1)
    collected = received(outputs)
    modes = [verify_mode(collected, work, mode) for mode in ("jit", "aot")]
    counts = {mode: len(requests) for mode, requests in scripted.items()}
    expect(counts, {"jit": 10, "aot": 10})
    return tests, modes, counts, {signal: sha(p) for signal, p in outputs.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Use an external work directory")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"opentelemetry-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    binary = reference(work, args.fetch)
    archive, package = build(work)
    tests, modes, counts, recordings = exercise(work, package, binary)
    report = {
        "name": "opentelemetry", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": {"collectorVersion": VERSION, "url": URL, "distributionSha256": DIGEST,
                      "collectorSha256": sha(binary), "signals": modes, "collectorFilesSha256": recordings,
                      "scriptedRequests": counts},
        "builders": {name: sha(ROOT / "tools" / name)
                     for name in ("check_opentelemetry_extlib.py", "check_ml_extlibs.py")},
        "checks": ["check", "JIT", "AOT", "OTLP HTTP JSON collector output, W3C cross-process parent and flags",
                   "typed attributes, events, links, correlated logs, gauge, cumulative sum and histogram",
                   "429/503 retry, permanent errors, partial rejection, malformed and chunked responses",
                   "parent-based sampling, ID and timestamp validation, bounded queues, lifecycle and legacy fixtures"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"opentelemetry-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical source archive in another directory")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
