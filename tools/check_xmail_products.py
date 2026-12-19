"""Compile the pinned mail family independently and audit the xmail candidate.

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
from generate_xmail_compose import descriptor, generate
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


def stream_mapping(table, source, adapter):
    callback = table["callbacks"].get("xmailwriteproc", [])
    if len(callback) != 1 or callback[0]["declaration"] != "typedef bool (*xmailwriteproc)(xbytesview Data, ptr pUserData);":
        raise ValueError("unexpected xmail output callback ABI")
    for pattern in (
        r'export typedef WriteProc = func\(WriteChunk\) as bool$',
        r'export extern "const xbytesview\*" class WriteChunk .*@lifetime\("callback"\)',
        r'extern "xl6MailBuilderInit" .*@c_owned_callback\(0,-1,"XL6MailWriteOwner",0\).*init\(WriteProc sink\)',
        r'extern "xl6MailDotWriterWrite" .*@c_sync_callback\(1,-1,0,"last","xlang_xmail_stream.h"\).*WriteProc sink\)',
        r'extern "xl6MailDotWriterFinish" .*@c_sync_callback\(0,-1,0,"last","xlang_xmail_stream.h"\).*WriteProc sink\)',
    ):
        if not re.search(pattern, source, re.M):
            raise ValueError(f"invalid stream callback binding: {pattern}")
    for pattern in (
        r'xl6MailBuilderInit\([^;{]*\)\s*\{(?:(?!\n\}).)*?!owner->Hold\(owner->reference.Data\)',
        r'xl6MailDropBuilder\([^;{]*\)\s*\{[^}]*owner->Owner.Drop\(owner->Owner.reference.Data\)',
        r'xl6MailBuilderPolicy\s*=\s*\{[^}]*\.TraceRaw\s*=\s*traceBuilder\b',
        r'traceBuilder\([^;{]*\)\s*\{[^}]*visit\(builder->Owner.reference, user\)',
        r'xrtMailBuilderInit\(&builder->Native, writeBuilderChunk, builder\)',
        r'xrtMailDotWriterWrite\(writer, data, xl6MailDeliverChunk, &target\)',
        r'xrtMailDotWriterFinish\(writer, xl6MailDeliverChunk, &target\)',
        r'xl6MailDeliverChunk\([^;{]*\)\s*\{[^}]*sink->Write\(&data, sink->Context\)',
        r'xrtMailComposeWrite\(message, xl6MailDeliverChunk, &sink, written\)',
    ):
        if not re.search(pattern, adapter, re.S):
            raise ValueError(f"invalid stream callback adapter: {pattern}")
    return {"xmailwriteproc": {"declaration": callback[0]["declaration"], "binding": "WriteProc",
                               "borrowed": "WriteChunk", "retained": ["Builder.init"],
                               "synchronous": ["DotWriter.write", "DotWriter.finish", "Message.composeWrite"]}}


def composition_mapping(table, source, adapter):
    if source.count(generate(table)) != 1:
        raise ValueError("stale message composition declarations")
    paths, *_ = descriptor(table)
    for symbol, call in (
        ("xl6MailMessageInit", "xrtMailMessageInit(&message)"),
        ("xl6MailCompose", "xrtMailCompose(message, size)"),
        ("xl6MailComposeWrite", "xrtMailComposeWrite(message, xl6MailDeliverChunk, &sink, written)"),
    ):
        body = re.search(rf"\b{symbol}\([^;{{]+\)\s*\{{(.*?)^\}}", adapter, re.M | re.S)
        if not body or call not in body[1]:
            raise ValueError(f"wrong native composition call in {symbol}")
    methods = {
        "xrtMailMessageInit": ("Message.create", "native defaults and empty managed inputs"),
        "xrtMailMessageValid": ("Message.valid", "direct predicate preserving mail validation errors"),
        "xrtMailCompose": ("Message.compose", "adopt XRT bytes and length"),
        "xrtMailComposeWrite": ("Message.composeWrite", "synchronous callback with success-only byte count"),
    }
    if methods.keys() - table["functions"].keys():
        raise ValueError("missing upstream message composition function")
    return {key: {"members": {member: kind}} for key, (member, kind) in methods.items()}, paths


NET_RECORDS = {
    "xnetstreamconfig": ("StreamConfig", "ReadSize ReadLimit WriteHighWater WriteLowWater WriteLimit "
                         "ConnectTimeout ReadMode NoDelay KeepAlive SendBuffer ReceiveBuffer"),
    "xnetdialconfig": ("DialConfig", "Stream Family Affinity Timeout FallbackDelay MaxAttempts"),
    "xtlsstreamconfig": ("TlsStreamConfig", "HandshakeTimeout CloseTimeout AsyncBytesLimit AsyncCountLimit AsyncBatch"),
    "XL6MailNetConfig": ("NetConfig", "Security LineLimit ReadChunk WriteChunk Dial TlsStream TlsTimeout"),
}


def network_mapping(table, source, adapter, artifact):
    """Check both overloads, nested values, managed borrows and the upstream projection."""
    for native, (alias, names) in NET_RECORDS.items():
        body = re.findall(rf'export extern "{native}" struct {alias} @header\("xlang_xmail_net.h"\)\n(.*?)^end$',
                          source, re.S | re.M)
        if len(body) != 1 or [line.split()[-1] for line in body[0].splitlines() if line.strip()] != names.split():
            raise ValueError(f"invalid mail network record {alias}")
    values = NET_RECORDS["XL6MailNetConfig"][1].split()
    members = table["records"]["xmailnetconfig"][0]["fieldDeclarations"]
    if ({name.split()[-1] for name in members} != set(values) | {"Engine", "Resolver", "Host", "Port", "Tls"}
            or any(f"cfg.{key} = options->{key};" not in adapter for key in values)
            or ", ".join("cfg." + key for key in values) not in " ".join(adapter.split())):
        raise ValueError("invalid network field projection")
    required = ("xl6NativeHandleAccessBeginV1", "xl6NetResolverHandlePolicyV1Get", "xl6ExecutionResourceEnterV1",
                "xl6ForeignNetClientVisitV1", "xl6ExecutionResourceLeaveV1", "xl6NativeHandleAccessEndV1",
                "xl6ErrorScopeBegin", "xl6ErrorScopeEnd")
    groups = artifact.get("cSourceGroups", [])
    if (len(groups) != 1 or groups[0]["source"] != "native/network.c"
            or set(groups[0]["providedSymbols"]) != {"xl6MailNetConfigValid", "xl6MailNetConfigValidDefault"}
            or "native/network.c" in artifact["cSources"] or artifact.get("runtimeSymbols")):
        raise ValueError("network adapter must be selected only by config validation")
    if set(groups[0]["requiredSymbols"]) != set(required) or any(name + "(" not in adapter for name in required):
        raise ValueError("missing mail borrowing or diagnostic scope")
    header = '@header("xlang_xmail_net.h") @no_raise '
    args = "NetEngine engine, NetResolver resolver, string host, c_ushort port, NetConfig config"
    invoke = header + "@c_text_view(2) @c_ref(4) func netConfigValid(" + args
    expected = [
        f'export extern "xl6MailNetConfigInit" {header}@c_output(0,1) func netConfigInit() as NetConfig',
        f'export extern "xl6MailNetConfigValidDefault" {invoke}) as bool',
        f'export extern "xl6MailNetConfigValid" {invoke}, TlsClientContext context) as bool',
    ]
    calls = [line for line in source.splitlines() if re.search(r"\bfunc netConfig(?:Init|Valid)\(", line)]
    if sorted(calls) != sorted(expected) or not NETWORK.issubset(table["functions"]):
        raise ValueError("invalid mail network entry points")
    for text in ("xrtMailNetConfigInit(&cfg);", "return xrtMailNetConfigValid(cfg);",
                 "return xl6MailNetConfigValid(engine, resolver, host, port, options, NULL);",
                 "cfg->Engine = engine;", "cfg->Tls = *session;", "cfg.Resolver = scope.resolver;",
                 "cfg.Port = port;", "cfg.Host = name;", "!memchr(host.Data, 0, host.Size)",
                 "context ? xrtValueObjectGet(context, key) : NULL, checkNetwork, &cfg"):
        if text not in adapter:
            raise ValueError("invalid network adapter: " + text)
    return {
        "xrtMailNetConfigInit": {"members": {"netConfigInit": "native defaults projected as values"}},
        "xrtMailNetConfigValid": {"members": {"netConfigValid": "borrow engine, resolver and optional TLS context"}},
    }


def language_mapping(table):
    artifact = json.loads((PACKAGE / "xlang.package.json").read_bytes())["artifact"]
    source = "\n".join((PACKAGE / f).read_text(encoding="utf8") for f in artifact["xlSources"])
    adapter = "\n".join(p.read_text(encoding="utf8") for p in sorted((PACKAGE / "include").glob("*.h")))
    sources = [*artifact["cSources"], *(group["source"] for group in artifact.get("cSourceGroups", []))]
    adapter += "\n" + "\n".join((PACKAGE / f).read_text(encoding="utf8") for f in sources)
    callbacks = stream_mapping(table, source, adapter)
    mapping, paths = composition_mapping(table, source, adapter)
    mapping.update(network_mapping(table, source, adapter, artifact))
    constants, fields = {}, {}
    owner = ""
    for raw in source.splitlines():
        line = raw.strip()
        if line.startswith("export const "):
            key, value = re.fullmatch(r"export const c_u?int (\w+) = (-?\d+)", line).groups()
            if key in constants or (key not in table["enumerators"] and key not in table["macros"]):
                raise ValueError(f"unexpected or repeated mail constant: {key}")
            constants[key] = int(value)
            continue
        if line == "end":
            owner = ""
        if record := re.match(r'export extern "(\w+)" struct (\w+) ', line):
            if record[1] in NET_RECORDS:
                continue
            if record[1] not in table["records"]:
                raise ValueError(f"unknown mail record: {record[1]}")
            continue
        if cls := re.match(r'export extern "(?:const )?\w+\*" class (\w+) ', line):
            owner = cls[1]
            if owner in fields:
                raise ValueError(f"duplicate mail view: {owner}")
            fields[owner] = {}
            continue
        if not (line.startswith("export extern ") or (owner and "extern " in line)):
            continue
        symbol, method = re.fullmatch(r'(?:export |static )?extern "(\w+)" .* (?:func|get) (\w+)\(.*', line).groups()
        member = owner + "." + method if owner else method
        if method in ("netConfigInit", "netConfigValid"):
            continue
        if method == "close" and symbol == "xl6ForeignViewCloseV1":
            if owner == "Tree":
                # Tree.close consumes the owner, also used by automatic
                # cleanup. A call on the parse rollback path alone is insufficient.
                if not all(re.search(pattern, text, re.S) for pattern, text in (
                    (r'class Tree [^\n]*@policy\("xl6MailTreePolicy"\)', source),
                    (r'xl6MailTreePolicy\s*=\s*\{[^}]*\.Destroy\s*=\s*destroyTree\b', adapter),
                    (r'static bool destroyTree\([^;{]*\)\s*\{[^}]*xl6MailTreeFree\(raw\)', adapter),
                    (r'void xl6MailTreeFree\([^;{]*\)\s*\{[^}]*xrtMailTreeFree\(tree\)', adapter),
                )) or "xrtMailTreeFree" not in table["functions"]:
                    raise ValueError("missing tree destructor")
                mapping["xrtMailTreeFree"] = {"members": {member: "checked root close and automatic destruction"}}
            continue
        if member == "WriteReport.open":
            if (symbol != "xl6MailWriteReportInit" or '@c_inplace("XL6MailWriteReport")' not in line
                    or "xl6MailWriteReportPolicy" not in adapter):
                raise ValueError("invalid write report factory")
            continue
        if member == "Param.data":
            if (symbol != "xl6MailParamData" or method in fields[owner] or
                    not re.search(r'\bxl6MailParamData\([^;{]+\)\s*\{[^}]*return xrtValueRetain\(owner->Data\);', adapter)):
                raise ValueError("invalid parameter data getter")
            fields[owner][method] = "Data"
            continue
        if owner and ("@c_field" in line or 'bytes_view"' in line or 'owner_view"' in line or f" get {method}(" in line):
            if method in fields[owner]:
                raise ValueError(f"duplicate getter: {member}")
            if "@c_field" in line:
                access = symbol
            elif member == "WriteChunk.copy":
                if not re.search(rf"\b{symbol}\(const xbytesview\* chunk\)\s*\{{\s*return \*chunk;\s*\}}", adapter):
                    raise ValueError("unmatched mail chunk getter")
                access = "Data,Size"
            elif member == "Builder.tail":
                if not re.search(rf"\b{symbol}\([^;{{]+\)\s*\{{\s*return \(xbytesview\)\{{builder->Tail, builder->TailSize\}};", adapter):
                    raise ValueError("unmatched mail tail getter")
                access = "Tail,TailSize"
            else:
                field = re.search(rf"\b{symbol}\([^;{{]+\)\s*\{{(?:(?!^\}}).)*?\breturn [^;]*?->([\w.]+)",
                                  adapter, re.S | re.M)
                if not field:
                    raise ValueError(f"unmatched mail getter {symbol}")
                access = field[1]
            fields[owner][method] = access
            continue

        # A derived cursor retains the same input and enters the same C initializer.
        if owner:
            prefix = owner.removesuffix("View").removesuffix("Cursor")
            if method in ("headerCursor", "multipartCursor"):
                prefix = method[0].upper() + method[1:-6]
                name = "xrtMail" + prefix + "CursorInit"
            elif method == "open":
                name = "xrtMail" + prefix + "CursorInit"
            else:
                name = "xrtMail" + prefix + method[0].upper() + method[1:]
        else:
            name = "xrtMail" + ("AddressValid" if method == "addressParts" else method[0].upper() + method[1:])
        if name not in table["functions"]:
            raise ValueError(f"unmatched mail declaration: {line}")
        if symbol == name:
            kind = "direct"
        else:
            body = re.search(rf"\b{symbol}\([^;{{]*\)\s*\{{(.*?)^\}}", adapter, re.S | re.M)
            if not body or not symbol.startswith("xl6Mail"):
                raise ValueError(f"missing mail adapter for {member}")
            calls = body[1]
            if name in ("xrtMailHeaderCursorInit", "xrtMailMultipartCursorInit"):
                helper = "open" + prefix + "Cursor"
                if not re.search(rf"\b{helper}\(", calls):
                    raise ValueError(f"missing shared initializer for {member}")
                shared = re.search(rf"static int {helper}\([^{{]+\{{(.*?)^\}}", adapter, re.S | re.M)
                if not shared:
                    raise ValueError(f"missing shared initializer for {member}")
                calls = shared[1]
            if not re.search(rf"\b{name}\(", calls):
                raise ValueError(f"wrong native function for {member}")
            if name.endswith("Write") and name != "xrtMailDotWriterWrite":
                # A short write raises after the adapter returns. Its byte
                # count must survive outside the transient C output slot.
                if ('Buffer? output=null, WriteReport? report=null)' not in line or not re.search(r'@c_span\(\d+,"void\*","size_t"\)', line)
                        or not re.search(rf"\b{name}\([^;]*\boutput, capacity, length\b", calls)
                        or not re.search(r"xl6MailRecordWrite\(report, (?:ok|\*status), \*length\)", calls)
                        or "*length = SIZE_MAX;" not in calls or "xrtClearError(" in calls
                        or not ("@c_output(" in line or "@c_outputs(" in line)):
                    raise ValueError(f"invalid caller buffer binding for {member}")
                kind = "optional writable span and checked output length"
            elif "@c_output_text" in line or "@c_output_bytes" in line:
                kind = "pointer and length to owned output"
            elif name == "xrtMailTreeParse":
                kind = "owned tree containing upstream source copy and parts"
            elif name == "xrtMailParamFind":
                if not all(token in calls for token in ("xrtValueBytesTake(&data, size)", "xrtValueRetain(source)",
                                                        "xrtGetError() ? -1 : 0", "xrtFree(data)")):
                    raise ValueError("missing parameter ownership or status mapping")
                kind = "optional decoded parameter with adopted data and borrowed tags"
            elif name == "xrtMailBuilderInit":
                kind = "owned builder with retained output callback"
            elif name == "xrtMailDotWriterInit":
                kind = "owned incremental dot writer"
            elif owner == "DotWriter":
                kind = "synchronous output callback with reentry protection"
            elif "@factory" in line:
                kind = "owned view retaining immutable input"
            elif method == "next":
                kind = "cursor with on-demand field copies"
            else:
                kind = "typed status and result projection"
        existing = mapping.setdefault(name, {"members": {}})["members"]
        if member in existing:
            raise ValueError(f"duplicate declaration: {member}")
        existing[member] = kind

    if not constants or mapping.keys() != table["functions"].keys():
        raise ValueError("incomplete mail surface")
    return mapping, constants, fields, callbacks, paths


def resident_symbols():
    return set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))


def audit(xrt, sdk, out):
    out.mkdir(parents=True, exist_ok=False)
    lock, tables = locked_inputs(xrt, out)
    resident = resident_symbols()
    mapping, constants, fields, callbacks, paths = language_mapping(tables["xmail"])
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
            full_mail_imports = imports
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
    exports, imports, digest = compile_object("provider", PACKAGE / "native/xmail.c", options)
    public = {key for key in exports if key.startswith("xrt")}
    if delta := public ^ tables["xmail"]["functions"].keys():
        raise ValueError(f"unexpected mail API: {sorted(delta)}")
    if imports != full_mail_imports:
        raise ValueError("mail package differs from the full product imports")
    if missing := imports - resident:
        raise ValueError(f"mail object lacks resident symbols: {sorted(missing)}")
    proof["provider"] = {"exports": sorted(public), "resident": sorted(imports), "objectSha256": digest,
                        "mapping": mapping, "constants": constants, "viewFields": fields, "callbacks": callbacks,
                        "messageInputs": paths}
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
