"""Audit POP3 wire mappings and exercise the XMail dependency through real packages."""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess

from check_xhttp_client import BINDINGS, verify
from check_xjwt import run, sha256
from check_xmail_content import check_installed as check_mail
from check_xmail_products import HOST, locked_inputs, resident_symbols
from stage_xjwt_dynamic import write_text, xrt_imports
from stage_xrt_native import header_contract_sha256
from xrt_declaration_probe import declaration_probe, field_names

PACKAGE = BINDINGS / "xpop3"
MAIL = BINDINGS / "xmail"
PEERS = ("xmail", "xpop3")
CONTRACTS = {
    "wire_contract": "xpop3 line ranges, 64-bit counts and capability lookup passed",
    "wire_buffer": "xpop3 buffer borrows release on success and error",
    "wire_command": "xpop3 owned lines, binary arguments and 512-byte bound passed",
    "wire_failures": "xpop3 malformed lines, integer overflow, UIDL bounds and retry passed",
    "wire_allocations": "xpop3 allocation-free reads and command failure recovery passed"
}
EXAMPLES = {
    "reply_line": "4 5",
    "mailbox_size": "12 4096",
    "capability_line": "4 3",
    "command_line": "LIST 2"
}
DEPENDENCY = {"name": "xmail", "version": "1.0.0", "abiVersion": "1"}
RECORDS = {"Reply": "ReplyView", "Stat": "Stat", "List": "ListView", "Uidl": "UidlView", "Capability": "CapabilityView"}


def wire(items):
    return {key: v for key, v in items.items() if "if defined(XPOP3_FEATURE_POP3)" in v[0]["guards"]}


def mail_detail(source):
    """Take the exact upstream internal header without a second copy of XMail code."""
    start = source.index(b"/* internal: extlibs/xmail/src/internal/xrt_mail.h */")
    end = source.index(b"/* internal: extlibs/xmail/src/internal/xrt_mail_net.h */", start)
    return source[start:source.rindex(b"#endif\n", start, end) + len(b"#endif\n")]


def dependency_headers(mail, locked):
    headers = ["include/xlang_xmail.h", "include/xlang_xmail_detail.h", "vendor/xmail.h"]
    if (mail / headers[2]).read_bytes() != locked or (mail / headers[1]).read_bytes() != mail_detail(locked):
        raise ValueError("XMail header or inline dependency differs from the locked bytes")
    modules = json.loads((mail / "xlang.package.json").read_bytes())["artifact"]["xrtModules"]
    return {"modules": modules, "files": {p: sha256(mail / p) for p in headers}}


def expected_api():
    for stem, result in RECORDS.items():
        for t in ("bytes", "Buffer", "string"):
            method = stem[0].lower() + stem[1:] + "Parse"
            yield stem + "Parse", f'@c_span(0,"const char*","size_t") @c_output(2,1) func {method}({t} line) as {result}'
    yield "Capability", "@c_text_view(0) func capability(string name) as c_uint"
    yield "SaslMechanism", "@c_text_view(0) func saslMechanism(string name) as c_uint"
    prefix = '@c_text_view(0) @c_span(1,"const char*","size_t") @c_output_'
    yield "Command", prefix + 'text(3,4,"char*","size_t","xrt",0,utf8) func command(string verb, string arguments="") as string'
    yield "Command", prefix + 'bytes(3,4,"char*","size_t","xrt",0) func command(string verb, bytes arguments) as bytes'


def language_mapping(source, header, table):
    if not source.startswith("import xmail\n") or source.count("export class Pop3\n") != 1:
        raise ValueError("expected XMail initialization and Pop3 methods")
    expected = []
    mapping = {}
    for suffix, signature in expected_api():
        name = "xrtPop3" + suffix
        direct = suffix in ("Capability", "SaslMechanism")
        symbol = name if direct else "xl6Pop3" + suffix
        expected.append(f'    static extern "{symbol}" @header("xlang_xpop3.h") @no_raise {signature}')
        row = mapping.setdefault(name, {"direct": direct, "symbol": symbol, "overloads": []})
        row["overloads"].append(signature)
        if not direct:
            bodies = re.findall(rf"^static inline int {symbol}\([^{{]+\)\n\{{\n(.*?)^\}}", header, re.M | re.S)
            if len(bodies) != 1 or re.findall(r"\b(xrt\w+)\(", bodies[0]) != [name]:
                raise ValueError(f"unexpected native call for {symbol}")
    body = source.split("export class Pop3\n")[1]
    if [s for s in body.splitlines() if s.strip()] != [*expected, "end"]:
        raise ValueError("unexpected Pop3 signature or ownership mapping")
    if set(mapping) | {"xrtPop3CommandWrite"} != wire(table["functions"]).keys():
        raise ValueError("POP3 wire coverage changed")
    values = re.findall(r"^export const c_uint (\w+) = (\d+)$", source, re.M)
    constants = {k: int(v) for k, v in values}
    if len(constants) != len(values) or constants.keys() != wire(table["macros"]).keys():
        raise ValueError("unexpected POP3 constants")
    return mapping, constants


def audit(xrt, sdk, out):
    out.mkdir(parents=True)
    lock, tables = locked_inputs(xrt, out)
    table = tables["xpop3"]
    if sha256(PACKAGE / "vendor/xpop3.h") != sha256(out / "xpop3.h"):
        raise ValueError("unexpected XPOP3 implementation")
    for item in [lock["rootLicense"], *lock["products"]["xpop3"]["licenses"]]:
        if sha256(PACKAGE / "vendor" / Path(item["path"]).name) != item["sha256"]:
            raise ValueError("unexpected XPOP3 license")
    manifest = json.loads((PACKAGE / "xlang.package.json").read_bytes())
    if manifest["dependencies"] != [DEPENDENCY] or manifest["artifact"] != {
        "kind": "source", "cSources": ["native/xpop3.c"], "xlSources": ["src/wire.xl"],
        "includeDirs": ["include"], "xrtModules": ["XRT_MODULE_CORE"]
    }:
        raise ValueError("unexpected XPOP3 source manifest")
    mail = dependency_headers(MAIL, (out / "xmail.h").read_bytes())
    mapping, constants = language_mapping((PACKAGE / "src/wire.xl").read_text(encoding="utf8"),
                                          (PACKAGE / "include/xlang_xpop3.h").read_text(encoding="utf8"), table)
    keys = ("functions", "aliases", "records", "macros", "enumerators", "callbacks", "callbackFields")
    selected = {key: wire(table[key]) for key in keys}
    fields = {key: list(field_names(rows[0]["fieldDeclarations"])) for key, rows in selected["records"].items()}
    unit = PACKAGE / "native/xpop3.c"
    probe = out / "probe.c"
    write_text(probe, declaration_probe(selected, constants, include='#include "xlang_xpop3.h"', api="XRT_API"))
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", sdk,
             "-I", PACKAGE / "include", "-I", MAIL / "include", *("-D" + key for key in mail["modules"])]
    env = dict(os.environ)
    run([*flags, "-fsyntax-only", probe], out, env)
    obj = out / "wire.o"
    run([*flags, "-c", unit, "-o", obj], out, env)
    symbols = run(["nm", "-g", "--defined-only", obj], out, env)
    exports = sorted(set(re.findall(r"^\w+\s+T\s+(\S+)$", symbols, re.M)))
    imports = xrt_imports(obj, out, env)
    if exports != sorted(selected["functions"]) or imports != ["xrtFree", "xrtMalloc", "xrtSetErrorInfo"]:
        raise ValueError(f"review wire exports or imports {exports}, {imports}")
    if not resident_symbols().issuperset(imports):
        raise ValueError("missing POP3 provider imports")
    result = dict(revision=lock["revision"], implementationSha256=sha256(out / "xpop3.h"),
                  sdkSha256=sha256(sdk / "xrt.h"), hostSha256=sha256(HOST), headers={"xmail": mail},
                  inventorySha256=sha256(out / "xpop3.json"), probeSha256=sha256(probe), unitSha256=sha256(unit),
                  compiler=run(["gcc", "--version"], out, env).splitlines()[0],
                  counts={key: len(table[key]) for key in keys}, selected={key: len(selected[key]) for key in keys},
                  codecFields=fields, mapping=mapping, constants=constants,
                  codec=dict(exports=exports, resident=imports, objectSha256=sha256(obj)),
                  unmapped=sorted(table["functions"].keys() - mapping.keys()))
    write_text(out / "report.json", json.dumps(result, indent=2, sort_keys=True) + "\n")
    return result


def check_installed(packages):
    check_mail(packages / "xmail")
    package = packages / "xpop3"
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    mail = dependency_headers(packages / "xmail", (MAIL / "vendor/xmail.h").read_bytes())
    digest = header_contract_sha256(sha256(package / "vendor/xpop3.h"), {"xmail": mail})
    contract = (package / "include/xpop3_host_sha.h").read_text(encoding="utf8")
    if f'#define XL6_XPOP3_SHA256 "{digest}"' not in contract.splitlines():
        raise ValueError("installed XMail headers do not match XPOP3 provider")
    if manifest["dependencies"] != [DEPENDENCY]:
        raise ValueError("unexpected installed XMail dependency")
    for name in ("src/wire.xl", "include/xlang_xpop3.h", "vendor/xpop3.h", "vendor/LICENSE", "README.md",
                 *(f"examples/{name}.xl" for name in EXAMPLES)):
        if sha256(packages / "xpop3" / name) != sha256(PACKAGE / name):
            raise ValueError(f"restage XPOP3 before testing {name}")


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
            check_installed(xl.parent / "extlibs")
        audit(args.xrt.resolve(), xl.parent / "include", out / "audit")
        verify(xl, out / "runs", args.source, 180, source_root=PACKAGE, peers=PEERS,
               contracts=CONTRACTS, examples=EXAMPLES)
    except (ValueError, KeyError, OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"XPOP3 verification failed: {error}\n")


if __name__ == "__main__":
    main()
