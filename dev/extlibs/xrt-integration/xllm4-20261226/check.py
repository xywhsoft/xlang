"""Check the migrated examples, session tests and model or session benchmarks."""

import argparse
from pathlib import Path
import sys


SCENARIOS = ("hasResult", "assetBytes", "reportedUsage", "appendPrepared", "appendReuse",
             "appendFresh", "appendSingle")


def verify_inventory(src, contracts, controls, examples, installed=None):
    """Make sure every test and lesson has exactly one expected result."""
    names = set(contracts) | set(controls) | set(examples) | {"native_binding_contract"}
    if len(names) != len(contracts) + len(controls) + len(examples) + 1:
        raise ValueError("duplicate program name in " + src.name)
    for folder, expected in (("test", names - set(examples)), ("examples", set(examples))):
        actual = {p.stem for p in (src / folder).glob("*.xl")}
        if actual != expected:
            raise ValueError(f"{src.name}/{folder}: unregistered {sorted(actual - expected)}, "
                             f"missing {sorted(expected - actual)}")
    for peer, _ in controls.values():
        if not (src / "test" / peer).is_file():
            raise ValueError(f"missing {src.name}/test/{peer}")
    if installed is None:
        return
    for name in examples:
        relative = Path("examples") / (name + ".xl")
        runtime = installed / relative
        if not runtime.is_file() or runtime.read_text(encoding="utf-8") != (src / relative).read_text(encoding="utf-8"):
            raise ValueError(f"installed lesson differs from preview: {runtime}")


def check(root, xl, out, mode, smoke, model=False, session_core=False):
    sys.path.insert(0, str(root / "tools"))
    import check_xllm as ch
    from check_xhttp_server_bench import measure_installed

    if ch.BINDINGS.resolve() != root / "lib/bindings":
        raise ValueError("unexpected package directory")
    session = ch.BINDINGS / "xllm-session"
    if mode in ("static", "dynamic"):
        ch.check_installed(xl.parent / "extlibs", ch.PRODUCTS)
        if model or session_core:
            from check_xllm_bench import WORKLOADS

            if model:
                package, peers, count = "xllm", ("xllm",), 118
                groups = [key for key in WORKLOADS if not key.startswith("xllm-session")]
            else:
                package, peers, count = "xllm-session", ch.PRODUCTS, 108
                groups = ["xllm-session", "xllm-session-files"]
            names = tuple(dict.fromkeys(name for key in groups for name in WORKLOADS[key]))
            if len(names) != count:
                raise ValueError("unexpected benchmark inventory for " + package)
            bench = ch.BINDINGS / package / "bench"
            measure_installed(xl, out, package, mode, 1, 8,
                              source=bench / "workload.xl", reference=bench / "reference.c",
                              peers=peers, scenarios=names)
            return
        bench = session / "bench"
        measure_installed(xl, out, "xllm-session-results", mode, 7, 10000,
                          source=bench / "result_workload.xl", reference=bench / "result_reference.c",
                          peers=ch.PRODUCTS, scenarios=SCENARIOS)
        return
    for package in ch.PRODUCTS:
        installed = xl.parent / "extlibs" / package if mode == "native" else None
        verify_inventory(ch.BINDINGS / package, ch.CONTRACTS[package], ch.CONTROLS[package],
                         ch.EXAMPLES[package], installed)
    if mode == "native":
        ch.check_installed(xl.parent / "extlibs", ch.PRODUCTS)
    out.mkdir(parents=True, exist_ok=False)
    for package in ch.PRODUCTS:
        src = ch.BINDINGS / package
        tests = list(ch.CONTRACTS[package])
        examples = ch.EXAMPLES[package]
        if smoke:
            if package == "xllm":
                examples = {"offline_exchange": examples["offline_exchange"]}
                tests = ["exchange_contract"]
            else:
                examples = {k: examples[k] for k in ("offline_tools", "single_asset", "replace_request", "round_limit")}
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
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--session-core", action="store_true", help="exercise 108 session and storage scenarios")
    group.add_argument("--model", action="store_true", help="exercise all 118 model scenarios with C controls")
    args = parser.parse_args()
    if (args.model or args.session_core) and args.mode not in ("static", "dynamic"):
        parser.error("benchmark options require static or dynamic linkage")
    if args.smoke and args.mode not in ("source", "native"):
        parser.error("--smoke requires source or native verification")
    check(args.preview.resolve(), args.xl.resolve(), args.out.resolve(), args.mode, args.smoke, args.model, args.session_core)
