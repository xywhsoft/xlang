"""Independent expected output and HTTP scrapes for the isolated Linux x64 guest."""
import hashlib
import json
import statistics

from check_prometheus_extlib import expected_samples


def arguments(source):
    return {"openmetrics.xl": " example.om", "recent.xl": " recent.prom",
            "scale.xl": " scale.prom", "scrape.xl": " scrape"}.get(source.name, "")


def number(value):
    return str(int(value)) if int(value) == value else str(value)


def snapshot(modern, changed):
    """Format the same numerical oracle used by the host's PromQL and Python readers."""
    values = expected_samples(changed)
    lines = []

    def family(name, kind, help_text):
        title = f"# HELP {name} {help_text}"
        types = f"# TYPE {name} {kind}"
        lines.extend([types, title] if modern else [title, types])

    def emit(name, labels=None, suffix=None):
        labels = labels or {}
        key = (name, *labels.values())
        if suffix:
            key += (suffix[1],)
            tag, value = suffix
            labels[tag] = value if isinstance(value, str) else str(value) if modern else number(value)
        if labels:
            name += "{" + ",".join(f"{k}={json.dumps(v, ensure_ascii=False)}" for k, v in labels.items()) + "}"
        lines.append(name + " " + number(values.pop(key)))

    family("xl_jobs" if modern else "xl_jobs_total", "counter", "Completed jobs.")
    emit("xl_jobs_total", {"queue": '茶"\\\n台', "result": "ok"})
    emit("xl_jobs_total", {"queue": "other", "result": "failed"})
    family("xl_temperature_celsius", "gauge", "Room temperature.")
    emit("xl_temperature_celsius")
    family("xl_latency_seconds", "histogram", "Process time.")
    for limit in (0.1, 0.25, 1.0, "+Inf"):
        emit("xl_latency_seconds_bucket", {"operation": "load"}, ("le", limit))
    emit("xl_latency_seconds_sum", {"operation": "load"})
    emit("xl_latency_seconds_count", {"operation": "load"})
    family("xl_payload_bytes", "summary", "Payload size.")
    emit("xl_payload_bytes_sum")
    emit("xl_payload_bytes_count")
    family("xl_recent_bytes", "summary", "Payload size by operation.")
    for q in (0.0, 0.5, 0.75, 1.0):
        emit("xl_recent_bytes", {"operation": "load"}, ("quantile", q))
    emit("xl_recent_bytes_sum", {"operation": "load"})
    emit("xl_recent_bytes_count", {"operation": "load"})
    if values:
        raise ValueError("Unused expected samples")
    if modern:
        lines.append("# EOF")
    return ("\n".join(lines) + "\n").encode()


def recent():
    lines, values = [], []
    for i in range(257):
        values.append((127 * i + 11) % 233)
        window = values[-31:]
        parts = statistics.quantiles(window, n=4, method="inclusive") if i else window * 3
        lines.extend(["# HELP response_bytes Response size.", "# TYPE response_bytes summary"])
        for j, value in enumerate([min(window), *parts, max(window)]):
            lines.append(f'response_bytes{{quantile="{number(j / 4)}"}} {number(value)}')
        lines.extend([f"response_bytes_sum {sum(values)}", f"response_bytes_count {i + 1}"])
    return ("\n".join(lines) + "\n").encode()


def inputs(files):
    oracle = {
        "expected-recent": recent(),
        "expected-scale": ("# HELP xl_work_total Work items.\n# TYPE xl_work_total counter\n" + "".join(
            f'xl_work_total{{worker="{i}"}} {i}.75\n' for i in range(10000))).encode(),
        "expected-example": ('# TYPE jobs counter\n# HELP jobs 已完成任务\njobs_total{queue="图片"} 3\n'
                             '# TYPE job_duration_seconds histogram\n# HELP job_duration_seconds 执行时间\n'
                             'job_duration_seconds_bucket{le="0.25"} 1\njob_duration_seconds_bucket{le="1.0"} 1\n'
                             'job_duration_seconds_bucket{le="+Inf"} 2\njob_duration_seconds_sum 1.75\n'
                             'job_duration_seconds_count 2\n# EOF\n').encode(),
    }
    for label, modern in (("classic", False), ("openmetrics", True)):
        for phase, changed in (("before", False), ("after", True)):
            oracle[f"{label}-{phase}"] = snapshot(modern, changed)
    files.update(oracle)
    return {"samplesPerScrape": 17, "quantilesCompared": 1285, "series": 10000,
            "expectedSha256": {key: hashlib.sha256(body).hexdigest() for key, body in oracle.items()}}


# The in-guest client has no access to any host network. Wait for the actual
# post-update bytes because the exporter can still be in accept() on the old state.
SCRAPE = r"""mkdir -p scrape/openmetrics || failed folder
/@BINARY@ scrape >current 2>&1 &
exporter=$!
for kind in classic openmetrics; do
    folder=scrape
    [ "$kind" = classic ] || folder=scrape/openmetrics
    i=0
    until [ -s "$folder/ports" ]; do
        i=$((i+1))
        kill -0 "$exporter" 2>/dev/null && [ "$i" -lt 40 ] || failed ports
        sleep 1
    done
    set -- $(cat "$folder/ports")
    [ "$#" -eq 2 ] || failed port-count
    url=http://127.0.0.1:$1/metrics
    wget -O limited "http://127.0.0.1:$2/metrics" 2>status && failed limit
    grep -q '503' status || failed unavailable
    for i in 1 2; do
        wget -q -O wire "$url" && cmp wire "/$kind-before" || failed before-$kind
    done
    touch "$folder/update"
    i=0
    until cmp -s wire "/$kind-after"; do
        i=$((i+1))
        [ "$i" -le 12 ] || failed update-$kind
        wget -q -O wire "$url" || failed request-$kind
        sleep 1
    done
    wget -q -O wire "$url" && cmp wire "/$kind-after" || failed after-$kind
    touch "$folder/stop"
done
wait "$exporter" || failed exporter"""


def command(binary, source):
    if source.name == "scrape.xl":
        return SCRAPE.replace("@BINARY@", binary)
    script = f"/{binary}{arguments(source)} >current 2>&1 || failed {binary}"
    if arguments(source):
        key = "example" if source.stem == "openmetrics" else source.stem
        script += f"\ncmp {arguments(source).strip()} /expected-{key} || failed {key}"
    return script
