"""Audit the offline xwork surface against the full xwork object and its five peer packages."""

import argparse
import json
import os
from pathlib import Path
import re

from check_xhttp_client import verify
from check_xhttp_policy import artifacts
from check_xjwt import ROOT, run, sha256
from check_xwork_host import check as check_object
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT
from stage_xjwt_dynamic import write_text
from xrt_declaration_probe import declaration_probe, field_layout, single


BINDINGS = ROOT / "lib/bindings"
PACKAGE = BINDINGS / "xwork"
DEPENDENCIES = ("xhttp", "xhttp-policy", "xhttp-client", "xllm", "xllm-session")
PEERS = (*DEPENDENCIES, "xwork")
CONTRACTS = {"errors": "xwork error names passed", "config": "xwork runtime limits and independent configurations passed",
             "allocations": "xwork allocation and retry passed"}
EXAMPLES = {"error_names": "context timeout", "runtime_limits": "64 4096 256", "independent_limits": "3 64"}
CONTROLS = {"runtime_control": ("runtime_peer.c", "0")}


def language_mapping(table, source):
    lines = [s.strip() for s in source.splitlines() if s.strip()]
    expected = ["import xllm", 'import "xllm-session" as sessions', "import xhttp", 'import "xhttp-client" as client']
    constants = {}
    types = {k: "c_uint" for k in table["enumerators"] if k.startswith("XWORK_ERROR_")}
    for k in table["macros"]:
        if re.fullmatch(r"XWORK_VERSION_(MAJOR|MINOR|PATCH)", k):
            types[k] = "c_int"
        if k.startswith(("XWORK_EVENT_", "XWORK_ARTIFACT_READ_")) or k == "XWORK_ABI_VERSION":
            types[k] = "c_uint"
    for line in lines:
        if match := re.fullmatch(r"export const (\w+) (\w+) = (\d+)", line):
            kind, k, value = match.groups()
            if k in constants or types.get(k) != kind:
                raise ValueError(f"unexpected xwork constant {line}")
            constants[k] = int(value)
            expected.append(line)
    if constants.keys() != types.keys():
        raise ValueError("missing xwork constants")
    record, = table["records"]["xwork_runtime_config"]
    fields = {}
    expected.append('export extern "xwork_runtime_config" struct RuntimeConfig @header("xlang_xwork.h")')
    for field in record["fieldDeclarations"]:
        kind, key = field.split()
        fields[key] = {"size_t": "c_size", "uint32_t": "c_uint"}[kind]
        expected.append(f"{fields[key]} {key}")
    expected.extend(["end", "export class Work"])
    signatures = {
        "xworkRuntimeConfigInit": ("void xworkRuntimeConfigInit(xwork_runtime_config* pConfig)",
                                   "@c_output(0) func runtimeConfigInit() as RuntimeConfig"),
        "xworkErrorCodeName": ("const char* xworkErrorCodeName(xwork_error_code eCode)",
                               '@c_result("cstring") func errorCodeName(c_uint code) as string'),
    }
    mapping = {}
    for symbol, (signature, method) in signatures.items():
        if single(table["functions"][symbol]) != f"XRT_API {signature};":
            raise ValueError(f"changed xwork declaration {symbol}")
        mapping[symbol] = dict(c=signature, language=method, owner="Work")
        expected.append(f'static extern "{symbol}" @header("xlang_xwork.h") @no_raise {method}')
    if lines != [*expected, "end"]:
        raise ValueError("unexpected xwork package declarations")
    return mapping, constants, fields


def audit(xrt, sdk, out):
    lock = json.loads(BASELINE.read_bytes())
    check_object(xrt, lock["revision"], sdk, out / "objects")
    oracle = out / "objects"
    proof = json.loads((oracle / "report.json").read_bytes())
    table = json.loads((oracle / "inventory.json").read_bytes())
    index = json.loads(DEFAULT_OUT.read_bytes())
    if (index["revision"] != lock["revision"] or proof["productTree"] != lock["products"]["xwork"]["tree"]
            or proof["inventorySha256"] != index["products"]["xwork"]["inventorySha256"]
            or sha256(PACKAGE / "vendor/LICENSE") != lock["rootLicense"]["sha256"]):
        raise ValueError("stale xwork inventory or license")
    objects = proof["objects"]
    unit = objects["xl"]
    if unit["providers"] != objects["upstream"]["providers"]:
        raise ValueError("the xlang SDK changed xwork dependencies")
    if unit["coreSha256"] != sha256(sdk / "xrt.h"):
        raise ValueError("the Core SDK changed")
    headers, deps = {}, []
    for name in PEERS:
        pkg = BINDINGS / name
        data = json.loads((pkg / "xlang.package.json").read_bytes())
        header = f"vendor/{name}.h"
        spec = lock["products"][name]["implementationHeader"]
        if sha256(pkg / header) != spec["sha256"] or spec["sha256"] != proof["inputs"][spec["path"]]:
            raise ValueError(f"unexpected implementation for {name}")
        if name == "xwork":
            if (data["name"] != name or data["version"] != "3.11.0" or data["abiVersion"] != "10"
                    or data["dependencies"] != deps):
                raise ValueError("unexpected xwork package identity or dependencies")
            break
        deps.append(dict(name=name, version=data["version"], abiVersion=data["abiVersion"]))
        paths = [header, "include/xlang_" + name.replace("-", "_") + ".h"]
        if name == "xllm":
            paths.append("include/xllm_time.h")
            if sha256(pkg / paths[-1]) != proof["inputs"]["extlibs/xllm/src/internal/xllm_time.h"]:
                raise ValueError("stale xllm deadline helpers")
        headers[name] = dict(modules=data["artifact"]["xrtModules"], files={p: sha256(pkg / p) for p in paths})
        if name == "xhttp":
            headers[name]["hostHeader"] = "xhttp_native_host.h"
    feature = oracle / "extlibs/xwork/include/xwork/features.h"
    modules = re.findall(r"^#define (XRT_MODULE_\w+)", feature.read_text(encoding="utf8"), re.M)
    if modules != data["artifact"]["xrtModules"]:
        raise ValueError("unexpected xwork Core modules")
    source = PACKAGE / "src/xwork.xl"
    mapping, constants, config = language_mapping(table, source.read_text(encoding="utf8"))
    abi = out / "package_abi.c"
    code = declaration_probe(table, constants, include='#include "xlang_xwork.h"', api="XRT_API")
    write_text(abi, code + "TYPE(xwork_error_code, unsigned int);\nTYPE(uint32_t, unsigned int);\n")
    flags = ["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O2", "-I", sdk]
    flags.extend("-D" + m for m in sorted(set(modules).union(*(v["modules"] for v in headers.values()))))
    for name in PEERS:
        flags.extend(["-I", BINDINGS / name / "include"])
    run([*flags, "-fsyntax-only", abi], out, dict(os.environ))
    fields = {k: [] if row["kind"] == "enum" else [p for p, _ in field_layout(row["fieldDeclarations"])]
              for k, (row,) in table["records"].items()}
    report = dict(revision=lock["revision"], auditSha256=sha256(oracle / "report.json"),
                  implementationSha256=sha256(PACKAGE / "vendor/xwork.h"), sdkSha256=unit["coreSha256"],
                  headers=headers, linkDependencies={k: unit["providers"][k] for k in DEPENDENCIES if unit["providers"][k]},
                  counts=proof["counts"], codecFields=fields, configFields=config, constants=constants,
                  mapping=mapping, unmapped=sorted(set(unit["exports"]) - mapping.keys()), sourceSha256=sha256(source),
                  probeSha256=sha256(abi), codec=dict(exports=unit["exports"], internal=unit["internalDefinitions"],
                      resident=unit["providers"]["host"], inlineTimer=True,
                      mingwSnprintf="__mingw_snprintf" in unit["other"], mingwVsnprintf="__mingw_vsnprintf" in unit["other"]))
    write_text(out / "report.json", json.dumps(report, indent=2, sort_keys=True) + "\n")
    return report


def check_installed(root):
    for name in PEERS:
        pkg, original = root / name, BINDINGS / name
        artifacts(pkg)
        for path in (f"vendor/{name}.h", "vendor/LICENSE"):
            if sha256(pkg / path) != sha256(original / path):
                raise ValueError(f"wrong {name} input {path}")
    for folder in ("examples", "include", "src"):
        for path in (PACKAGE / folder).glob("*"):
            if path.is_file() and sha256(path) != sha256(root / "xwork" / folder / path.name):
                raise ValueError(f"stale xwork file {path}")


def check(xl, out, source):
    if not source:
        check_installed(xl.parent / "extlibs")
    if {f.stem for f in (PACKAGE / "examples").glob("*.xl")} != EXAMPLES.keys():
        raise ValueError("missing xwork example or expectation")
    verify(xl, out, source, 420, source_root=PACKAGE, peers=PEERS, contracts=CONTRACTS,
           examples=EXAMPLES, native_controls=CONTROLS)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.source)
