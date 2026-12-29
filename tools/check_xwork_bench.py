"""Measure xwork against the same restored providers in handwritten C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xwork import PACKAGE, PEERS, check_installed


WORKLOADS = {"skill": ("skill-header", "skill-parse", "skill-expand", "skill-catalog",
                       "skill-search", "skill-invoke", "skill-read", "skill-page", "skill-template"),
             "snapshot": ("snapshot-row", "snapshot-value"),
             "subagent": ("subagent-row", "subagent-policy", "subagent-literal", "subagent-reuse"),
             "model": ("plain-turn", "model-turn", "phase-turn"),
             "observer": ("plain-turn", "observed-turn", "reused-turn"),
             "xwork": ("error", "config", "runtime", "job", "snapshots", "window", "wait", "restore",
                       "recurrence", "register", "idle", "due", "rollback", "resume",
                       "text", "image", "scope", "store", "drain", "account", "preview",
                       "definition", "direct", "bound", "driver", "catalog", "serial", "watch", "batch", "subagents", "recovery",
                       "run", "resume-turn", "notices", "artifact-miss", "mcp-server", "mcp-stdio",
                       "async-create", "async-wait", "executor", "tool-register", "tool-replace", "process-owner", "mcp-auth",
                       "subagent-row", "subagent-policy")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs")
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "workload.xl",
                      reference=bench / "reference.c", peers=PEERS, scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "xwork", measure)
