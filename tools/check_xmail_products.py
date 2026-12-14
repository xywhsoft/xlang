"""Compile the pinned mail family independently and audit the offline xmail candidate.

The full objects are diagnostic. Their private dependencies are reported, never
silently resolved against a second copy of Core or shipped as language packages.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from check_xjwt import ROOT, run, sha256
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, inventory, render
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text, xrt_imports
from xrt_declaration_probe import declaration_probe


PRODUCTS = ("xmail", "xsmtp", "xpop3", "ximap")
PACKAGE = ROOT / "lib/bindings/xmail"
NETWORK = {"xrtMailNetConfigInit", "xrtMailNetConfigValid"}
DEADLINES = ("__xrtNetConnect", "__xrtNetStreamWait", "__xrtNetStreamRecv")
HOST = ROOT / "src/runtime/xl6_host_xrt_symbols.h"


def locked_inputs(xrt, out):
    lock = json.loads(BASELINE.read_bytes())
    index = json.loads(DEFAULT_OUT.read_bytes())
    revision = lock["revision"]
    if revision != index["revision"]:
        raise ValueError("rebuild the XRT declaration inventory")
    headers = [lock["products"][name][kind] for name in PRODUCTS
               for kind in ("implementationHeader", "declarationHeader", "manifest")]
    blobs = read_blobs(xrt, revision, [item["path"] for item in headers])
    for item in headers:
        if hashlib.sha256(blobs[item["path"]]).hexdigest() != item["sha256"]:
            raise ValueError(f"stale lock for {item['path']}")
    tables = {}
    for name in PRODUCTS:
        product = lock["products"][name]
        (out / (name + ".h")).write_bytes(blobs[product["implementationHeader"]["path"]])
        header = product["declarationHeader"]
        table = dict(product=name, revision=revision, header=header, **inventory(blobs[header["path"]].decode("utf8")))
        path = out / (name + ".json")
        path.write_bytes(render(table))
        if sha256(path) != index["products"][name]["inventorySha256"]:
            raise ValueError(f"stale inventory for {name}")
        tables[name] = table
    if (sha256(PACKAGE / "vendor/xmail.h") != sha256(out / "xmail.h") or
            sha256(PACKAGE / "vendor/LICENSE") != lock["rootLicense"]["sha256"]):
        raise ValueError("unexpected vendored xmail source or license")
    return lock, tables


def full_source(name, out, sdk):
    # These declaration-only slices are generated in the diagnostic directory.
    # Do not substitute relative timeouts for absolute deadlines.
    mail = (out / "xmail.h").read_text(encoding="utf8")
    modules = ("xmail",) if name == "xmail" else ("xmail", name)
    macros = {key for part in modules for key in re.findall(
        r"^#define (XRT_MODULE_\w+)", (out / (part + ".h")).read_text(encoding="utf8"), re.M)}
    lines = ["#define " + key for key in sorted(macros)] + ["#include <xrt.h>"]
    if name == "xmail":
        core = (sdk / "xrt.h").read_text(encoding="utf8")
        for symbol in DEADLINES:
            declaration, = re.findall(r"^XRT_API \S+ " + symbol + r"\([^;{}]+\);", core, re.M)
            if "double iDeadline" not in declaration:
                raise ValueError(f"review changed Core deadline contract: {symbol}")
            lines.append(declaration)
    else:
        lines.extend(['#define XMAIL_MODULE_ALL', '#include "xmail.h"',
                      mail[mail.index("/* internal:"):mail.index("/* source:")]])
    lines.extend(["#define " + name.upper() + "_MODULE_ALL", "#define " + name.upper() + "_IMPLEMENTATION",
                  '#include "' + name + '.h"'])
    return "\n".join(lines) + "\n"


def language_mapping(table):
    source = (PACKAGE / "src/mail.xl").read_text(encoding="utf8")
    adapter = (PACKAGE / "include/xlang_xmail.h").read_text(encoding="utf8")
    mapping = {}
    for line in source.splitlines():
        if not line.startswith("export extern "):
            continue
        symbol, method = re.fullmatch(r'export extern "(\w+)" .* func (\w+)\(.*', line).groups()
        name = "xrtMail" + method[0].upper() + method[1:]
        if name not in table["functions"] or name in mapping:
            raise ValueError(f"unmatched or duplicate mail declaration: {line}")
        if symbol == name:
            kind = "direct"
        elif symbol == "xl6" + name[3:] and re.search(
                rf"static inline int {symbol}\([^{{]+\{{\s*\*output = {name}\(", adapter):
            kind = "pointer and length to owned output"
        else:
            raise ValueError(f"unexpected mail adapter: {symbol}")
        mapping[name] = {"member": method, "binding": kind}
    constants = {}
    for line in source.splitlines():
        if line.startswith("export const "):
            key, value = re.fullmatch(r"export const c_u?int (\w+) = (\d+)", line).groups()
            if key in constants or key not in table["enumerators"]:
                raise ValueError(f"unexpected or repeated mail constant: {key}")
            constants[key] = int(value)
    if not constants or not mapping or mapping.keys() & NETWORK:
        raise ValueError("incomplete or out-of-scope offline surface")
    return mapping, constants


def audit(xrt, sdk, out):
    out.mkdir(parents=True, exist_ok=False)
    lock, tables = locked_inputs(xrt, out)
    resident = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))
    mapping, constants = language_mapping(tables["xmail"])
    env = dict(os.environ)
    flags = ["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O2", "-I", sdk]
    proof = {"revision": lock["revision"], "sdkSha256": sha256(sdk / "xrt.h"), "hostSha256": sha256(HOST),
             "compiler": run(["gcc", "--version"], out, env).splitlines()[0], "products": {},
             "scope": "compiler ABI probes and relocatable objects only, no provider or delivery credit"}

    def compile_object(name, source, extra=()):
        obj = out / (name + ".o")
        run([*flags, *extra, "-c", source, "-o", obj], out, env)
        exports = set(re.findall(r"^\w+\s+T\s+((?:__)?xrt\w+)$", run(
            ["nm", "-g", "--defined-only", obj], out, env), re.M))
        return exports, set(xrt_imports(obj, out, env)), sha256(obj)

    mail_symbols = set()
    for name, table in tables.items():
        source = out / (name + ".c")
        write_text(source, full_source(name, out, sdk))
        abi = out / (name + "_abi.c")
        write_text(abi, declaration_probe(table, constants if name == "xmail" else {},
                                          include=f'#include "{name}.c"', api="XRT_API"))
        run([*flags, "-fsyntax-only", abi], out, env)
        exports, imports, digest = compile_object(name, source)
        public = {key for key in exports if key.startswith("xrt")}
        if delta := public ^ table["functions"].keys():
            raise ValueError(f"public symbol drift in {name}: {sorted(delta)}")
        deps = imports & mail_symbols
        if name == "xmail":
            mail_symbols = exports
        if missing := (imports - deps - resident) & {k for k in imports if k.startswith("__xrtMail")}:
            raise ValueError(f"unresolved mail functions in {name}: {sorted(missing)}")
        proof["products"][name] = {
            "sourceSha256": sha256(out / (name + ".h")), "inventorySha256": sha256(out / (name + ".json")),
            "probeSha256": sha256(abi), "unitSha256": sha256(source), "objectSha256": digest,
            "counts": {k: len(table[k]) for k in ("functions", "aliases", "records", "macros",
                                                   "enumerators", "callbacks", "callbackFields")},
            "fields": sum(len(rows[0].get("fieldDeclarations", [])) for rows in table["records"].values()),
            "xmailImports": sorted(deps), "missingResident": sorted(imports - deps - resident),
            "unmapped": sorted(public - (mapping.keys() if name == "xmail" else set()))}

    artifact = json.loads((PACKAGE / "xlang.package.json").read_bytes())["artifact"]
    options = ["-I", PACKAGE / "include", *("-D" + key for key in artifact["xrtModules"])]
    exports, imports, digest = compile_object("offline", PACKAGE / "native/xmail.c", options)
    public = {key for key in exports if key.startswith("xrt")}
    if delta := public ^ (tables["xmail"]["functions"].keys() - NETWORK):
        raise ValueError(f"unexpected offline API: {sorted(delta)}")
    if missing := imports - resident:
        raise ValueError(f"offline object lacks resident symbols: {sorted(missing)}")
    proof["offline"] = {"exports": sorted(public), "resident": sorted(imports), "objectSha256": digest,
                        "mapping": mapping, "constants": constants}
    path = out / "report.json"
    write_text(path, json.dumps(proof, indent=2, sort_keys=True) + "\n")
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("--xrt", "--sdk", "--out"):
        parser.add_argument(arg, type=Path, required=True)
    args = parser.parse_args()
    try:
        print(audit(args.xrt.resolve(), args.sdk.resolve(), args.out.resolve()))
    except (OSError, KeyError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"mail product audit failed: {error}\n")


if __name__ == "__main__":
    main()
