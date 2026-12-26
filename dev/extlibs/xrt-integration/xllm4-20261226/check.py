"""Check the migrated examples, session tests and result metadata benchmarks."""

import argparse
from pathlib import Path
import sys


SESSION_TESTS = """
allocations bind_request_contract bound_engine bound_trust checkpoint_guard client_hooks
client_hooks_cycle compact compact_close compact_log compact_pressure driver driver_calls
driver_compact driver_recover flush_error hooks hooks_abort hooks_cycle hooks_fork import_only
ledger ledger_usage pending prefix_checkpoint profile_contract reserve_contract restore
result_metadata session session_allocations session_profiles single_asset_copy snapshot
snapshot_pressure snapshot_threads state_contract storage strategy strategy_branch strategy_cycle
strategy_flow strategy_history strategy_plan strategy_retry test_call test_checkpoint test_cycle
test_forward test_proxy test_reply test_rounds test_scope view view_async view_dispatch
view_lifetime view_prefix view_replace
""".split()
SCENARIOS = ("hasResult", "assetBytes", "reportedUsage", "appendPrepared", "appendReuse",
             "appendFresh", "appendSingle")


def check(root, xl, out, mode, smoke):
    sys.path.insert(0, str(root / "tools"))
    import check_xllm as ch
    from check_xhttp_server_bench import measure_installed

    if ch.BINDINGS.resolve() != root / "lib/bindings":
        raise ValueError("unexpected package directory")
    session = ch.BINDINGS / "xllm-session"
    if mode in ("static", "dynamic"):
        bench = session / "bench"
        measure_installed(xl, out, "xllm-session-results", mode, 7, 10000,
                          source=bench / "result_workload.xl", reference=bench / "result_reference.c",
                          peers=ch.PRODUCTS, scenarios=SCENARIOS)
        return
    out.mkdir(parents=True, exist_ok=False)
    for package in ch.PRODUCTS:
        src = ch.BINDINGS / package
        tests = list(ch.CONTRACTS[package]) if package == "xllm" else SESSION_TESTS
        examples = ch.EXAMPLES[package]
        if {p.stem for p in (src / "examples").glob("*.xl")} != examples.keys():
            raise ValueError("unverified example in " + package)
        if smoke:
            if package == "xllm":
                examples = {"offline_exchange": examples["offline_exchange"]}
                tests = ["exchange_contract"]
            else:
                examples = {k: examples[k] for k in ("offline_tools", "single_asset", "replace_request")}
                tests = ["single_asset_copy", "ledger_usage"]
        controls = {} if smoke else ch.CONTROLS[package]
        peers = (package,) if package == "xllm" else ch.PRODUCTS
        ch.verify(xl, out / package, mode == "source", 240, source_root=src, peers=peers,
                  contracts={k: ch.CONTRACTS[package][k] for k in tests}, examples=examples,
                  native_controls=controls, control_includes=(src / "test",))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preview", type=Path, required=True)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--mode", choices=("source", "native", "static", "dynamic"), default="source")
    parser.add_argument("--smoke", action="store_true")
    args = parser.parse_args()
    if args.smoke and args.mode not in ("source", "native"):
        parser.error("--smoke requires source or native verification")
    check(args.preview.resolve(), args.xl.resolve(), args.out.resolve(), args.mode, args.smoke)
