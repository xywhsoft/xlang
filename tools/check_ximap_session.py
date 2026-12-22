"""Audit IMAP sessions, owned data and matched XMail dependencies."""

import json
import re
from pathlib import Path

from check_xjwt import sha256
from check_xmail_products import check_mail_peers


RUNTIME = [
    "xl6ExecutionResourceEnterV1", "xl6ExecutionResourceLeaveV1",
    "xl6NativeHandleAccessBeginV1", "xl6NativeHandleAccessEndV1",
    "xl6NetResolverHandlePolicyV1Get", "xl6ForeignNetClientVisitV1",
    "xl6ErrorScopeBegin", "xl6ErrorScopeEnd", "xl6CancellationTokenHandlePolicyV1Get"]
HEADERS = ("include/xlang_xmail_peers.h", "include/xlang_xmail_net.h",
           "include/xlang_xmail_fields.h", "include/xlang_xmail_tree.h", "include/xlang_xmail_stream.h")
FILES = ("native/session.c", "include/xlang_ximap_session.h", "src/session.xl")
MAIL_FUNCTIONS = set("""
    xrtMailNetConfigInit xrtMailNetConfigValid xrtMailTreeLimitsInit
    xrtMailTreeLimitsValid xrtMailTreeParse
""".split())
RESIDENT = sorted("""
    xrtBufferAppend xrtBufferAppendByte xrtBufferInit xrtBufferTake xrtBufferUnit xrtCalloc
    xrtErrorBuild xrtErrorFree xrtErrorKind xrtFree xrtGetError xrtMalloc xrtDeflateConfigInit
    xrtDeflateConfigValid xrtInflateConfigInit xrtInflateConfigValid
    xrtSetErrorInfo xrtSetErrorTake xrtTakeError xrtTimer
""".split())


def artifact(package):
    source = (package / "src/session.xl").read_text(encoding="utf8")
    names = sorted(set(re.findall(r'(?:extern|@policy\()\s*"(xl6Imap\w+)"', source)))
    return {
        "kind": "source", "cSources": ["native/ximap.c"],
        "xlSources": ["src/wire.xl", "src/session.xl"],
        "cSourceGroups": [{"source": "native/session.c", "providedSymbols": names, "requiredSymbols": RUNTIME}],
        "includeDirs": ["include"], "xrtModules": ["XRT_MODULE_CORE"],
    }


def provider(mail, source, symbols, imports, exports, functions):
    aliases = check_mail_peers(mail, source, product="ximap")
    peers = {s for s in symbols if s.startswith(("xrtMail", "__xrtMail", "xl6MailPeer_"))}
    expected = MAIL_FUNCTIONS | set(aliases.values())
    if peers != expected:
        raise ValueError(f"unexpected IMAP mail references: {sorted(peers ^ expected)}")
    resident = sorted(set(imports) - peers)
    internal = sorted(set(exports) - set(functions))
    if (resident != RESIDENT or not set(functions).issubset(exports) or len(internal) != 53 or
            any(not name.startswith("__xrtImap") for name in internal)):
        raise ValueError("review full IMAP implementation or imports")
    return resident, {"linkDependencies": {"xmail": sorted(peers)}}, {
        "internal": internal, "inlineTimer": True, "inlineWaitErrors": True}


def methods():
    yield "ClientConfigInit", "ConfigInit", "clientConfigInit", 1
    yield "ClientConfigValid", "ConfigValid", "clientConfigValid", 2
    yield "AuthConfigInit", "AuthConfigInit", "authConfigInit", 1
    yield "AuthConfigValid", "AuthConfigValid", "authConfigValid", 1
    yield "ClientOpen", "Open", "open", 4
    yield "ClientDestroy", "Destroy", "_destroy", 1
    for suffix in ("MailboxInfoInit", "MailboxInfoUpdate", "AppendConfigInit", "AppendResultInit",
                   "CompressConfigInit", "CompressConfigValid"):
        yield suffix, suffix, suffix[0].lower() + suffix[1:], 1
    for suffix in ("State", "Capabilities", "Security", "Tag", "LiteralRemaining", "CommandLimit",
                   "AppendLimit", "LastResponse", "Abort", "Close", "AppendRemaining", "Compressed"):
        yield "Client" + suffix, suffix, suffix[0].lower() + suffix[1:], 1
    for suffix in ("Send", "SendParts", "Write", "Continue", "Receive", "ReadLiteral", "Begin", "BeginParts",
                   "Next", "Refresh", "Logout", "Auth", "Noop", "Select", "Examine", "Check", "Unselect",
                   "CloseMailbox", "CreateMailbox", "DeleteMailbox", "RenameMailbox", "Subscribe", "Unsubscribe",
                   "BeginList", "BeginStatus", "BeginSearch", "BeginFetch", "BeginStore", "BeginCopy", "BeginMove",
                   "BeginExpunge", "BeginIdle", "EndIdle", "BodyWrite", "BodyBytes", "MessageTree",
                   "AppendBegin", "AppendWrite", "AppendEnd", "Append", "Compress"):
        method = "continueCommand" if suffix == "Continue" else suffix[0].lower() + suffix[1:]
        yield "Client" + suffix, suffix, method, 2


def language_mapping(package, tables):
    src = (package / "src/session.xl").read_text(encoding="utf8")
    adapter = "\n".join((package / p).read_text(encoding="utf8") for p in FILES[:2])
    for fragment in (
        'xrtValueRetain(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")))',
        "visit(xrtValueOwnership(session->Engine), data)", ".TraceRaw = traceClient",
        "if (session->Client) xrtImapClientDestroy(session->Client);",
        "if (session->Engine) xrtValueRelease(session->Engine);", "attempt.Cancel = access.raw;",
        "if (tls) attempt->Config.Net.Tls = *tls;", "cfg->Net.Resolver = scope.resolver;",
        "!memchr(host.Data, 0, host.Size)", "if (!attempt->Owner) return xrtImapClientConfigValid(&attempt->Config);",
        "xrtImapClientOpen(&attempt->Config, attempt->Timeout, attempt->Cancel)",
        "if (options->Size && size != options->Size)", "xl6ImapDestroy(session);",
        "xl6ImapRange(event->Source.Data, v->Source)", "xl6ImapResponseRanges(event->Response)",
        "xrtImapResponseParse((xstrview){line, size}, &response)",
        "*output = (XL6ImapResponseSummary){response.Kind, response.Status, response.Source.Size};",
        ".SourceSize = event->Source.Size, .HasLiteral = event->HasLiteral",
        "if (event->Kind == XIMAP_EVENT_RESPONSE) {",
        "output->ResponseKind = event->Response.Kind;", "output->Status = event->Response.Status;",
        "if (event->HasLiteral) output->LiteralSize = event->Literal.Size;",
        "if (ok) xl6MailTreeFree(tree);", "xl6MailDeliverChunk", "XL6MailSink sink = {write, data};",
        "cfg->CommandLineLimit = options->CommandLineLimit;",
        *(name + "(" for name in RUNTIME),
        *("cfg->Net." + name + " = options->Net." + name + ";" for name in
          ("Security", "LineLimit", "ReadChunk", "WriteChunk", "Dial", "TlsStream", "TlsTimeout")),
    ):
        if fragment not in adapter:
            raise ValueError("missing IMAP ownership or input guard: " + fragment)
    if (src.count('@lifetime("owned")') != 1 or src.count('@factory(7,0,_destroy)') != 4 or
            src.count('@c_output_view(4,"bytes")') != 4 or src.count('@c_output_view(2,"bytes")') != 1 or
            src.count('extern "xl6ForeignViewCloseV1"') != 1 or src.count('@c_array_span_field(') != 4 or
            src.count('@factory(7,0,_dropTree)') != 2 or src.count('@c_sync_callback(') != 2):
        raise ValueError("invalid IMAP lifetime")
    rows = src.splitlines()
    mapping = {}
    for native, helper, method, count in methods():
        name = "xrtImap" + native
        symbol = "xl6Imap" + helper
        calls = [row.strip() for row in rows if re.search(rf'\bextern "{symbol}(?:Default|Cancel|Tls)?" ', row)]
        if (len(calls) != count or len(set(calls)) != count or
                any(not re.search(rf'\b(?:func|get) {method}\(', row) or "@no_raise" not in row for row in calls)):
            raise ValueError("invalid IMAP signature: " + method)
        for row in calls:
            alias = re.search(r'extern "(\w+)"', row)[1]
            if alias != symbol and f"#define {alias} {symbol}\n" not in adapter:
                raise ValueError("missing IMAP C alias for " + method)
        if helper not in ("Open", "ConfigValid"):
            body = re.findall(rf"\b{symbol}\([^;{{}}]*\)\s*\{{(.*?)^\}}", adapter, re.S | re.M)
            if len(body) != 1 or name + "(" not in body[0]:
                raise ValueError("incorrect IMAP native call: " + name)
            if count == 2 and ("xl6ImapBorrowCancel(" not in body[0] or "xl6ImapFinish(" not in body[0] or
                               "timeout, access.raw)" not in body[0]):
                raise ValueError("missing IMAP cancellation lifetime: " + name)
        if count >= 2 and helper != "ConfigValid":
            if sum("CancellationToken cancel" in row for row in calls) != count // 2:
                raise ValueError("missing IMAP cancellation overload for " + method)
        if helper in ("AuthConfigValid", "Auth"):
            short = "xl6ImapShort" + helper
            decl = [row for row in rows if f'extern "{short}"' in row]
            body = re.findall(rf"\b{short}\([^;{{}}]*\)\s*\{{(.*?)^\}}", adapter, re.S | re.M)
            if (len(decl) != 1 or f"func {method}(" not in decl[0] or len(body) != 1 or
                    symbol + "(" not in body[0] or 'XRT_STR_LITERAL("")' not in body[0]):
                raise ValueError("invalid implicit empty argument for " + method)
            count += 1
        member = "Client.release" if method == "_destroy" else (
            "Client." + method if native.startswith("Client") and not native.startswith("ClientConfig") else method)
        mapping[name] = {"member": member, "symbol": symbol, "overloads": count}
        if helper in ("Receive", "Next", "LastResponse"):
            base = "Last" if helper == "LastResponse" else helper
            alias = "xl6Imap" + base + "Summary"
            summary = base.lower() + "Summary"
            shapes = [line.strip() for line in rows if line.strip().startswith('extern "' + alias)]
            if base == "Last":
                expected = ['extern "xl6ImapLastSummary" @no_raise @c_output(1,1) func lastSummary() as ResponseSummary']
            else:
                expected = [
                    f'extern "{alias}Default" @no_raise @c_null(2,"xvalue*") @c_output(3,1) '
                    f'func {summary}(int64 timeout=5000) as EventSummary',
                    f'extern "{alias}" @no_raise @c_output(3,1) '
                    f'func {summary}(int64 timeout, CancellationToken cancel) as EventSummary',
                ]
                if f"#define {alias}Default {alias}\n" not in adapter:
                    raise ValueError("invalid IMAP summary alias: " + alias)
            body = re.findall(rf"\b{alias}\([^;{{}}]*\)\s*\{{(.*?)^\}}", adapter, re.S | re.M)
            if shapes != expected or len(body) != 1 or body[0].count(name + "(") != 1:
                raise ValueError("invalid IMAP summary route: " + alias)
            if base != "Last":
                status = "status" if base == "Next" else "XMAIL_NEXT_ITEM"
                check = "status != XMAIL_NEXT_ERROR" if base == "Next" else "ok"
                if not all(token in body[0] for token in (
                    "xl6ImapBorrowCancel(cancel, &access)", "timeout, access.raw)",
                    f"if (!xl6ImapFinish(&access, {check})) return 0;",
                    f"xl6ImapSummarize(&event, {status}, output);",
                )):
                    raise ValueError("invalid IMAP summary status or cancellation: " + alias)
            mapping[name]["summary"] = {"member": "Client." + summary, "symbol": alias, "overloads": len(shapes)}
    constants = re.findall(r"^export const (?:c_uint|uint64) (\w+) = (\d+)$", src, re.M)
    if len(constants) != len(dict(constants)) or len(constants) != 30:
        raise ValueError("invalid IMAP session constants")
    return mapping, {k: int(v) for k, v in constants}


def check_installed(package, source, manifest):
    for name in FILES:
        if sha256(package / name) != sha256(source / name):
            raise ValueError(f"restage IMAP session input {name}")
    expected = artifact(source)
    dynamic = manifest["artifact"]
    static_root = package / "native/static"
    static = json.loads((static_root / "xlang.package.json").read_bytes())["artifact"]
    groups = expected["cSourceGroups"]
    if (dynamic.get("runtimeSymbols") != ["xl6HostXrtResolveV1"] or static.get("runtimeSymbols") or
            dynamic.get("cSourceGroups") != groups or
            static.get("cSourceGroups") != [dict(groups[0], source="session.c")] or
            sha256(static_root / "session.c") != sha256(source / "native/session.c")):
        raise ValueError("restage IMAP client runtime")
    for variant in (dynamic, static):
        if (not set(expected["xlSources"]).issubset(variant["xlSources"]) or
                any(path.endswith("session.c") for path in variant["cSources"])):
            raise ValueError("unexpected eager IMAP client source")


def check_selection(out, case, source):
    required = case.startswith("session_") or case in {
        "client_settings", "read_local_message", "append_local_message", "watch_local_mailbox",
        "list_local_mailboxes", "manage_local_mailboxes", "search_local_flags", "organize_local_messages",
        "read_local_literal", "stream_local_header", "append_local_literal", "refresh_local_session",
        "exchange_local_parts", "search_local_parts", "compress_local_session", "inspect_local_status",
    }
    for mode in (("source",) if source else ("auto", "static", "dynamic")):
        record = out / case / mode / "inputs.json"
        proof = json.loads(record.read_bytes())
        files = [row for row in proof["files"] if Path(row["path"]).name == "session.c"
                 and "ximap" in Path(row["path"]).parts]
        if not proof["complete"] or len(files) != int(required):
            raise ValueError(f"unexpected IMAP adapter selection in {record}")
        if files:
            path = Path(files[0]["path"])
            original = Path(__file__).resolve().parents[1] / "lib/bindings/ximap/native/session.c"
            if files[0].get("sha256", "").lower() != sha256(original) or sha256(path) != sha256(original):
                raise ValueError(f"stale IMAP adapter in {record}")
