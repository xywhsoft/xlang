"""Run the isolated XWORK 4 lessons and migrated regression cases."""

import argparse
from pathlib import Path
import sys


CONTRACTS = """
artifact_chunks async_callbacks async_cancel async_closed async_driver async_drop
async_guards async_loopback document_write driver_forced_compact executor_close
executor_tools finish_once notice_lifetime owner_limit owner_process owner_spawn
resume_preflight resume_verify run_child_limits run_lifetime tool_policy_contract
toolcb_disconnect toolcb_image toolcb_writer workspace
""".split()


def check(root, xl, out, native, cases, timeout):
    sys.path.insert(0, str(root / "tools"))
    import check_xwork as ch

    if ch.PACKAGE.resolve() != root / "lib/bindings/xwork":
        raise ValueError("unexpected XWORK package directory")
    examples = ch.EXAMPLES
    actual = {file.stem for file in (ch.PACKAGE / "examples").glob("*.xl")}
    if actual != set(examples):
        raise ValueError("lesson inventory mismatch: " + repr(sorted(actual ^ set(examples))))
    contracts = {key: ch.CONTRACTS[key] for key in CONTRACTS}
    controls = {"exchange_thread": ch.CONTROLS["exchange_thread"]}
    selected = set(cases)
    if not selected:
        selected.update([*examples, *contracts, *controls])
    unknown = selected - examples.keys() - contracts.keys() - controls.keys()
    if unknown:
        raise ValueError("unknown preview cases: " + repr(sorted(unknown)))
    if native:
        for key in selected & examples.keys():
            lesson = Path("examples") / (key + ".xl")
            installed = xl.parent / "extlibs/xwork" / lesson
            if installed.read_text(encoding="utf-8") != (ch.PACKAGE / lesson).read_text(encoding="utf-8"):
                raise ValueError("native lesson differs: " + key)

    def pick(table):
        return {k: v for k, v in table.items() if k in selected}

    ch.verify(xl, out, not native, timeout, source_root=ch.PACKAGE, peers=ch.PEERS,
              contracts=pick(contracts), examples=pick(examples),
              native_controls=pick(controls), control_includes=(ch.PACKAGE / "test",))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--native", action="store_true")
    parser.add_argument("--case", action="append", default=[])
    parser.add_argument("--timeout", type=int, default=420)
    args = parser.parse_args()
    check(args.root.resolve(), args.xl.resolve(), args.out.resolve(),
          args.native, args.case, args.timeout)
