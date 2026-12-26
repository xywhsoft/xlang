"""Verify the Linux source runs for a restored XLLM 4 preview."""

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import sys

from check import verify_inventory


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def catalog(preview):
    sys.path.insert(0, str(preview / "tools"))
    import check_xllm as ch

    if ch.BINDINGS.resolve() != preview / "lib/bindings":
        raise ValueError("unexpected preview")
    programs = {}
    for package in ch.PRODUCTS:
        src = ch.BINDINGS / package
        tests, controls, examples = ch.CONTRACTS[package], ch.CONTROLS[package], ch.EXAMPLES[package]
        verify_inventory(src, tests, controls, examples)
        for folder, labels in (("test", tests), ("examples", examples)):
            for name, expected in labels.items():
                programs[f"{package}/{folder}/{name}.xl"] = (expected, None)
        for name, (peer, expected) in controls.items():
            programs[f"{package}/test/{name}.xl"] = (expected, f"extlibs/{package}/test/{peer}")
    return programs


def verify_trace(lines, cases, files, programs, inspected):
    """Require each declared program exactly once, in execution order."""
    events = iter(line for line in lines if line.startswith(
        ("INSPECTED ", "BEGIN ", "JIT ", "VERIFIED ", "FAILED ", "FINISHED ", "SESSION_CHECKED", "RESULT=")))

    def consume(expected):
        actual = next(events, None)
        if actual != expected:
            raise ValueError(f"expected {expected!r}, got {actual!r}")

    consume(inspected)
    if not cases:
        raise ValueError("empty guest suite")
    for key, expected in cases.items():
        if key not in programs or programs[key][0] != expected:
            raise ValueError(f"unregistered program or stale expectation: {key}")
        consume("BEGIN " + key)
        line = next(events, "")
        if not line.startswith("JIT " + key + " ") or json.loads(line.split(" ", 3)[3]) != expected:
            raise ValueError("JIT did not match: " + key)
        line = next(events, "")
        if not line.startswith("VERIFIED " + key + " "):
            raise ValueError("missing successful build: " + key)
        row = json.loads(line.split(" ", 2)[2])
        if row["jit"] != expected or row["standalone"] != expected:
            raise ValueError("standalone did not match: " + key)
        for field in ("image", "inputs"):
            if not re.fullmatch("[0-9a-f]{64}", row[field]):
                raise ValueError(f"invalid {field} digest: {key}")
        required = {"extlibs/" + key}
        peer = programs[key][1]
        if peer:
            required.add(peer)
        for package in {"xllm", key.split("/")[0]}:
            stem = package.replace("-", "_")
            base = "extlibs/" + package
            required.update({f"{base}/src/{stem}.xl", f"{base}/native/{stem}.c",
                             f"{base}/vendor/{package}.h", f"{base}/xlang.package.json"})
        used = set(row["sources"])
        if not required <= used <= files.keys():
            raise ValueError("unexpected or missing compiler inputs: " + key)
    consume(f"FINISHED {len(cases)} {len(cases)}")
    consume("SESSION_CHECKED")
    consume("RESULT=0")
    if next(events, None) is not None:
        raise ValueError("unexpected trailing result")


def audit(folder, preview, programs):
    src = folder / "inputs"
    pins = json.loads((folder / "pinned.json").read_bytes())
    files = json.loads((src / "files.json").read_bytes())
    cases = json.loads((src / "cases.json").read_bytes())
    if set(pins) != set(files) | {"files.json", "cases.json", "network.py", "verify.py"}:
        raise ValueError("unexpected guest manifest")
    for name, sha in pins.items():
        file = (src / name).resolve()
        if not file.is_relative_to(src.resolve()) or digest(file) != sha or files.get(name, sha) != sha:
            raise ValueError("guest input changed: " + name)
        if name.startswith("extlibs/"):
            original = preview / "lib/bindings" / name.removeprefix("extlibs/")
            if original.read_bytes().replace(b"\r\n", b"\n") != file.read_bytes().replace(b"\r\n", b"\n"):
                raise ValueError("source differs from preview: " + name)
    checked = f"INSPECTED {len(files)} {digest(src / 'files.json')} {digest(src / 'cases.json')}"
    verify_trace((folder / "vm.log").read_text(encoding="utf-8").splitlines(), cases, files, programs, checked)
    return set(cases)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preview", required=True, type=Path)
    parser.add_argument("--complete", action="store_true", help="Require the entire two-package source suite")
    parser.add_argument("guest", type=Path, nargs="+")
    args = parser.parse_args()
    root = args.preview.resolve()
    suite = catalog(root)
    done = set()
    for guest in args.guest:
        batch = audit(guest.resolve(), root, suite)
        if done & batch:
            raise ValueError(f"duplicate programs across guest runs: {sorted(done & batch)}")
        done.update(batch)
    if args.complete and done != suite.keys():
        raise ValueError(f"missing programs: {sorted(suite.keys() - done)}")
    print(json.dumps({"verified": len(done), "registered": len(suite),
                      "groups": Counter(name.rsplit("/", 1)[0] for name in sorted(done))}))
