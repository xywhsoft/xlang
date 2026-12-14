"""Audit all xredis declarations and run the command binding on a real xlang toolchain."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from check_xhttp_client import BINDINGS, verify
from check_xjwt import ROOT, run, sha256
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, inventory, render
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text, xrt_imports
from xrt_declaration_probe import declaration_probe


PACKAGE = BINDINGS / "xredis"
HOST = ROOT / "src/runtime/xl6_host_xrt_symbols.h"
CONTRACTS = {"command_contract": "xredis binary command and prefix checks passed",
             "command_failures": "xredis command errors and retry passed",
             "command_allocations": "xredis allocation recovery passed"}
EXAMPLES = {"ping": "PING 14", "binary_set": "SET 31"}


def lock_inputs(xrt, out):
    lock, index = (json.loads(p.read_bytes()) for p in (BASELINE, DEFAULT_OUT))
    product = lock["products"]["xredis"]
    header = product["declarationHeader"]
    revision = lock["revision"]
    if revision != index["revision"]:
        raise ValueError("rebuild the XRT inventory")
    items = [product["implementationHeader"], header, product["manifest"], lock["rootLicense"]]
    blobs = read_blobs(xrt, revision, [item["path"] for item in items])
    for item in items:
        if hashlib.sha256(blobs[item["path"]]).hexdigest() != item["sha256"]:
            raise ValueError(f"unexpected upstream input: {item['path']}")
    for key in (items[0], items[-1]):
        if sha256(PACKAGE / "vendor" / Path(key["path"]).name) != key["sha256"]:
            raise ValueError(f"restage upstream file: {key['path']}")
    table = dict(product="xredis", revision=revision, header=header, **inventory(blobs[header["path"]].decode("utf8")))
    path = out / "xredis.json"
    path.write_bytes(render(table))
    if sha256(path) != index["products"]["xredis"]["inventorySha256"]:
        raise ValueError("xredis inventory changed")
    return table


def audit(xrt, sdk, out):
    out.mkdir(parents=True)
    table = lock_inputs(xrt, out)
    env = dict(os.environ)
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", sdk, "-I", PACKAGE / "include"]
    language = (PACKAGE / "src/command.xl").read_text(encoding="utf8")
    constants = dict(re.findall(r"^export const c_int (XREDIS_\w+) = (\d+)$", language, re.M))
    command = {key for key in table["enumerators"] if key.startswith("XREDIS_COMMAND_")}
    if not command or constants.keys() != command:
        raise ValueError("incomplete command constants")
    adapter = (PACKAGE / "include/xlang_xredis.h").read_text(encoding="utf8")
    mapping = {}
    for name, method in (("xredisCommandSize", "size"), ("xredisCommandWrite", "write")):
        widened = name.replace("xredis", "xl6Redis")
        if (not re.search(rf'static extern "{widened}" .* func {method}\(.*\) as c_size$', language, re.M)
                or not re.search(rf'static inline int {widened}\([^{{]+\)\s*{{\s*return {name}\(', adapter)):
            raise ValueError(f"missing command binding: {name}")
        mapping[name] = "Command." + method

    single = (PACKAGE / "vendor/xredis.h").read_text(encoding="utf8")
    # The feature table normally precedes declarations in an upstream build.
    modules = sorted(set(re.findall(r"^#define (XRT_MODULE_\w+)", single, re.M)))
    full = out / "full.c"
    write_text(full, "".join("#define " + key + "\n" for key in modules) +
               '#include <xrt.h>\n#define XREDIS_MODULE_ALL\n#define XREDIS_IMPLEMENTATION\n#include "../vendor/xredis.h"\n')
    probe = out / "abi.c"
    write_text(probe, declaration_probe(table, constants, include='#include "full.c"', api="XREDIS_API"))
    run([*flags, "-fsyntax-only", probe], out, env)
    catalog = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))

    def compile_object(source, obj, options, expected):
        run([*flags, *options, "-c", source, "-o", obj], out, env, timeout=240)
        symbols = run(["nm", "-g", "--defined-only", obj], out, env)
        public = set(re.findall(r"^\w+\s+T\s+(xredis[A-Z]\w+)$", symbols, re.M))
        if delta := public ^ expected:
            raise ValueError(f"unexpected exports in {obj.name}: {sorted(delta)}")
        imports = xrt_imports(obj, out, env)
        return dict(exports=sorted(public), resident=sorted(catalog.intersection(imports)),
                    missing=sorted(set(imports) - catalog), objectSha256=sha256(obj))

    complete = compile_object(full, out / "full.o", [], table["functions"].keys())
    manifest = json.loads((PACKAGE / "xlang.package.json").read_bytes())
    options = ["-D" + key for key in manifest["artifact"]["xrtModules"]]
    candidate = compile_object(PACKAGE / "native/xredis.c", out / "command.o", options, mapping.keys())
    if candidate["missing"]:
        raise ValueError("command module requires missing host symbols")
    result = dict(revision=table["revision"], sdkSha256=sha256(sdk / "xrt.h"), hostSha256=sha256(HOST),
                  inventorySha256=sha256(out / "xredis.json"), probeSha256=sha256(probe), unitSha256=sha256(full),
                  compiler=run(["gcc", "--version"], out, env).splitlines()[0], coreModules=modules,
                  counts={key: len(table[key]) for key in ("functions", "aliases", "records", "macros",
                                                           "enumerators", "callbacks", "callbackFields")},
                  fields=sum(len(r[0].get("fieldDeclarations", [])) for r in table["records"].values()),
                  diagnostic=complete, command=candidate, mapping=mapping, constants=constants,
                  unmapped=sorted(table["functions"].keys() - mapping.keys()))
    write_text(out / "report.json", json.dumps(result, indent=2, sort_keys=True) + "\n")
    return result


def check_installed(package):
    for name in ("src/command.xl", "include/xlang_xredis.h", "vendor/xredis.h", "vendor/LICENSE",
                 *(f"examples/{name}.xl" for name in EXAMPLES)):
        if sha256(package / name) != sha256(PACKAGE / name):
            raise ValueError(f"restage the native xredis package before testing {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("xl", "out", "xrt"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    xl, out = args.xl.resolve(), args.out.resolve()
    try:
        out.mkdir(parents=True)
        if not args.source:
            check_installed(xl.parent / "extlibs/xredis")
        audit(args.xrt.resolve(), xl.parent / "include", out / "audit")
        verify(xl, out / "runs", args.source, 180, source_root=PACKAGE, peers=("xredis",),
               contracts=CONTRACTS, examples=EXAMPLES)
    except (ValueError, KeyError, OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xredis verification failed: {error}\n")


if __name__ == "__main__":
    main()
