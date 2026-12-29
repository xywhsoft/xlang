"""Verify the pure xlang registry with promtool and a real loopback Prometheus scrape."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager, nullcontext
import http.client
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.parse
import urllib.request
import zipfile

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify

BINDING = ROOT / "lib/bindings/prometheus"
VERSION = "3.13.7"
DIST = f"prometheus-{VERSION}." + ("windows" if WINDOWS else "linux") + "-amd64"
FILENAME = DIST + (".zip" if WINDOWS else ".tar.gz")
URL = f"https://github.com/prometheus/prometheus/releases/download/v{VERSION}/{FILENAME}"
DIGEST = ("425a8f6abe9c251f3534803b45db1af59bda57449e2c294df3250b78085546a8" if WINDOWS else
          "69b8fa6c5edd912da5f5ad1d8a89520c325cd859a0838b30bf98621e593dac89")


def build(work):
    package = work / "extlibs/prometheus"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def reference(work, fetch):
    path = work.parent / "downloads" / FILENAME
    if fetch and not path.is_file():
        path.parent.mkdir(exist_ok=True)
        tmp = work / FILENAME
        with urllib.request.urlopen(URL, timeout=120) as response, tmp.open("xb") as out:
            while block := response.read(1 << 20):
                if out.tell() + len(block) > 150 << 20:
                    raise ValueError("Prometheus download exceeds 150 MiB")
                out.write(block)
        if sha(tmp) != DIGEST:
            raise ValueError(f"Unexpected download from {URL}")
        if not path.exists():
            tmp.rename(path)
    if not path.is_file() or sha(path) != DIGEST:
        raise ValueError(f"Need {path} with SHA-256 {DIGEST} from {URL}")
    tools = []
    with (zipfile.ZipFile(path) if WINDOWS else tarfile.open(path)) as archive:
        for name in ("prometheus", "promtool"):
            binary = work / (name + ".exe" if WINDOWS else name)
            member = f"{DIST}/{binary.name}"
            source = archive.open(member) if WINDOWS else archive.extractfile(member)
            with source, binary.open("xb") as out:
                shutil.copyfileobj(source, out)
            binary.chmod(0o700)
            tools.append(binary)
    return tools


def reference_environment():
    # Bound the reference tools' parallelism on shared Windows build hosts.
    env = os.environ.copy()
    env.setdefault("GOMAXPROCS", "2")
    return env


@contextmanager
def prometheus_server(server, work):
    # Start the reference service before the exporter. Target discovery is local to this run.
    config = work / "prometheus.yml"
    config.write_text(
        "global:\n  scrape_interval: 3s\n  scrape_timeout: 2800ms\n"
        "scrape_configs:\n  - job_name: xlang\n    file_sd_configs:\n"
        "      - files: ['targets.json']\n        refresh_interval: 1s\n", encoding="utf-8")
    (work / "targets.json").write_text("[]", encoding="ascii")
    log = work / "prometheus.log"
    args = [server, "--config.file=prometheus.yml", "--web.listen-address=127.0.0.1:0",
            "--storage.tsdb.path=data", "--storage.tsdb.retention.time=1h"]
    with log.open("wb") as output:
        process = subprocess.Popen(args, cwd=work, stdout=output, stderr=subprocess.STDOUT, env=reference_environment(),
                                   creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        try:
            until = time.monotonic() + 3600
            while time.monotonic() < until and process.poll() is None:
                text = log.read_text(encoding="utf-8", errors="replace")
                match = re.search(r'address=127\.0\.0\.1:([1-9][0-9]*)', text)
                if match and "ready to receive web requests" in text:
                    port = int(match.group(1))
                    status, _, data = http_get(port, path="/api/v1/status/buildinfo")
                    if status != 200 or json.loads(data)["data"]["version"] != VERSION:
                        raise RuntimeError("Unexpected Prometheus build")
                    yield port
                    return
                time.sleep(0.2)
            # The temporary directory is removed on failure, so include the
            # useful log tail directly in the diagnostic.
            detail = log.read_text(encoding="utf-8", errors="replace")[-1500:]
            status = "startup timeout" if process.poll() is None else f"exit {process.returncode}"
            raise RuntimeError(f"Prometheus {status}: {detail or 'no log output'}")
        finally:
            if process.poll() is None:
                process.terminate()
            try:
                process.wait(timeout=15)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=10)


def set_target(work, items):
    tmp = work / "targets.tmp"
    tmp.write_text(json.dumps(items), encoding="ascii")
    tmp.replace(work / "targets.json")


def http_get(port, method="GET", path="/metrics"):
    client = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    try:
        client.request(method, path)
        response = client.getresponse()
        return response.status, dict(response.getheaders()), response.read()
    finally:
        client.close()


def query(port, expression):
    params = urllib.parse.urlencode({"query": expression})
    code, _, data = http_get(port, path="/api/v1/query?" + params)
    response = json.loads(data)
    if code != 200 or response["status"] != "success" or response["data"]["resultType"] != "vector":
        raise ValueError(response)
    return response["data"]["result"]


CLIENT_WHEEL = "prometheus_client-0.22.1-py3-none-any.whl"
CLIENT_DIGEST = "cca895342e308174341b2cbf99a56bef291fbc0ef7b9e5412a0f26d653ba7094"


def python_reader(path):
    if sha(path) != CLIENT_DIGEST:
        raise ValueError(f"Unexpected Python client: {path}")
    sys.path.insert(0, str(path))
    try:
        from prometheus_client import parser
        from prometheus_client.openmetrics import parser as openmetrics_parser
        if not all(Path(module.__file__).is_relative_to(path) for module in (parser, openmetrics_parser)):
            raise ValueError("Unverified client already imported")
        return parser.text_string_to_metric_families, openmetrics_parser.text_string_to_metric_families
    finally:
        sys.path.pop(0)


def client_snapshot(target, reader, changed):
    """Query the actual exporter directly, with no server or PromQL claims."""
    expected = expected_samples(changed)
    until = time.monotonic() + 65
    while time.monotonic() < until:
        code, headers, data = http_get(target)
        if code != 200 or int(headers["Content-Length"]) != len(data):
            raise ValueError("Unexpected metrics response")
        observed = {}
        for family in reader(data.decode("utf-8")):
            for sample in family.samples:
                metric = sample.labels
                if set(metric) - {"queue", "result", "operation", "le", "quantile"}:
                    raise ValueError(f"Unexpected labels: {metric}")
                key = sample_key(sample.name, metric)
                if key in observed:
                    raise ValueError(f"Duplicate series: {key}")
                observed[key] = sample.value
        if observed == expected:
            return {"samples": len(observed), "median": observed["xl_recent_bytes", "load", 0.5],
                    "upperQuartile": observed["xl_recent_bytes", "load", 0.75],
                    "sum": observed["xl_recent_bytes_sum", "load"],
                    "count": observed["xl_recent_bytes_count", "load"]}
        time.sleep(0.25)
    raise ValueError(f"Unexpected Python client readings: {observed!r}")


def sample_key(name, labels):
    key = (name,) + tuple(labels[k] for k in ("queue", "result", "operation") if k in labels)
    if "quantile" in labels:
        key += (float(labels["quantile"]),)
    if "le" in labels:
        le = labels["le"]
        key += ("+Inf" if le == "+Inf" else float(le),)
    return key


def expected_samples(changed):
    return {
        ("xl_jobs_total", "茶\"\\\n台", "ok"): 9 if changed else 5,
        ("xl_jobs_total", "other", "failed"): 2,
        ("xl_temperature_celsius",): 3.5 if changed else -1.125,
        ("xl_latency_seconds_bucket", "load", 0.1): 1,
        ("xl_latency_seconds_bucket", "load", 0.25): 3 if changed else 2,
        ("xl_latency_seconds_bucket", "load", 1.0): 4 if changed else 3,
        ("xl_latency_seconds_bucket", "load", "+Inf"): 5 if changed else 4,
        ("xl_latency_seconds_count", "load"): 5 if changed else 4,
        ("xl_latency_seconds_sum", "load"): 3.1 if changed else 2.85,
        ("xl_payload_bytes_count",): 2,
        ("xl_payload_bytes_sum",): 50,
        ("xl_recent_bytes", "load", 0.0): 1,
        ("xl_recent_bytes", "load", 0.5): 5.5 if changed else 3,
        ("xl_recent_bytes", "load", 0.75): 10.5 if changed else 5.25,
        ("xl_recent_bytes", "load", 1.0): 15 if changed else 9,
        ("xl_recent_bytes_count", "load"): 6 if changed else 5,
        ("xl_recent_bytes_sum", "load"): 131 if changed else 116,
    }


def snapshot(port, mode, changed):
    scope = 'job="xlang",mode="' + mode + '"'
    expected = expected_samples(changed)
    expected[("up",)] = 1
    until = time.monotonic() + 65
    while time.monotonic() < until:
        observed = {}
        for item in query(port, '{' + scope + ',__name__=~"xl_.*|up"}'):
            metric = item["metric"]
            key = sample_key(metric["__name__"], metric)
            if key in observed:
                raise ValueError(f"Duplicate series: {key}")
            observed[key] = float(item["value"][1])
        if observed == expected:
            break
        time.sleep(0.2)
    else:
        raise ValueError(f"Unexpected Prometheus samples: {observed!r}")
    totals = {}
    for expression, want in (("sum(xl_jobs_total)", 11 if changed else 7),
                             ('xl_recent_bytes{quantile="0.5"}', 5.5 if changed else 3),
                             ("histogram_quantile(0.5,xl_latency_seconds_bucket)", 0.2125 if changed else 0.25)):
        selection = expression.replace("xl_jobs_total", "xl_jobs_total{" + scope + "}")
        selection = selection.replace("xl_latency_seconds_bucket", "xl_latency_seconds_bucket{" + scope + "}")
        selection = selection.replace("xl_recent_bytes{", "xl_recent_bytes{" + scope + ",")
        row, = query(port, selection)
        value = float(row["value"][1])
        if not math.isclose(value, want, rel_tol=1e-12):
            raise ValueError(f"{expression}: {value} != {want}")
        totals[expression] = value
    return {"samplesIncludingUp": len(observed), "queries": totals}


def scrape(folder, port, work, reader, *, modern=False):
    mode = folder.parent.name + "-openmetrics" if modern else folder.name
    mime = ("application/openmetrics-text; version=1.0.0; charset=utf-8" if modern
            else "text/plain; version=0.0.4; charset=utf-8")
    ready = folder / "ports"
    until = time.monotonic() + 120
    while not ready.exists():
        if time.monotonic() >= until:
            raise TimeoutError(f"Exporter did not start: {folder}")
        time.sleep(0.05)
    target, limited = map(int, ready.read_text(encoding="ascii").split())
    try:
        if http_get(limited)[0] != 503:
            raise ValueError("Missing response size limit")
        code, headers, payload = http_get(target)
        if code != 200 or headers["Content-Type"] != mime:
            raise ValueError(headers)
        if payload.endswith(b"# EOF\n") != modern or payload.count(b"# EOF\n") != int(modern):
            raise ValueError("Incorrect OpenMetrics termination")
        if not payload.endswith(b"\n") or int(headers["Content-Length"]) != len(payload):
            raise ValueError("Incorrect exposition framing")
        dump = folder / "metrics.prom"
        dump.write_bytes(payload)
        status, head, empty = http_get(target, "HEAD", "/metrics?test=1")
        if status != 200 or head["Content-Type"] != mime or head["Content-Length"] != headers["Content-Length"] or empty:
            raise ValueError("Unexpected HEAD response")
        if http_get(target, path="/other")[0] != 404 or http_get(target, "POST")[0] != 405:
            raise ValueError("Did not reject an unsupported request")
        if reader is not None:
            first = client_snapshot(target, reader, False)
            (folder / "update").touch()
            second = client_snapshot(target, reader, True)
            return {"mode": mode, "metricsSha256": sha(dump), "before": first, "after": second}
        set_target(work, [{"targets": [f"127.0.0.1:{target}"], "labels": {"mode": mode}}])
        first = snapshot(port, mode, False)
        (folder / "update").touch()
        second = snapshot(port, mode, True)
        return {"mode": mode, "metricsSha256": sha(dump), "before": first, "after": second}
    finally:
        (folder / "stop").touch()
        if reader is None:
            set_target(work, [])


def check_scale(path):
    lines = path.read_text(encoding="ascii").splitlines()
    expected = {f'xl_work_total{{worker="{i}"}} {i}.75' for i in range(10000)}
    if len(lines) != 10002 or set(lines[2:]) != expected:
        raise ValueError(f"Inconsistent samples in {path}")
    return {"series": len(expected), "updates": 30000, "sha256": sha(path)}


def check_windows(path):
    """Read every scrape, including a partial window and repeated wraparound."""
    lines = iter(path.read_text(encoding="utf-8").splitlines())
    values = []
    for i in range(257):
        values.append((i * 127 + 11) % 233)
        window = values[-31:]
        if next(lines) != "# HELP response_bytes Response size." or next(lines) != "# TYPE response_bytes summary":
            raise ValueError("Missing summary metadata")
        quartiles = statistics.quantiles(window, n=4, method="inclusive") if i else window * 3
        wanted = [min(window), *quartiles, max(window)]
        for j, value in enumerate(wanted):
            match = re.fullmatch(r'response_bytes\{quantile="([^"]+)"} (\S+)', next(lines))
            if not match or float(match[1]) != j / 4 or float(match[2]) != value:
                raise ValueError(f"Wrong summary quantile at observation {i + 1}, quartile {j}")
        if next(lines) != f"response_bytes_sum {sum(values)}" or next(lines) != f"response_bytes_count {i + 1}":
            raise ValueError("Count or sum expired with the window")
    if next(lines, None) is not None:
        raise ValueError("Unexpected summary rows")
    return {"observations": len(values), "quantilesChecked": 5 * len(values), "window": 31, "sha256": sha(path)}


def exercise(work, package, server, tool, reader):
    jobs = []
    dumps = []
    large = {}
    windows = {}
    examples = {}

    def prepare(case, script):
        def start(mode):
            folder = case / mode
            folder.mkdir()
            if script.name == "openmetrics.xl":
                examples[mode] = folder / "example.om"
                return [str(examples[mode])]
            if script.name == "recent.xl":
                windows[mode] = folder / "recent.prom"
                return [str(windows[mode])]
            if script.name == "scale.xl":
                large[mode] = folder / "large.prom"
                return [str(large[mode])]
            dumps.append(folder / "metrics.prom")
            modern = folder / "openmetrics"
            modern.mkdir()
            plain_reader, modern_reader = reader or (None, None)
            jobs.append(pool.submit(scrape, folder, port, work, plain_reader))
            jobs.append(pool.submit(scrape, modern, port, work, modern_reader, modern=True))
            return [str(folder)]

        return start if script.name in ("scrape.xl", "scale.xl", "recent.xl", "openmetrics.xl") else []

    service = prometheus_server(server, work) if server else nullcontext()
    with service as port, ThreadPoolExecutor(max_workers=1) as pool:
        try:
            tests = verify(package, None, work, prepare=prepare, run_timeout=480)
        finally:
            snapshots = [job.result(timeout=240) for job in jobs]
    expected = ("# TYPE jobs counter\n# HELP jobs 已完成任务\n"
                'jobs_total{queue="图片"} 3\n'
                "# TYPE job_duration_seconds histogram\n# HELP job_duration_seconds 执行时间\n"
                'job_duration_seconds_bucket{le="0.25"} 1\njob_duration_seconds_bucket{le="1.0"} 1\n'
                'job_duration_seconds_bucket{le="+Inf"} 2\njob_duration_seconds_sum 1.75\n'
                "job_duration_seconds_count 2\n# EOF\n")
    if any(examples[mode].read_bytes() != expected.encode("utf-8") for mode in ("jit", "aot")):
        raise ValueError("Unexpected OpenMetrics example bytes")
    if [item["mode"] for item in snapshots] != ["jit", "jit-openmetrics", "aot", "aot-openmetrics"] or set(large) != {"jit", "aot"}:
        raise ValueError("Missing live tests or scale fixtures")
    for classic, modern in (snapshots[:2], snapshots[2:]):
        if any(classic[phase] != modern[phase] for phase in ("before", "after")):
            raise ValueError("Prometheus and OpenMetrics samples differ")
    for jit, aot in zip(snapshots[:2], snapshots[2:]):
        if jit["metricsSha256"] != aot["metricsSha256"]:
            raise ValueError("JIT and AOT metrics differ")
    if tool is not None:
        # The two responses are byte-identical. Lint the actual HTTP body once.
        check = subprocess.run([tool, "check", "metrics"], cwd=work, input=dumps[0].read_bytes(),
                               capture_output=True, timeout=3600, env=reference_environment())
        if check.returncode:
            raise ValueError(check.stderr.decode("utf-8", "replace"))
    scale = {mode: check_scale(path) for mode, path in large.items()}
    quantiles = {mode: check_windows(windows[mode]) for mode in ("jit", "aot")}
    if quantiles["jit"] != quantiles["aot"]:
        raise ValueError("Window summaries differ between runtimes")
    return tests, snapshots, scale, quantiles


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
    work = Path(tempfile.mkdtemp(prefix=f"prometheus-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    # The isolated package store copies only explicitly supplied --input files.
    # Never switch readers because a service check failed.
    wheel = base / "downloads" / CLIENT_WHEEL
    if wheel.is_file() and not args.fetch and not (base / "downloads" / FILENAME).exists():
        reader = python_reader(wheel)
        server = tool = None
        print("Using the supplied Python client for direct HTTP scrapes (no PromQL)", flush=True)
        inputs = {"client": CLIENT_WHEEL, "sha256": CLIENT_DIGEST, "promQL": False, "promtool": False}
        checks = ["direct HTTP scrapes with the Python Prometheus client before and after eviction"]
    else:
        reader = None
        server, tool = reference(work, args.fetch)
        inputs = {"version": VERSION, "url": URL, "distributionSha256": DIGEST, "promQL": True,
                  "prometheusSha256": sha(server), "promtoolSha256": sha(tool)}
        checks = ["promtool check metrics on classic exposition", "real Prometheus scrapes and PromQL queries"]
    archive, package = build(work)
    tests, snapshots, scale, quantiles = exercise(work, package, server, tool, reader)
    report = {
        "name": "prometheus", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": {**inputs, "scrapes": snapshots, "scale": scale, "quantiles": quantiles},
        "builders": {name: sha(ROOT / "tools" / name)
                     for name in ("check_prometheus_extlib.py", "check_ml_extlibs.py")},
        "checks": ["check", "JIT", "AOT", *checks,
                   "Prometheus 0.0.4 and OpenMetrics 1.0.0 before and after updates, HEAD, MIME type, EOF and name conflicts",
                   "GET, HEAD, 404, 405, 503, label escaping and collisions, series limits, sum and bucket edges",
                   "257 count windows vs Python quartiles, median and cumulative sum/count before and after eviction",
                   "10000 distinct labeled counters, two lookups and three updates per series"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"prometheus-{PLATFORM}-repeat-", dir=base))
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
