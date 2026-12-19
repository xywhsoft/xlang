"""Check source and installed providers for protocols using XMail wire primitives."""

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
from stage_xjwt_dynamic import undefined_symbols, write_text, xrt_imports
from stage_xrt_native import header_contract_sha256
from xrt_declaration_probe import declaration_probe, field_names

MAIL = BINDINGS / "xmail"
DEPENDENCY = {"name": "xmail", "version": "1.0.0", "abiVersion": "1"}


def mail_detail(source):
    """Take the exact upstream internal header without a second XMail translation unit."""
    start = source.index(b"/* internal: extlibs/xmail/src/internal/xrt_mail.h */")
    end = source.index(b"/* source: extlibs/xmail/src/mail/mail_core.c */", start)
    return source[start:source.rindex(b"#endif\n", start, end) + len(b"#endif\n")]


def dependency_headers(mail, locked, extra=()):
    headers = ["include/xlang_xmail.h", "include/xlang_xmail_detail.h", "vendor/xmail.h"]
    if (mail / headers[2]).read_bytes() != locked or (mail / headers[1]).read_bytes() != mail_detail(locked):
        raise ValueError("XMail header or inline dependency differs from the locked bytes")
    headers.extend(extra)
    modules = json.loads((mail / "xlang.package.json").read_bytes())["artifact"]["xrtModules"]
    return {"modules": modules, "files": {p: sha256(mail / p) for p in headers}}


def verify_writer(name, body):
    """The writer must preserve the byte count before the language call unwinds."""
    if not name.endswith("Write"):
        return
    invoke = re.search(rf"\bint ok = {name}\([^;]*output, capacity, length\);", body)
    if (not invoke or "*length = SIZE_MAX;" not in body[:invoke.start()]
            or body[invoke.end():].strip() != "return xl6MailRecordWrite(report, ok, *length);"):
        raise ValueError(f"invalid caller buffer or write report for {name}")


def audit(xrt, sdk, out, package, wire, language_mapping, *, session=None):
    product = package.name
    out.mkdir(parents=True)
    lock, tables = locked_inputs(xrt, out)
    table = tables[product]
    if sha256(package / f"vendor/{product}.h") != sha256(out / f"{product}.h"):
        raise ValueError(f"unexpected {product} implementation")
    for item in [lock["rootLicense"], *lock["products"][product]["licenses"]]:
        if sha256(package / "vendor" / Path(item["path"]).name) != item["sha256"]:
            raise ValueError(f"unexpected {product} license")
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    expected = session.artifact(package) if session else {
        "kind": "source", "cSources": [f"native/{product}.c"], "xlSources": ["src/wire.xl"],
        "includeDirs": ["include"], "xrtModules": ["XRT_MODULE_CORE"]
    }
    if manifest["dependencies"] != [DEPENDENCY] or manifest["artifact"] != expected:
        raise ValueError(f"unexpected {product} source manifest")
    locked = (out / "xmail.h").read_bytes()
    mail = dependency_headers(MAIL, locked, session.HEADERS if session else ())
    mapping, constants = language_mapping((package / "src/wire.xl").read_text(encoding="utf8"),
                                          (package / f"include/xlang_{product}.h").read_text(encoding="utf8"), table)
    keys = ("functions", "aliases", "records", "macros", "enumerators", "callbacks", "callbackFields")
    selected = {key: table[key] if session else wire(table[key]) for key in keys}
    if session:
        more, values = session.language_mapping(package, tables)
        mapping.update(more)
        constants.update(values)
        if (mapping.keys() != table["functions"].keys() or
                constants.keys() != set(table["macros"]) | set(table["enumerators"])):
            raise ValueError(f"incomplete {product} session surface")
    # Keep enum size and alignment in the loader contract. The declaration probe
    # checks each enumerator value separately, with no offsetof on an enum.
    fields = {key: [] if rows[0]["kind"] == "enum" else list(field_names(rows[0]["fieldDeclarations"]))
              for key, rows in selected["records"].items()}
    unit = package / f"native/{product}.c"
    probe = out / "probe.c"
    write_text(probe, declaration_probe(selected, constants, include=f'#include "xlang_{product}.h"', api="XRT_API"))
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", sdk,
             "-I", package / "include", "-I", MAIL / "include", *("-D" + key for key in mail["modules"])]
    env = dict(os.environ)
    run([*flags, "-fsyntax-only", probe], out, env)
    obj = out / "wire.o"
    run([*flags, "-c", unit, "-o", obj], out, env)
    symbols = run(["nm", "-g", "--defined-only", obj], out, env)
    exports = sorted(set(re.findall(r"^\w+\s+T\s+(\S+)$", symbols, re.M)))
    imports = xrt_imports(obj, out, env)
    extra, codec = {}, {}
    if session:
        names = undefined_symbols(run(["nm", "-u", obj], out, env))
        imports, extra, codec = session.provider(MAIL, locked, names, imports, exports, selected["functions"])
        exports = sorted(selected["functions"])
    elif exports != sorted(selected["functions"]) or imports != ["xrtFree", "xrtMalloc", "xrtSetErrorInfo"]:
        raise ValueError(f"review wire exports or imports {exports}, {imports}")
    if not resident_symbols().issuperset(imports):
        raise ValueError("missing protocol provider imports")
    result = dict(revision=lock["revision"], implementationSha256=sha256(out / f"{product}.h"),
                  sdkSha256=sha256(sdk / "xrt.h"), hostSha256=sha256(HOST), headers={"xmail": mail},
                  inventorySha256=sha256(out / f"{product}.json"), probeSha256=sha256(probe), unitSha256=sha256(unit),
                  compiler=run(["gcc", "--version"], out, env).splitlines()[0],
                  counts={key: len(table[key]) for key in keys}, selected={key: len(selected[key]) for key in keys},
                  codecFields=fields, mapping=mapping, constants=constants,
                  codec=dict(exports=exports, resident=imports, objectSha256=sha256(obj), **codec), **extra,
                  unmapped=sorted(table["functions"].keys() - mapping.keys()))
    write_text(out / "report.json", json.dumps(result, indent=2, sort_keys=True) + "\n")
    return result


def check_installed(packages, source, examples, *, session=None):
    product = source.name
    check_mail(packages / "xmail")
    package = packages / product
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    if session:
        session.check_installed(package, source, manifest)
    mail = dependency_headers(packages / "xmail", (MAIL / "vendor/xmail.h").read_bytes(),
                              session.HEADERS if session else ())
    digest = header_contract_sha256(sha256(package / f"vendor/{product}.h"), {"xmail": mail})
    contract = (package / f"include/{product}_host_sha.h").read_text(encoding="utf8")
    if f'#define XL6_{product.upper()}_SHA256 "{digest}"' not in contract.splitlines():
        raise ValueError("installed XMail headers do not match protocol provider")
    if manifest["dependencies"] != [DEPENDENCY]:
        raise ValueError("unexpected installed XMail dependency")
    for name in ("src/wire.xl", f"include/xlang_{product}.h", f"vendor/{product}.h", "vendor/LICENSE", "README.md",
                 *(f"examples/{name}.xl" for name in examples)):
        if sha256(packages / product / name) != sha256(source / name):
            raise ValueError(f"restage {product} before testing {name}")


def run_cli(description, package, audit, check_installed, contracts, examples, *, selection=None):
    parser = argparse.ArgumentParser(description=description)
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
        verify(xl, out / "runs", args.source, 180, source_root=package, peers=("xmail", package.name),
               contracts=contracts, examples=examples)
        if selection:
            for case in (*contracts, *examples):
                selection(out / "runs", case, args.source)
    except (ValueError, KeyError, OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"{package.name} verification failed: {error}\n")
