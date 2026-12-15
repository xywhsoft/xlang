"""Run offline model tests and lessons against source or restored providers."""

import argparse
import json
from pathlib import Path

from check_xhttp_client import verify
from check_xhttp_policy import artifacts
from check_xjwt import sha256
from check_xllm_host import BINDINGS, PRODUCTS, VERSION


CONTRACTS = {
    "xllm": {
        "request": "xllm request fields, deadlines, deep messages and tool defaults passed",
        "part_message": "xllm message, parts, optional strings, indexed copies and tools passed",
        "data_allocations": "xllm owner allocation, copied fields and cleanup passed",
        "estimate_contract": "xllm text estimates, NUL rejection and retry passed",
        "name_contract": "xllm error code, domain, stage and finish reason names passed",
        "allocations": "xllm scalar allocation check and name copy recovery passed",
    },
    "xllm-session": {
        "reserve_contract": "xllm-session reserve floors, caps, rounding and 64-bit maximum passed",
        "state_contract": "xllm-session state names and unknown value passed",
        "allocations": "xllm-session scalar allocation check and name copy recovery passed",
        "import_only": "xllm-session import passed",
        "profile_contract": "xllm models and session reserves passed",
    },
}
EXAMPLES = {
    "xllm": {"estimate_text": "2\n4", "diagnostic_names": "xllm.parser parse parse",
             "message_budget": "12\n14", "text_part": "first second", "file_part": "1 3\n0 3",
             "tool_arguments": 'today {}\ncalendar {"day":1}', "request_messages": "2 Hello",
             "request_time": "250\n-1 0", "request_options": "false\ntrue 256",
             "request_tools": 'today\n{"type":"object","properties":{}}'},
    "xllm-session": {"safety_budget": "8000\n9000\n32000", "output_budget": "8192",
                     "state_names": "user_appended\nmodel_in_flight"},
}
CONTROLS = {"xllm": {}, "xllm-session": {"model_control": ("model_peer.c", "0")}}


def check_installed(root, peers):
    for name in peers:
        pkg, original = root / name, BINDINGS / name
        artifacts(pkg)
        manifest = json.loads((pkg / "xlang.package.json").read_bytes())
        baseline = json.loads((original / "xlang.package.json").read_bytes())
        if (manifest["name"] != name or (manifest["version"], manifest["abiVersion"]) != VERSION[name]
                or manifest["dependencies"] != baseline["dependencies"]):
            raise ValueError(f"stale {name} manifest")
        if name == "xllm" and sha256(original / "native/data.c") != sha256(pkg / "native/data.c"):
            raise ValueError("stale xllm message and part adapter")
        for folder in ("vendor", "include", "examples", "src"):
            for path in (original / folder).rglob("*"):
                if path.is_file() and path.name != ".gitattributes" and sha256(pkg / path.relative_to(original)) != sha256(path):
                    raise ValueError(f"stale {name} input: {path}")
        if sha256(original / "README.md") != sha256(pkg / "README.md"):
            raise ValueError(f"stale {name} lessons")


def check(xl, out, source, name):
    peers = PRODUCTS if name == "xllm-session" else ("xllm",)
    if not source:
        check_installed(xl.parent / "extlibs", peers)
    if {f.stem for f in (BINDINGS / name / "examples").glob("*.xl")} != EXAMPLES[name].keys():
        raise ValueError(f"unverified {name} lesson")
    verify(xl, out, source, 240, source_root=BINDINGS / name, peers=peers, contracts=CONTRACTS[name],
           examples=EXAMPLES[name], native_controls=CONTROLS[name])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name", choices=PRODUCTS)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.source, args.name)
