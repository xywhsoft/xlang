"""Run upstream Redis client C tests on the XRT embedded in xl and standalone AOT."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

from check_xhttp_native import ENGINE_NAMES
from check_xjwt import binary_imports, run, sha256
from check_xredis import HOST, PACKAGE, lock_inputs
from inventory_xrt_extlibs import BASELINE
from snapshot_xrt_extlibs import git, read_blobs
from stage_xjwt_dynamic import write_text, xrt_imports


CASES = {
    "test_cluster_client": ("managed Cluster client: automatic bootstrap, bounded asynchronous calls, MOVED refresh, "
                            "ephemeral ASK, queue deadlines, quotas, cancellation, recovery, producers, OOM and retained outcomes"),
    "test_cluster_sync": ("synchronous Cluster: cold/default/zero calls, full metadata refusals, both Engine worker guards, "
                          "MOVED/ASK, timeout/close, owned outcomes, alias bounds, allocation faults, concurrent callers "
                          "and exact deadlines/wait failure"),
    "test_cluster_refresh": ("Cluster refresh: real metadata queries, coalesced futures, immutable generations, "
                             "invalidation epochs, deadlines/close, seed failover and OOM"),
    "test_cluster_nodes": ("bounded Cluster node pools: lazy/coalesced setup, per-hit authority, quotas, physical "
                           "retirement, no hot allocations, OOM and retained outcomes"),
    "test_cluster_topology": ("Cluster slots/redirects/SHARDS/SLOTS: binary oracle, complete slot table, fragments, "
                              "limits, ownership, aliases, OOM and concurrent snapshots"),
    "test_cluster_route": ("Cluster routes: copied input, automatic MOVED/ASK, original deadlines, bounded policy/waits, "
                           "no uncertain replay, OOM and retained outcomes"),
    "test_sentinel": "Sentinel discovery tests passed",
    "test_sentinel_pool": "Sentinel pool tests passed",
    "test_sentinel_events": "Sentinel event listener tests passed",
    "test_tracking": ("tracking: exact receive order, copied binary configuration, typed invalidation/flush/redirection, "
                      "aliases, deadlines, cancellation, zero-allocation reads and OOM"),
    "test_caching": ("caching: adjacent binary groups, explicit control/query outcomes, two "
                     "workers/reentry, cancellation/deadline drain, immutable retained results and concurrent producers"),
    "test_role": ("ROLE: complete shapes, decimals, limits, streams/attributes, all fragments, "
                  "binary ownership, aliases, quota/zero-heap and concurrent cursors"),
    "test_role_client": ("role-client: all identities, setup modes/factories, barriers, partial "
                         "TLS, typed/redacted failures and physical cleanup"),
    "test_subscription_session": ("automatic subscription session: worker factories, shared attempt deadline, bounded "
                                  "backoff, live diffs, generations, native receive, fatal/retry/close/OOM and independent lifetimes"),
    "test_subscriptions": ("desired subscriptions: atomic versioned sets, shared immutable names, snapshot lifetime/OOM, "
                           "bounded multi-generation replay, stale/cancel/timeout/error/limit and creation rollback"),
    "test_subscriber": ("subscriber native: pipelined ACK correlation, binary/duplicate/empty names, separate counts, "
                        "unordered unsubscribe-all, messages, late cancel/timeout, malformed ACKs, server error, "
                        "overflow/lifetime and constructor/owner OOM rollback"),
    "test_subscriber_notify": ("subscriber notifications: shared epochs, batch FIFO, cancelable private waits, "
                               "owner callbacks/rearm, close/retained queues, allocation-prefix rollback and streaming"),
    "test_pubsub": ("Pub/Sub wire: all ACK/message families, binary/empty/null/counts, contextual PONG, "
                    "exact atomic commands, fragmentation, attributes, aliases and zero-heap ownership"),
    "test_pool_connect": ("automatic pools: bounded setup/refill, jittered retry, hard deadlines, "
                          "no replay and physical close/context barrier"),
    "test_pool_shared_connect": ("shared reconnect: bounded attempts/readiness, physical generations, "
                                 "no replay, stopped drain, OOM and concurrent recovery"),
    "test_pool": "xredis pool: exclusive FIFO leases; native requests; aggregate physical quota; bounded abandonment and retained metadata",
    "test_pool_shared": "xredis shared pool: native pipelining, bounded selection, physical quotas, stops, OOM, producers and lifetime",
    "test_pool_asking": ("leased ASKING: adjacent groups, explicit execution/control errors, binary ownership, "
                         "cancellation/deadline drain/reuse, OOM, worker reentry and producers"),
    "test_pool_shared_asking": ("shared ASKING: native adjacent groups, shared FIFO/stops/quotas, explicit outcomes, "
                                "OOM, producers and lifetime"),
    "test_pool_sessions": ("pooled transactions/WATCH: direct native outcomes; sealed lease; nested physical barrier; "
                           "quota-preserving cleanup and no dirty handoff"),
    "test_tls_auth": ("TLS authentication: retained signer/configs before DNS; three factories; "
                      "binary pipeline; no-request policy; faults/quota/close/lifetimes"),
    "test_tls_host": "16 Redis DNS/IPv4/IPv6/long-host cases, wire SNI, pinned identity, explicit overrides and quiet inference",
    "test_transaction": ("atomic transactions: staged MULTI/QUEUED/EXEC/DISCARD; exclusive FIFO; "
                         "typed uncertainty; TLS; failure/cancel/quota/lifetimes"),
    "test_watch": ("WATCH: exclusive ready/idle claim; binary reads; sealed commit; conflict/queue/runtime errors; "
                   "abort/deadline/cleanup/physical retirement"),
    "test_tls": ("TLS: fixture/numeric/host/fallback/partial init/binary pipeline/cancel/deadline/"
                 "close/verification/limits/OOM/lifetime"),
    "test_client": "client: TCP/async/sync/pipeline/binary/push/deadline/cancel/tombstone/grace/close",
    "test_client_init": "managed setup: HELLO3/AUTH/ACL/name/database/RESP2/fallback/READONLY/barrier/deadline/OOM/close/reentry",
    "test_dial": "Dial: host snapshot/async DNS/address fallback/init/deadline/cancel/close/limits/OOM/late resolver lifetime",
}
TESTS = "extlibs/xredis/tests"
HEADER = "single/extlibs/xredis.h"
POOL_HEADERS = {
    "pool_connect_peer.h": {"test_pool_connect", "test_pool_shared_connect", "test_cluster_nodes", "test_cluster_refresh", "test_cluster_client", "test_cluster_sync"},
    "pool_peer.h": {"test_pool", "test_pool_shared", "test_cluster_route", "test_cluster_nodes", "test_cluster_refresh", "test_cluster_client", "test_cluster_sync"},
    "pool_asking_peer.h": {"test_pool_asking", "test_pool_shared_asking"},
    "pool_sessions_peer.h": {"test_pool_sessions"},
}
SCOPED_HEADERS = {
    "tests/support/cluster_client_peer.h": {"test_cluster_client", "test_cluster_sync"},
    "examples/cluster_client/replica_policy.h": {"test_cluster_client"},
    "tests/support/cluster_refresh_peer.h": {"test_cluster_refresh", "test_cluster_client", "test_cluster_sync"},
    "tests/support/cluster_nodes_peer.h": {"test_cluster_nodes", "test_cluster_refresh", "test_cluster_client", "test_cluster_sync"},
    "tests/support/cluster_topology_fixture.h": {"test_cluster_topology", "test_cluster_route"},
    "tests/support/cluster_route_peer.h": {"test_cluster_route", "test_cluster_nodes", "test_cluster_refresh", "test_cluster_client", "test_cluster_sync"},
    "tests/support/sentinel_peer.h": {"test_sentinel"},
    "examples/sentinel/replica_policy.h": {"test_sentinel"},
    "src/internal/sentinel_config.h": {"test_sentinel", "test_sentinel_pool"},
    "tests/support/sentinel_pool_peer.h": {"test_sentinel_pool", "test_sentinel_events"},
    "tests/support/sentinel_events_peer.h": {"test_sentinel_events"},
}
GUARDS = {f"if defined(XREDIS_FEATURE_XREDIS_{name})" for name in
          ("CLIENT", "DIAL", "TRANSACTION", "WATCH", "TLS", "TLS_AUTH", "POOL", "POOL_SHARED",
           "POOL_ASKING", "POOL_SHARED_ASKING", "POOL_TRANSACTION", "POOL_WATCH",
           "POOL_CONNECT", "POOL_SHARED_CONNECT", "PUBSUB", "SUBSCRIBER", "SUBSCRIBER_NOTIFY", "SUBSCRIPTIONS",
           "SUBSCRIPTION_SESSION", "TRACKING", "ROLE", "ROLE_CLIENT", "SENTINEL", "SENTINEL_POOL", "SENTINEL_EVENTS",
           "CLUSTER_TOPOLOGY", "CLUSTER_ROUTE", "CLUSTER_NODES", "CLUSTER_REFRESH", "CLUSTER_CLIENT", "CLUSTER_CLIENT_SYNC")}
PUBLIC = r"xredis(?:Client|Watch|Pool|Lease|SharedPool|PubSub|Subscriber|Subscriptions|SubscriptionSnapshot|SubscriptionReplay|SubscriptionSession|Role|Tracking|Sentinel|Cluster)[A-Z]\w+"
INFERENCE = "tests/fixtures/tls_host_inference.h"
FIXTURES = ("tests/fixtures/tls_server.h", "tests/fixtures/tls_identity_legacy.h",
            "tests/fixtures/x509_legacy_cert.h", f"{TESTS}/support/tls_peer.h", "include/xrt/core.h")
MODULES = ("CORE", "ATOMIC", "NUMBER_FLOAT", "NUMBER_INTEGER", "FUTURE", "NET_TCP_DIAL", "THREAD",
           "TLS_STREAM", "TLS_CLIENT_RESUME", "TLS_RECORD_AES", "TLS_RECORD_CHACHA", "TLS_SCHEDULE_SHA256",
           "TLS_SCHEDULE_SHA384", "TLS_KEY_EXCHANGE_X25519", "TLS_KEY_EXCHANGE_P256", "TLS_KEY_EXCHANGE_P384",
           "TLS_CLIENT_AUTH", "TLS_IDENTITY_RSA", "MEMORY_STATS", "HASH64")
PREAMBLE = "".join(f"#define XRT_MODULE_{name}\n" for name in MODULES) + """\
#include <xrt.h>
#define XREDIS_MODULE_XREDIS_DIAL
#define XREDIS_MODULE_XREDIS_WATCH
#define XREDIS_MODULE_XREDIS_TLS_AUTH
#define XREDIS_MODULE_XREDIS_POOL_WATCH
#define XREDIS_MODULE_XREDIS_POOL_TRANSACTION
#define XREDIS_MODULE_XREDIS_POOL_SHARED_ASKING
#define XREDIS_MODULE_XREDIS_POOL_SHARED_CONNECT
#define XREDIS_MODULE_XREDIS_SUBSCRIBER_NOTIFY
#define XREDIS_MODULE_XREDIS_SUBSCRIPTION_SESSION
#define XREDIS_MODULE_XREDIS_TRACKING
#define XREDIS_MODULE_XREDIS_ROLE_CLIENT
#define XREDIS_MODULE_XREDIS_SENTINEL_EVENTS
#define XREDIS_MODULE_XREDIS_CLUSTER_NODES
#define XREDIS_MODULE_XREDIS_CLUSTER_REFRESH
#define XREDIS_MODULE_XREDIS_CLUSTER_CLIENT_SYNC
#include <xredis.h>
"""
IMPLEMENTATION = """\
#define XREDIS_IMPLEMENTATION
#include <xredis.h>
#undef XREDIS_IMPLEMENTATION
"""
# poolProfileBoundaries holds two eight-peer fixtures, each peer has a
# 64 KiB pending buffer. The Windows AOT main stack reserves just 1 MiB.
REFRESH_DRIVER = """\
int xredisHostTest(void)
{
    int status = upstreamRefreshTest();
    if (status) return status;
    rffixture* fixture = rfStart(3);
    xredisclusterrefreshconfig config;
    testRequire(xredisClusterRefreshConfigInit(&config), "refresh config");
    rfCreate(fixture, 1, &config);
    xfuture* future = rfBegin(fixture, false);
    const xredisclusterrefreshresult* result = rfDrive(fixture, future);
    xredisclustermap* map = result->Map;
    testRequire(result->Published && map && xredisClusterMapRetain(map), "retain published map");
    xrtFutureDestroy(future);
    rfStop(fixture);
    testRequire(frMap(map).Generation == 1, "retained map outlives result and coordinator");
    xredisClusterMapRelease(map);
    return 0;
}
"""


POOL_DRIVER = """\
static int32 runPoolTest(ptr data)
{
    (void)data;
    int status = upstreamPoolTest();
    if (status) return status;
    /* The upstream tests exercise LeaseRetain but never PoolRetain. */
    redispoolpeer peer;
    redisPoolPeerStart(&peer, 1);
    xredispool* pool = poolFixtureCreate(&peer, NULL);
    testRequire(xredisPoolRetain(pool), "retain pool across original reference release");
    xredisPoolRelease(pool);
    poolFixtureStop(&peer, pool);
    return 0;
}
int xredisHostTest(void)
{
    xthread* thread = xrtThreadCreate(runPoolTest, NULL, 8u * 1024u * 1024u);
    if (!thread) return -1;
    int status = xrtThreadWait(thread) == XWAIT_OK ? xrtThreadExitCode(thread) : -1;
    xrtThreadDestroy(thread);
    return status;
}
"""
# The upstream model observes snapshot info but only retains internally.
# Exercise the three public calls directly in the separate consumer too.
SUBSCRIPTIONS_DRIVER = """\
int xredisHostTest(void)
{
    xredissubscriptions* store = subscriptionsStore();
    testRequire(xredisSubscriptionsRetain(store), "retain desired set");
    xredisSubscriptionsRelease(store);
    xbytesview channel = XRT_BYTES_LITERAL("weather");
    uint64 revision = subscriptionsEdit(store, XREDIS_PUBSUB_CMD_SUBSCRIBE, &channel, 1);
    xredissubscriptionsinfo info = {0};
    info.Size = sizeof(info);
    testRequire(xredisSubscriptionsInfo(store, &info) && info.Revision == revision &&
        info.Entries == 1 && info.NameBytes == channel.Size && !info.Preparing, "retained set info");
    xredissubscriptionsnapshot* snapshot = NULL;
    testRequire(xredisSubscriptionsSnapshot(store, &snapshot) &&
        xredisSubscriptionSnapshotRetain(snapshot), "retain desired snapshot");
    xredisSubscriptionSnapshotRelease(snapshot);
    xredisSubscriptionsRelease(store);
    testRequire(subscriptionsHas(snapshot, XREDIS_PUBSUB_CMD_SUBSCRIBE, channel), "independent snapshot");
    xredisSubscriptionSnapshotRelease(snapshot);
    return upstreamSubscriptionsTest();
}
"""
ENTRY = """\
extern "xredisHostTest" @no_raise func test() as c_int
func main(...) as int
    assert test() == 0
    println("xredis host done")
    return 0
end
"""


def materialize(xrt, ref, out):
    paths = [*FIXTURES, INFERENCE, "tests/test.h", f"{TESTS}/test.h", f"{TESTS}/support/client_peer.h",
             f"{TESTS}/support/client_init_peer.h", f"{TESTS}/support/dial_peer.h",
             f"{TESTS}/support/transaction_peer.h", f"{TESTS}/support/watch_peer.h",
             *(f"{TESTS}/support/{name}" for name in POOL_HEADERS),
             *(f"extlibs/xredis/{name}" for name in SCOPED_HEADERS),
             f"{TESTS}/support/subscription_session_peer.h", f"{TESTS}/support/role_client_peer.h",
             f"{TESTS}/subscriptions_slot_vectors.h", *(f"{TESTS}/{case}.c" for case in CASES), HEADER]
    blobs = read_blobs(xrt, ref, paths)
    if blobs[HEADER] != (PACKAGE / "vendor/xredis.h").read_bytes():
        raise ValueError("test revision has a different xredis implementation")
    for path, data in blobs.items():
        target = out / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    return {path: hashlib.sha256(data).hexdigest() for path, data in blobs.items()}


def expect_run(command, work, env, case):
    # The notification suite sweeps 2048 independent allocation budgets,
    # each with its own bounded IO work. Keep every original per-event limit.
    text = run(command, work, env, timeout=600 if case == "test_subscriber_notify" else 150)
    if case.startswith("test_sentinel"):
        expected = []
        match = re.search(r"^redis local peer backend: (\S+)$", text, re.M)
        if case == "test_sentinel":
            expected.append("Sentinel replica selection tests passed")
        elif case == "test_sentinel_events":
            expected.extend(f"listener TLS={secure} RESP2={resp2}" for secure, resp2 in ((0, 1), (0, 0), (1, 0), (1, 1)))
        elif case == "test_sentinel_pool":
            expected.extend(f"repair factory={factory} TLS={secure} RESP2={resp2}"
                            for secure in range(2) for factory in range(3) for resp2 in range(2))
            expected.extend(f"switch close={closed} refresh={refresh}"
                            for closed, refresh in ((0, 0), (1, 0), (0, 1), (0, 2), (1, 1)))
            expected.extend(["Sentinel proactive refresh tests passed", "Sentinel fixed seed recovery tests passed",
                             "fault tests"])
        lines = text.splitlines()
        if match:
            lines.remove(match[0])
        if not match or lines != [*expected, CASES[case], "xredis host done"]:
            raise ValueError(f"unexpected {case} output: {text}")
        return {"backend": match[1], "output": text}
    if case == "test_subscription_session":
        expected = ["[case] " + name for name in ("flow3", "flow2", "held target", "concurrent", "large", "failures")]
        if text.splitlines() != [*expected, "[PASS] " + CASES[case], "xredis host done"]:
            raise ValueError(f"unexpected {case} output: {text}")
        return {"backend": None, "output": text}
    if case == "test_cluster_nodes":
        note, _, result = text.partition("\n")
        if (not re.fullmatch(r"\[NOTE\] warm lookup process allocations=\d+, caller peak=0/rejections=0", note)
                or result != f"[PASS] {CASES[case]}\nxredis host done"):
            raise ValueError(f"unexpected {case} output: {text}")
        return {"backend": None, "output": text}
    # redisConnectPeerStart runs its own listener and prints no backend.
    if case in ("test_pubsub", "test_role", "test_cluster_topology") or case in POOL_HEADERS["pool_connect_peer.h"]:
        if text != f"[PASS] {CASES[case]}\nxredis host done":
            raise ValueError(f"unexpected {case} output: {text}")
        return {"backend": None, "output": text}
    match = re.search(r"^redis local peer backend: (\S+)$", text, re.M)
    prefix = "[PASS] xredis "
    if case == "test_tls_host":
        prefix = "[PASS]"
    elif case.startswith(("test_pool", "test_subscriber", "test_cluster")) or case in (
            "test_subscriptions", "test_tracking", "test_caching", "test_role_client"):
        prefix = "[PASS] "
    notices = ["[HOST NOTICES] old=0 new=0"] * 16 if case == "test_tls_host" else []
    if case == "test_subscriber_notify":
        # notifyOOM tests 2048 budgets. Signal delivery can precede Promise
        # release. Upstream separately checks zero live bytes after the owner turn.
        tails = re.search(r"^epoch_post_signal_tails_observed: ([0-9]+)$", text, re.M)
        if not tails or int(tails[1]) > 2048:
            raise ValueError(f"unexpected subscriber readiness observations: {text}")
        notices.append(tails[0])
    if not match or sorted(text.splitlines()) != sorted(
            [match[0], *notices, prefix + CASES[case], "xredis host done"]):
        raise ValueError(f"unexpected {case} output: {text}")
    return {"backend": match[1], "output": text}


def check_inputs(inputs, required, image):
    data = json.loads(inputs.read_bytes())
    if not data["complete"] or data.get("XLANG_PACKAGE_PATH") or data["artifact"]["sha256"] != sha256(image):
        raise ValueError("incomplete, unisolated or stale xl input report")
    files = set()
    for row in data["files"]:
        path = Path(row["path"]).resolve()
        if sha256(path) != row["sha256"]:
            raise ValueError(f"changed build input: {path}")
        files.add(path)
    for path in required:
        if path.resolve() not in files:
            raise ValueError(f"missing build input: {path}")
    return len(data["files"])


def prepare_driver(source, driver):
    # The fixture owns Secure, and Stream is borrowed from it. A partial AUTH
    # can leave an engine buffer pinned until the final TLS reference drops.
    # Release it after the close event and before the original five-second
    # retirement loop. Preserve the pinned tree, tests and all assertions.
    shutil.copytree(source, driver)
    name = f"{TESTS}/support/client_peer.h"
    header = driver / name
    before = sha256(header)
    if before != "78af344e9782761444606c217d1a1c779bbe2b11052304bdb8c1ca439f92a6f7":
        raise ValueError("review upstream client_peer.h retirement order")
    code = header.read_text(encoding="utf8")
    marker = "\t/* An owned transport"
    old = "\tif (Peer->Secure != NULL) xrtTlsStreamDestroy(Peer->Secure); else\n#endif\n\txrtNetStreamDestroy(Peer->Stream);"
    if code.count(marker) != 1 or code.count(old) != 1:
        raise ValueError("unexpected redisPeerStop fixture")
    release = """\
#if defined(XREDIS_FEATURE_XREDIS_TLS)
	if (Peer->Secure != NULL) {
		xrtTlsStreamDestroy(Peer->Secure);
		Peer->Secure = NULL;
		Peer->Stream = NULL;
	}
#endif
"""
    code = code.replace("#if defined(XREDIS_FEATURE_XREDIS_TLS)\n" + old,
                        "\tif (Peer->Stream != NULL) xrtNetStreamDestroy(Peer->Stream);")
    if old in code:
        raise ValueError("unexpected TLS fixture guard")
    write_text(header, code.replace(marker, release + marker))
    return name, dict(original=before, driver=sha256(header), change="release closed TLS peer before engine stop")


def auth_driver(original):
    # A 30 ms setup deadline can expire before the DNS worker enters Lookup.
    # Keep the original deadline and every outcome/cleanup check. Also run
    # mode 4 with time for DNS startup and require a blocked lookup there.
    edits = {
        "for (unsigned mode = 0; mode < 6u; mode++) {":
            "for (unsigned trial = 0; trial < 7u; trial++) {\n"
            "        const unsigned mode = trial == 6u ? 4u : trial;",
        "if (mode == 2u || mode == 4u) init.Timeout = 30;":
            "if (mode == 2u || mode == 4u) init.Timeout = trial == 6u ? 1000 : 30;",
        "            redisPeerWait(&peer.Dial.Entered, 1);":
            "            if (trial != 4u) redisPeerWait(&peer.Dial.Entered, 1);",
        "int main(void)": "int xredisHostTest(void)",
    }
    for before, after in edits.items():
        if original.count(before) != 1:
            raise ValueError(f"review TLS authentication test driver: {before}")
        original = original.replace(before, after)
    return original


def session_driver(original):
    # Win32 loopback may exceed 60ms before the peer delivers an ERROR.
    # Keep the short deadline in both timeout cases. Give the five other
    # cases the session default to exercise their exact status and retry count.
    deadline = "K.AttemptTimeout=60;K.MaxFailures=2;"
    if original.count(deadline) != 1:
        raise ValueError("review Redis session failure deadlines")
    return ("#define main xredisHostTest\n" + original.replace(
        deadline, "K.AttemptTimeout=Mode==0 || Mode==4?60:5000;K.MaxFailures=2;") + "\n#undef main\n")


def dial_driver(original):
    # The 30 ms setup or dial can expire before the resolver starts. Keep
    # both deadlines and terminal assertions. Repeat each timeout with a
    # longer budget and require a blocked lookup on those two passes.
    edits = {
        "static void dialInterrupted(void)\n{\n\tfor (size_t Trial = 0; Trial < 4; ++Trial) {":
            "static void dialInterrupted(void)\n{\n\tfor (size_t Pass = 0; Pass < 6; ++Pass) {\n"
            "\t\tconst size_t Trial = Pass == 4 ? 1 : Pass == 5 ? 3 : Pass;",
        "Init.Timeout = Trial == 1 ? 30 : Trial == 2 ? 0 : 5000;":
            "Init.Timeout = Trial == 1 ? (Pass == 4 ? 1000 : 30) : Trial == 2 ? 0 : 5000;",
        "if (Trial == 3) Dial.Timeout = 30;":
            "if (Trial == 3) Dial.Timeout = Pass == 5 ? 1000 : 30;",
        "if (Trial != 2) redisPeerWait(&Peer.Entered, 1);":
            "if (Pass == 0 || Pass >= 4) redisPeerWait(&Peer.Entered, 1);",
        "int main(void)": "int xredisHostTest(void)",
    }
    for before, after in edits.items():
        if original.count(before) != 1:
            raise ValueError(f"review DNS deadline test driver: {before}")
        original = original.replace(before, after)
    return original


def check(xl, xrt, ref, out):
    out.mkdir(parents=True)
    table = lock_inputs(xrt, out)
    ref = ref or table["revision"]
    if not re.fullmatch(r"[0-9a-f]{40}", ref):
        raise ValueError("use a full XRT commit ID")
    tree = git(xrt, "rev-parse", f"{ref}:extlibs/xredis").decode().strip()
    if tree != json.loads(BASELINE.read_bytes())["products"]["xredis"]["tree"]:
        raise ValueError("review changes in upstream xredis and refresh the inventory first")
    original_tree = out / "upstream"
    hashes = materialize(xrt, ref, original_tree)
    source = out / "driver"
    fixture, patch = prepare_driver(original_tree, source)
    # The split-header includes in the tests refer to the two already
    # loaded, byte-verified amalgamations. Do not mix in a second SDK.
    for path, header in (("xredis/pool_asking.h", "xredis.h"), ("xredis/pubsub.h", "xredis.h"),
                         ("xredis/subscriber.h", "xredis.h"), ("xredis/subscriber_notify.h", "xredis.h"),
                         ("xredis/subscriptions.h", "xredis.h"), ("xredis/subscription_session.h", "xredis.h"),
                         ("xredis/tracking.h", "xredis.h"), ("xredis/role.h", "xredis.h"),
                         ("xredis/cluster_topology.h", "xredis.h"), ("xredis/pool_shared.h", "xredis.h"),
                         ("xredis/cluster_client.h", "xredis.h"), ("xredis/cluster_client_sync.h", "xredis.h"),
                         ("xredis/sentinel.h", "xredis.h"), ("xredis/sentinel_pool.h", "xredis.h"),
                         ("xredis/sentinel_events.h", "xredis.h"), ("xredis/dial.h", "xredis.h"),
                         ("xredis/role_client.h", "xredis.h"), ("xrt/thread.h", "xrt.h"), ("xrt/memory.h", "xrt.h")):
        target = source / path
        target.parent.mkdir(parents=True, exist_ok=True)
        write_text(target, f"#include <{header}>\n")
    client = {name for name, (row,) in table["functions"].items() if GUARDS.intersection(row["guards"])}
    if not client:
        raise ValueError("missing client declarations")
    sdk = xl.parent / "include"
    vendor = (source / HEADER).parent
    env = dict(os.environ, TEMP=str(out), TMP=str(out), TMPDIR=str(out))
    env.pop("XLANG_PACKAGE_PATH", None)
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
             "-I", sdk, "-I", vendor, "-I", source, "-I", source / "include"]
    unit, obj = out / "client.c", out / "client.o"
    write_text(unit, PREAMBLE + IMPLEMENTATION)
    run([*flags, "-c", unit, "-o", obj], out, env)
    symbols = run(["nm", "-g", "--defined-only", obj], out, env)
    exports = set(re.findall(rf"^\w+\s+T\s+({PUBLIC})$", symbols, re.M))
    if delta := exports ^ client:
        raise ValueError(f"client exports differ from inventory: {sorted(delta)}")
    resident = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))
    imports = xrt_imports(obj, out, env)
    if missing := set(imports) - resident:
        raise ValueError(f"client needs unavailable host symbols: {sorted(missing)}")
    cases = {}
    referenced = set()
    for case in CASES:
        work = out / case
        work.mkdir()
        entry, peer, probe = work / "entry.xl", work / "host.c", work / "probe.c"
        include = f'#define main xredisHostTest\n#include "{TESTS}/{case}.c"\n#undef main\n'
        if case == "test_cluster_sync":
            # The pinned amalgamation has the explicit-slot sync client. The
            # command-inference layer belongs to a separate upstream profile.
            include = "#define XREDIS_TEST_EXPLICIT_SYNC_ONLY\n" + include
        write_text(entry, ENTRY)
        if case == "test_dial":
            unit_test = dial_driver((source / TESTS / "test_dial.c").read_text(encoding="utf8"))
        elif case == "test_subscription_session" and os.name == "nt":
            unit_test = session_driver((source / TESTS / f"{case}.c").read_text(encoding="utf8"))
        elif case == "test_tls_auth":
            # This upstream test includes test_tls.c under its own main macro,
            # then undefines it. Rename only its final entry for the xl driver.
            include = f'#include "{TESTS}/{case}.c"\n'
            original = (source / TESTS / f"{case}.c").read_text(encoding="utf8")
            unit_test = auth_driver(original)
        elif case == "test_cluster_refresh":
            unit_test = include.replace("main xredisHostTest", "main upstreamRefreshTest") + REFRESH_DRIVER
        elif case == "test_pool":
            unit_test = include.replace("main xredisHostTest", "main upstreamPoolTest") + POOL_DRIVER
        elif case == "test_subscriptions":
            unit_test = include.replace("main xredisHostTest", "main upstreamSubscriptionsTest") + SUBSCRIPTIONS_DRIVER
        else:
            unit_test = include
        write_text(peer, PREAMBLE + IMPLEMENTATION + unit_test)
        # Include the extra reference tests in the independently compiled consumer.
        write_text(probe, PREAMBLE + (unit_test if case in ("test_pool", "test_subscriptions", "test_cluster_refresh") else include))
        test_obj = work / "probe.o"
        run([*flags, "-c", probe, "-o", test_obj], work, env)
        undefined = run(["nm", "-u", test_obj], work, env)
        calls = set(re.findall(rf"\b({PUBLIC})\s*$", undefined, re.M))
        referenced.update(calls)

        args = [entry, peer, "--inc-path", vendor, "--inc-path", source, "--inc-path", source / "include"]
        if case in ("test_tls_auth", "test_dial", "test_subscription_session"):
            args.extend(["--inc-path", source / TESTS])
        jit = expect_run([xl, "run", *args], work, env, case)
        image = work / ("standalone.exe" if os.name == "nt" else "standalone")
        inputs = work / "inputs.json"
        run([xl, "build", *args, "--input-report", inputs, "-o", image], work, env, timeout=150)
        required = [source / path for path in hashes if path.endswith(".h") or path.endswith("/" + case + ".c")]
        if case != "test_tls_host":
            required.remove(source / INFERENCE)
        if case == "test_dial":
            required.remove(source / TESTS / "test_dial.c")
        if case == "test_tls_auth":
            required.remove(source / TESTS / "test_tls_auth.c")
            required.append(source / TESTS / "test_tls.c")
        if case in ("test_cluster_client", "test_cluster_sync", "test_cluster_refresh", "test_cluster_nodes",
                    "test_cluster_topology", "test_cluster_route",
                    "test_client", "test_client_init", "test_dial", "test_pool_connect", "test_pubsub",
                    "test_tracking", "test_role"):
            for path in FIXTURES:
                required.remove(source / path)
        if case in ("test_cluster_client", "test_cluster_sync", "test_cluster_refresh", "test_cluster_nodes",
                    "test_cluster_topology", "test_cluster_route",
                    "test_client", "test_client_init", "test_pool_connect", "test_pubsub",
                    "test_subscriber", "test_subscriber_notify", "test_subscriptions", "test_tracking", "test_role"):
            required.remove(source / TESTS / "support/dial_peer.h")
        if case in ("test_cluster_client", "test_cluster_sync", "test_cluster_refresh", "test_cluster_nodes",
                    "test_cluster_topology", "test_cluster_route",
                    "test_client", "test_pool_connect", "test_pubsub",
                    "test_subscriber", "test_subscriber_notify", "test_subscriptions", "test_tracking", "test_role"):
            required.remove(source / TESTS / "support/client_init_peer.h")
        if case in ("test_cluster_client", "test_cluster_sync"):
            required.remove(source / TESTS / "test.h")
            required.remove(source / "tests/test.h")
            if case == "test_cluster_client":
                required.extend([source / "xredis/cluster_client.h", source / "xredis/pool_shared.h"])
            else:
                required.append(source / "xredis/cluster_client_sync.h")
        for name, users in SCOPED_HEADERS.items():
            if case not in users:
                required.remove(source / "extlibs/xredis" / name)
        # The amalgamation already defines the internal sentinel_config.h guard.
        # Only the replica and direct discovery fixture includes the public split header.
        if case == "test_sentinel":
            required.append(source / "xredis/sentinel.h")
        if case in ("test_sentinel_pool", "test_sentinel_events"):
            required.extend([source / "xredis/sentinel_pool.h", source / "xredis/dial.h"])
        if case == "test_sentinel_events":
            required.append(source / "xredis/sentinel_events.h")
        if case in ("test_role_client", "test_sentinel"):
            required.append(source / "xredis/role_client.h")
        else:
            required.remove(source / TESTS / "support/role_client_peer.h")
        if case == "test_cluster_topology":
            required.remove(source / TESTS / "support/client_peer.h")
            required.extend([source / "xredis/cluster_topology.h", source / "xrt/memory.h", source / "xrt/thread.h"])
        if case == "test_role":
            required.remove(source / TESTS / "support/client_peer.h")
            required.extend([source / "xredis/role.h", source / "xrt/memory.h", source / "xrt/thread.h"])
        if case in ("test_tracking", "test_caching"):
            required.append(source / "xredis/tracking.h")
        if case.startswith("test_subscriber") or case == "test_subscriptions":
            required.append(source / "xredis/subscriber.h")
        if case == "test_subscription_session":
            required.append(source / "xredis/subscription_session.h")
            if os.name == "nt":
                required.remove(source / TESTS / f"{case}.c")
        else:
            required.remove(source / TESTS / "support/subscription_session_peer.h")
        if case == "test_subscriptions":
            required.extend([source / "xredis/subscriptions.h", source / TESTS / "test_subscriber.c"])
        else:
            required.remove(source / TESTS / "subscriptions_slot_vectors.h")
        if case == "test_subscriber_notify":
            required.extend([source / "xredis/subscriber_notify.h", source / TESTS / "test_subscriber.c"])
        if case == "test_pubsub":
            required.remove(source / TESTS / "support/client_peer.h")
            required.extend([source / "xredis/pubsub.h", source / "xrt/memory.h"])
        for name, users in POOL_HEADERS.items():
            if name == "pool_connect_peer.h" and case in ("test_sentinel_pool", "test_sentinel_events"):
                continue
            if case not in users:
                required.remove(source / TESTS / "support" / name)
        if case == "test_pool_asking":
            required.extend([source / "xredis/pool_asking.h", source / "xrt/memory.h"])
        if case not in ("test_watch", "test_pool_sessions"):
            required.remove(source / TESTS / "support/watch_peer.h")
        if case not in ("test_watch", "test_transaction", "test_pool_sessions"):
            required.remove(source / TESTS / "support/transaction_peer.h")
        count = check_inputs(inputs, [entry, peer, sdk / "xrt.h", *required], image)
        dependencies = binary_imports(image, work, env, run)
        if not dependencies or ENGINE_NAMES.intersection(name.lower() for name in dependencies):
            raise ValueError(f"unexpected standalone imports: {dependencies}")
        aot = expect_run([image], work, env, case)
        cases[case] = dict(jit=jit, aot=aot, referenced=sorted(calls), dependencies=dependencies, verifiedInputs=count,
                           imageSha256=sha256(image), inputsSha256=sha256(inputs), peerSha256=sha256(peer),
                           entrySha256=sha256(entry), probeSha256=sha256(probe), testObjectSha256=sha256(test_obj))
    if delta := referenced ^ client:
        raise ValueError(f"client test references differ from the public API: {sorted(delta)}")
    for path, digest in hashes.items():
        if sha256(original_tree / path) != digest or sha256(source / path) != (
                patch["driver"] if path == fixture else digest):
            raise ValueError(f"changed upstream source: {path}")
    engine = {name: sha256(xl.parent / name) for name in sorted(ENGINE_NAMES) if (xl.parent / name).is_file()}
    report = dict(scope="Upstream Cluster topology and route, Sentinel, tracking, caching, ROLE, Pub/Sub, subscription replay and session, TCP and TLS fixtures plus pool and subscription reference tests. "
                        "No xlang Client binding or packaged provider is exercised.",
                  revision=ref, productTree=tree, toolSha256=sha256(Path(__file__)), runtimeFiles=engine,
                  fixtureChanges={fixture: patch},
                  sessionFailureTimeoutsMs=dict(timeout=60, other=5000 if os.name == "nt" else 60),
                  authTimeoutsMs=dict(shortSetup=30, requireBlockedLookup=1000),
                  dialTimeoutsMs=dict(shortSetup=30, shortDial=30, requireBlockedSetup=1000, requireBlockedDial=1000),
                  inventoryRevision=table["revision"], inventorySha256=sha256(out / "xredis.json"),
                  upstream=hashes, compilerSha256=sha256(xl), sdkSha256=sha256(sdk / "xrt.h"), hostSha256=sha256(HOST),
                  gcc=run(["gcc", "--version"], out, env).splitlines()[0], moduleInputs=MODULES,
                  unitSha256=sha256(unit), objectSha256=sha256(obj), clientExports=sorted(exports),
                  resident=imports, cases=cases)
    write_text(out / "report.json", json.dumps(report, sort_keys=True, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("xl", "xrt", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--ref", help="XRT test commit with the same xredis tree and header as the pinned inventory")
    args = parser.parse_args()
    try:
        check(args.xl.resolve(), args.xrt.resolve(), args.ref, args.out.resolve())
    except (KeyError, ValueError, OSError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, f"xredis client host test failed: {error}\n")


if __name__ == "__main__":
    main()
