"""Compare Redis commands, replies and clients with C using the same installed provider."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xredis import PACKAGE, check_installed


WORKLOADS = {"compat": ("text", "binary", "complete"),
             "command": ("size", "write"), "reply": ("events", "replies", "get"),
             "pubsub": ("encode", "event", "pong"),
             "subscriber": ("delivery", "info", "closedInfo"),
             "subscriptions": ("edit", "snapshot", "replay"),
             "managed": ("create", "async", "sync", "info"),
             "refresh": ("create", "join", "policy", "info"),
             "nodes": ("create", "denied", "hit", "route"),
             "cluster": ("slot", "lookup", "build", "route"),
             "sentinel": ("discovery", "pool", "snapshot"),
             "session": ("lifecycle", "current"),
             "tracking": ("event", "role", "tracked", "grouped"),
             "client": ("ping", "closedInfo"), "dial": ("host", "addresses"),
             "transaction": ("one", "nine", "watch"), "tls": ("host", "addresses", "auth"),
             "pool": ("acquire", "lease", "shared"), "connect": ("lifecycle", "refill")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs/xredis")
    reference = "reference.c" if workload in ("command", "reply", "pubsub") else f"{workload}_reference.c"
    measure_installed(xl, out, workload, mode, pairs, warm, source=PACKAGE / f"bench/{workload}.xl",
                      reference=PACKAGE / "bench" / reference, peers=("xredis",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "command", measure)
