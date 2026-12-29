"""Offline nsqd fixture for the x86-64 Linux RAM guest."""
import hashlib
import json
import tarfile

from check_ml_extlibs import download

DIST = "nsq-1.3.0.linux-amd64.go1.21.5"
URL = f"https://s3.amazonaws.com/bitly-downloads/nsq/{DIST}.tar.gz"
DIGEST = "eeeb62e003ca7c514b6cb6ef1bbe9d3754f14657ef276e3ebb54b5d57bd7988a"
# Messages, explicit requeues and expirations after a disconnected consumer.
SCENARIOS = {"delivery": (1, 0, 0), "jobs": (2, 0, 0), "limits": (1, 0, 0),
             "flow": (6, 1, 1), "window": (5, 1, 2)}

START = """mkdir -p /etc /tmp/nsq
echo '127.0.0.1 localhost' >/etc/hosts
ifconfig lo 127.0.0.1 up || failed loopback
/nsqd --version >current 2>&1 || failed version
grep -q 'nsqd v1.3.0 ' current || failed version
/nsqd --tcp-address=127.0.0.1:4150 --http-address=127.0.0.1:4151 --https-address= --broadcast-address=127.0.0.1 --data-path=/tmp/nsq --node-id=17 --msg-timeout=6s >broker.log 2>&1 &
broker=$!
i=0
until wget -q -O current http://127.0.0.1:4151/ping && grep -q OK current; do
    i=$((i+1))
    if [ "$i" -ge 40 ] || ! kill -0 "$broker" 2>/dev/null; then
        tail -n 15 broker.log >current
        failed broker
    fi
    sleep 1
done
"""

STOP = """wget -q -O stats 'http://127.0.0.1:4151/stats?format=json' || failed stats
kill -TERM "$broker" || failed stop
wait "$broker" || failed shutdown
echo BEGIN-NSQ-STATS
cat stats
echo
echo END-NSQ-STATS
"""


def broker(work, files, fetch):
    path = work.parent / "downloads" / (DIST + ".tar.gz")
    download(path, URL, DIGEST, fetch)
    with tarfile.open(path) as archive:
        item = archive.getmember(f"{DIST}/bin/nsqd")
        if not item.isfile() or item.size > 32 << 20:
            raise ValueError("Invalid nsqd binary")
        with archive.extractfile(item) as source:
            files["nsqd"] = source.read()
    return {"url": URL, "distributionSha256": DIGEST, "executableSha256": hashlib.sha256(files["nsqd"]).hexdigest(),
            "messageTimeoutMs": 6000, "excluded": ["wire.xl needs the independent Python wire peer"]}


def read_stats(log):
    lines = log.read_text(encoding="utf-8").splitlines()
    start, end = "BEGIN-NSQ-STATS", "END-NSQ-STATS"
    if lines.count(start) != 1 or lines.count(end) != 1 or lines.index(end) <= lines.index(start):
        raise ValueError("Missing or ambiguous nsqd statistics")
    topics = json.loads("\n".join(lines[lines.index(start) + 1:lines.index(end)]))["topics"]
    if len(topics) != len(SCENARIOS) or {t["topic_name"] for t in topics} != set(SCENARIOS):
        raise ValueError("Unexpected nsqd topics")
    result = {}
    for topic in topics:
        name = topic["topic_name"]
        count, requeued, expired = SCENARIOS[name]
        channel, = topic["channels"]
        keys = ("message_count", "requeue_count", "timeout_count", "depth", "in_flight_count", "deferred_count")
        values = [channel[k] for k in keys]
        if (topic["depth"] or topic["message_count"] != count or
                values != [count, requeued, expired, 0, 0, 0]):
            raise ValueError(f"Unexpected Linux nsqd stats for {name}: {values}")
        result[name] = dict(zip(keys, values))
    return dict(sorted(result.items()))
