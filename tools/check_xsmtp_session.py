"""Verify the XSMTP session ABI, typed lifetimes and matched XMail peer set."""

import json
import re
from pathlib import Path

from check_xjwt import sha256
from check_xmail_products import check_mail_peers
from generate_xsmtp_submit import generate


RUNTIME = [
    "xl6ExecutionResourceEnterV1", "xl6ExecutionResourceLeaveV1",
    "xl6NativeHandleAccessBeginV1", "xl6NativeHandleAccessEndV1",
    "xl6NetResolverHandlePolicyV1Get", "xl6ForeignNetClientVisitV1",
    "xl6ErrorScopeBegin", "xl6ErrorScopeEnd", "xl6CancellationTokenHandlePolicyV1Get"]
HEADERS = ("include/xlang_xmail_peers.h", "include/xlang_xmail_net.h")
FILES = ("native/session.c", "include/xlang_xsmtp_session.h", "src/session.xl", "src/submit.xl")
MAIL_FUNCTIONS = set("""
    xrtMailComposeWrite xrtMailDotWrite xrtMailDotWriterFinish xrtMailDotWriterInit
    xrtMailDotWriterWrite xrtMailMessageValid xrtMailNetConfigInit xrtMailNetConfigValid
""".split())
RESIDENT = sorted("""
    xrtCalloc xrtErrorBuild xrtErrorFree xrtFree xrtGetError xrtMalloc
    xrtSetErrorInfo xrtSetErrorTake xrtTakeError xrtTimer
""".split())


def artifact(package):
    source = "\n".join((package / p).read_text(encoding="utf8") for p in ("src/session.xl", "src/submit.xl"))
    names = sorted(set(re.findall(r'(?:extern|@policy\()\s*"(xl6Smtp\w+)"', source)))
    return {
        "kind": "source", "cSources": ["native/xsmtp.c"],
        "xlSources": ["src/wire.xl", "src/session.xl", "src/submit.xl"],
        "cSourceGroups": [{"source": "native/session.c", "providedSymbols": names, "requiredSymbols": RUNTIME}],
        "includeDirs": ["include"], "xrtModules": ["XRT_MODULE_CORE"],
    }


def provider(mail, source, symbols, imports, exports, functions):
    aliases = check_mail_peers(mail, source, product="xsmtp")
    peers = {s for s in symbols if s.startswith(("xrtMail", "__xrtMail", "xl6MailPeer_"))}
    expected = MAIL_FUNCTIONS | set(aliases.values())
    if peers != expected:
        raise ValueError(f"unexpected SMTP mail references: {sorted(peers ^ expected)}")
    resident = sorted(set(imports) - peers)
    internal = sorted(set(exports) - set(functions))
    if (resident != RESIDENT or not set(functions).issubset(exports) or len(internal) != 24 or
            any(not key.startswith("__xrtSmtp") for key in internal)):
        raise ValueError("review full SMTP implementation or imports")
    return resident, {"linkDependencies": {"xmail": sorted(peers)}}, {
        "internal": internal, "inlineTimer": True, "inlineWaitErrors": True}


def methods():
    yield "ClientConfigInit", "ConfigInit", "clientConfigInit", 1
    yield "ClientConfigValid", "ConfigValid", "clientConfigValid", 2
    yield "AuthConfigInit", "AuthConfigInit", "authConfigInit", 1
    yield "AuthConfigValid", "AuthConfigValid", "authConfigValid", 1
    yield "ClientOpen", "Open", "open", 4
    yield "ClientDestroy", "Destroy", "_destroy", 1
    for suffix in ("State", "Capabilities", "SizeLimit", "Security", "Authenticated", "LastReply", "Abort", "Close"):
        yield "Client" + suffix, suffix, suffix[0].lower() + suffix[1:], 1
    for suffix in ("Send", "AuthLine", "Receive", "Command", "Mail", "Rcpt", "DataBegin", "DataWrite", "DataEnd",
                   "Data", "BdatBegin", "BdatWrite", "BdatEnd", "Bdat", "Reset", "Noop", "Quit", "Auth"):
        yield "Client" + suffix, "CommandReply" if suffix == "Command" else suffix, suffix[0].lower() + suffix[1:], 2
    for suffix in ("Submit", "SubmitEnvelope"):
        yield suffix, suffix, "_" + suffix[0].lower() + suffix[1:], 2


def language_mapping(package, tables):
    src = (package / "src/session.xl").read_text(encoding="utf8")
    submit = (package / "src/submit.xl").read_text(encoding="utf8")
    if submit != generate(tables["xmail"]):
        raise ValueError("stale SMTP submission or envelope packing")
    adapter = "\n".join((package / p).read_text(encoding="utf8") for p in FILES[:2])
    for fragment in (
        'xrtValueRetain(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")))',
        "visit(xrtValueOwnership(session->Engine), data)", ".TraceRaw = traceClient",
        "if (session->Client) xrtSmtpClientDestroy(session->Client);",
        "if (session->Engine) xrtValueRelease(session->Engine);", "attempt.Cancel = access.raw;",
        "if (tls) attempt->Config.Net.Tls = *tls;", "cfg->Net.Resolver = scope.resolver;",
        "!memchr(host.Data, 0, host.Size)", "if (!attempt->Owner) return xrtSmtpClientConfigValid(&attempt->Config);",
        "xrtSmtpClientOpen(&attempt->Config, attempt->Timeout, attempt->Cancel)",
        "if (copy->Size) memcpy(copy->Text, reply->Text.Data, copy->Size);",
        "reply->Text.Size > SIZE_MAX - sizeof(XL6SmtpReply)", "xl6SmtpDestroy(session);",
        "xrtSmtpSubmitEnvelope(session->Client, envelope, message, timeout, access.raw)",
        "xrtSmtpSubmit(session->Client, message, timeout, access.raw)",
        *(name + "(" for name in RUNTIME),
        *("cfg->Net." + name + " = options->Net." + name + ";" for name in
          ("Security", "LineLimit", "ReadChunk", "WriteChunk", "Dial", "TlsStream", "TlsTimeout")),
    ):
        if fragment not in adapter:
            raise ValueError("missing SMTP ownership or input guard: " + fragment)
    if (src.count('@lifetime("owned")') != 2 or src.count('@factory(8,0,_destroy)') != 4 or
            src.count(",0,_dropReply)") != 6 or src.count('extern "xl6ForeignViewCloseV1"') != 2):
        raise ValueError("invalid client or reply lifetime")
    rows = (src + "\n" + submit).splitlines()
    mapping = {}
    for native, helper, method, count in methods():
        name = "xrtSmtp" + native
        symbol = "xl6Smtp" + helper
        calls = [row.strip() for row in rows if re.search(rf'\bextern "{symbol}(?:Default|Cancel|Tls)?" ', row)]
        if (len(calls) != count or len(set(calls)) != count or
                any(not re.search(rf'\b(?:func|get) {method}\(', row) or "@no_raise" not in row for row in calls)):
            raise ValueError("invalid SMTP signature: " + method)
        for row in calls:
            alias = re.search(r'extern "(\w+)"', row)[1]
            if alias != symbol and f"#define {alias} {symbol}\n" not in adapter:
                raise ValueError("missing SMTP C alias for " + method)
        if helper not in ("Open", "ConfigValid", "Submit", "SubmitEnvelope"):
            # Each function body ends at an unindented brace. Ignore
            # zero initializers in the body and prototypes in the header.
            body = re.findall(rf"\b{symbol}\([^;{{}}]*\)\s*\{{(.*?)(?:^\}}| \}}$)", adapter, re.S | re.M)
            if len(body) != 1 or name + "(" not in body[0]:
                raise ValueError("incorrect SMTP native call: " + name)
            if count == 2 and ("xl6SmtpBorrow(" not in body[0] or "xl6SmtpFinish(" not in body[0] or
                               "timeout, access.raw)" not in body[0]):
                raise ValueError("missing SMTP cancellation lifetime: " + name)
        if count >= 2 and helper != "ConfigValid":
            if sum("CancellationToken cancel" in row for row in calls) != count // 2:
                raise ValueError("missing SMTP cancellation overload for " + method)
        if helper in ("AuthConfigValid", "Auth", "Mail", "Rcpt", "CommandReply"):
            short = "xl6SmtpShort" + helper
            decl = [row for row in rows if f'extern "{short}"' in row]
            body = re.findall(rf"\b{short}\([^;{{}}]*\)\s*\{{(.*?)^\}}", adapter, re.S | re.M)
            if (len(decl) != 1 or f"func {method}(" not in decl[0] or len(body) != 1 or
                    symbol + "(" not in body[0] or 'XRT_STR_LITERAL("")' not in body[0] or
                    any('=""' in row for row in [*calls, *decl])):
                raise ValueError("invalid implicit empty argument for " + method)
            count += 1
        member = {"_submit": "Submit.message", "_submitEnvelope": "Submit.envelope",
                  "_destroy": "Client.release"}.get(method, "Client." + method if native.startswith("Client")
                                                   and not native.startswith("ClientConfig") else method)
        mapping[name] = {"member": member, "symbol": symbol, "overloads": count}
    constants = re.findall(r"^export const c_uint (\w+) = (\d+)$", src, re.M)
    if len(constants) != len(dict(constants)) or len(constants) != 12:
        raise ValueError("invalid SMTP session constants")
    return mapping, {k: int(v) for k, v in constants}


def check_installed(package, source, manifest):
    for name in FILES:
        if sha256(package / name) != sha256(source / name):
            raise ValueError(f"restage SMTP session input {name}")
    expected = artifact(source)
    dynamic = manifest["artifact"]
    static_root = package / "native/static"
    static = json.loads((static_root / "xlang.package.json").read_bytes())["artifact"]
    groups = expected["cSourceGroups"]
    if (dynamic.get("runtimeSymbols") != ["xl6HostXrtResolveV1"] or static.get("runtimeSymbols") or
            dynamic.get("cSourceGroups") != groups or
            static.get("cSourceGroups") != [dict(groups[0], source="session.c")] or
            sha256(static_root / "session.c") != sha256(source / "native/session.c")):
        raise ValueError("restage SMTP client runtime")
    for variant in (dynamic, static):
        if (not set(expected["xlSources"]).issubset(variant["xlSources"]) or
                any(path.endswith("session.c") for path in variant["cSources"])):
            raise ValueError("unexpected eager SMTP client source")


def check_selection(out, case, source):
    required = case.startswith("session_") or case in {
        "client_settings", "auth_settings", "send_local_message", "read_local_replies",
        "stream_local_data", "chunk_local_data", "submit_local_envelope", "check_local_policy",
        "cancel_local_auth",
    }
    for mode in (("source",) if source else ("auto", "static", "dynamic")):
        record = out / case / mode / "inputs.json"
        proof = json.loads(record.read_bytes())
        files = [row for row in proof["files"] if Path(row["path"]).name == "session.c"
                 and "xsmtp" in Path(row["path"]).parts]
        if not proof["complete"] or len(files) != int(required):
            raise ValueError(f"unexpected SMTP adapter selection in {record}")
        if files:
            path = Path(files[0]["path"])
            original = Path(__file__).resolve().parents[1] / "lib/bindings/xsmtp/native/session.c"
            if files[0].get("sha256", "").lower() != sha256(original) or sha256(path) != sha256(original):
                raise ValueError(f"stale SMTP adapter in {record}")
