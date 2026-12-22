"""Audit POP3 sessions, owned data and matched XMail dependencies."""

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
FILES = ("native/session.c", "include/xlang_xpop3_session.h", "src/session.xl")
MAIL_FUNCTIONS = set("""
    xrtMailDotLine xrtMailNetConfigInit xrtMailNetConfigValid xrtMailTreeLimitsInit
    xrtMailTreeLimitsValid xrtMailTreeParse
""".split())
RESIDENT = sorted("""
    xrtBufferAppend xrtBufferAppendByte xrtBufferInit xrtBufferTake xrtBufferUnit xrtCalloc
    xrtErrorBuild xrtErrorFree xrtErrorKind xrtFree xrtGetError xrtMalloc xrtSecureZero
    xrtSetErrorInfo xrtSetErrorTake xrtTakeError xrtTimer
""".split())


def artifact(package):
    source = (package / "src/session.xl").read_text(encoding="utf8")
    names = sorted(set(re.findall(r'(?:extern|@policy\()\s*"(xl6Pop3\w+)"', source)))
    return {
        "kind": "source", "cSources": ["native/xpop3.c"],
        "xlSources": ["src/wire.xl", "src/session.xl"],
        "cSourceGroups": [{"source": "native/session.c", "providedSymbols": names, "requiredSymbols": RUNTIME}],
        "includeDirs": ["include"], "xrtModules": ["XRT_MODULE_CORE"],
    }


def provider(mail, source, symbols, imports, exports, functions):
    aliases = check_mail_peers(mail, source, product="xpop3")
    peers = {s for s in symbols if s.startswith(("xrtMail", "__xrtMail", "xl6MailPeer_"))}
    expected = MAIL_FUNCTIONS | set(aliases.values())
    if peers != expected:
        raise ValueError(f"unexpected POP3 mail references: {sorted(peers ^ expected)}")
    resident = sorted(set(imports) - peers)
    internal = sorted(set(exports) - set(functions))
    if (resident != RESIDENT or not set(functions).issubset(exports) or len(internal) != 30 or
            any(not name.startswith("__xrtPop3") for name in internal)):
        raise ValueError("review full POP3 implementation or imports")
    return resident, {"linkDependencies": {"xmail": sorted(peers)}}, {
        "internal": internal, "inlineTimer": True, "inlineWaitErrors": True}


def methods():
    yield "ClientConfigInit", "ConfigInit", "clientConfigInit", 1
    yield "ClientConfigValid", "ConfigValid", "clientConfigValid", 2
    yield "AuthConfigInit", "AuthConfigInit", "authConfigInit", 1
    yield "AuthConfigValid", "AuthConfigValid", "authConfigValid", 1
    yield "ClientOpen", "Open", "open", 4
    yield "ClientDestroy", "Destroy", "_destroy", 1
    for suffix in ("State", "Capabilities", "SaslMechanisms", "Security", "LastReply", "Abort", "Close"):
        yield "Client" + suffix, suffix, suffix[0].lower() + suffix[1:], 1
    for suffix in ("Send", "AuthLine", "Line", "Receive", "Command", "Begin", "Next", "Stat", "List", "ListAll",
                   "Uidl", "UidlAll", "Retr", "Top", "Delete", "Reset", "Noop", "Quit", "Auth", "Login",
                   "RetrWrite", "TopWrite", "RetrBytes", "TopBytes", "RetrTree"):
        yield "Client" + suffix, "CommandReply" if suffix == "Command" else suffix, suffix[0].lower() + suffix[1:], 2


def language_mapping(package, tables):
    src = (package / "src/session.xl").read_text(encoding="utf8")
    adapter = "\n".join((package / p).read_text(encoding="utf8") for p in FILES[:2])
    for fragment in (
        'xrtValueRetain(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")))',
        "visit(xrtValueOwnership(session->Engine), data)", ".TraceRaw = traceClient",
        "if (session->Client) xrtPop3ClientDestroy(session->Client);",
        "if (session->Engine) xrtValueRelease(session->Engine);", "attempt.Cancel = access.raw;",
        "if (tls) attempt->Config.Net.Tls = *tls;", "cfg->Net.Resolver = scope.resolver;",
        "!memchr(host.Data, 0, host.Size)", "if (!attempt->Owner) return xrtPop3ClientConfigValid(&attempt->Config);",
        "xrtPop3ClientOpen(&attempt->Config, attempt->Timeout, attempt->Cancel)",
        "if (copy->Size) memcpy(copy->Source, reply->Source.Data, copy->Size);",
        "reply->Source.Size > SIZE_MAX - sizeof(XL6Pop3Response)", "xl6Pop3Destroy(session);",
        "if (ok) xl6MailTreeFree(tree);", "xl6MailDeliverChunk", "XL6MailSink sink = {write, data};",
        "cfg->ReadCapabilities = options->ReadCapabilities;",
        *(name + "(" for name in RUNTIME),
        *("cfg->Net." + name + " = options->Net." + name + ";" for name in
          ("Security", "LineLimit", "ReadChunk", "WriteChunk", "Dial", "TlsStream", "TlsTimeout")),
    ):
        if fragment not in adapter:
            raise ValueError("missing POP3 ownership or input guard: " + fragment)
    if (src.count('@lifetime("owned")') != 2 or src.count('@factory(7,0,_destroy)') != 4 or
            src.count(",0,_dropReply)") != 6 or src.count('extern "xl6ForeignViewCloseV1"') != 2 or
            src.count('@factory(5,0,_dropTree)') != 2 or src.count('@c_sync_callback(') != 4):
        raise ValueError("invalid POP3 lifetime")
    rows = src.splitlines()
    mapping = {}
    for native, helper, method, count in methods():
        name = "xrtPop3" + native
        symbol = "xl6Pop3" + helper
        calls = [row.strip() for row in rows if re.search(rf'\bextern "{symbol}(?:Default|Cancel|Tls)?" ', row)]
        if (len(calls) != count or len(set(calls)) != count or
                any(not re.search(rf'\b(?:func|get) {method}\(', row) or "@no_raise" not in row for row in calls)):
            raise ValueError("invalid POP3 signature: " + method)
        for row in calls:
            alias = re.search(r'extern "(\w+)"', row)[1]
            if alias != symbol and f"#define {alias} {symbol}\n" not in adapter:
                raise ValueError("missing POP3 C alias for " + method)
        if helper not in ("Open", "ConfigValid"):
            body = re.findall(rf"\b{symbol}\([^;{{}}]*\)\s*\{{(.*?)(?:^\}}| \}}$)", adapter, re.S | re.M)
            if len(body) != 1 or name + "(" not in body[0]:
                raise ValueError("incorrect POP3 native call: " + name)
            if count == 2 and ("xl6Pop3Borrow(" not in body[0] or "xl6Pop3Finish(" not in body[0] or
                               "timeout, access.raw)" not in body[0]):
                raise ValueError("missing POP3 cancellation lifetime: " + name)
        if count >= 2 and helper != "ConfigValid":
            if sum("CancellationToken cancel" in row for row in calls) != count // 2:
                raise ValueError("missing POP3 cancellation overload for " + method)
        if helper in ("AuthConfigValid", "Auth", "CommandReply"):
            short = "xl6Pop3Short" + helper
            decl = [row for row in rows if f'extern "{short}"' in row]
            body = re.findall(rf"\b{short}\([^;{{}}]*\)\s*\{{(.*?)^\}}", adapter, re.S | re.M)
            if (len(decl) != 1 or f"func {method}(" not in decl[0] or len(body) != 1 or
                    symbol + "(" not in body[0] or 'XRT_STR_LITERAL("")' not in body[0]):
                raise ValueError("invalid implicit empty argument for " + method)
            count += 1
        member = "Client.release" if method == "_destroy" else (
            "Client." + method if native.startswith("Client") and not native.startswith("ClientConfig") else method)
        mapping[name] = {"member": member, "symbol": symbol, "overloads": count}
    constants = re.findall(r"^export const c_uint (\w+) = (\d+)$", src, re.M)
    if len(constants) != len(dict(constants)) or len(constants) != 11:
        raise ValueError("invalid POP3 session constants")
    return mapping, {k: int(v) for k, v in constants}


def check_installed(package, source, manifest):
    for name in FILES:
        if sha256(package / name) != sha256(source / name):
            raise ValueError(f"restage POP3 session input {name}")
    expected = artifact(source)
    dynamic = manifest["artifact"]
    static_root = package / "native/static"
    static = json.loads((static_root / "xlang.package.json").read_bytes())["artifact"]
    groups = expected["cSourceGroups"]
    if (dynamic.get("runtimeSymbols") != ["xl6HostXrtResolveV1"] or static.get("runtimeSymbols") or
            dynamic.get("cSourceGroups") != groups or
            static.get("cSourceGroups") != [dict(groups[0], source="session.c")] or
            sha256(static_root / "session.c") != sha256(source / "native/session.c")):
        raise ValueError("restage POP3 client runtime")
    for variant in (dynamic, static):
        if (not set(expected["xlSources"]).issubset(variant["xlSources"]) or
                any(path.endswith("session.c") for path in variant["cSources"])):
            raise ValueError("unexpected eager POP3 client source")


def check_selection(out, case, source):
    required = case.startswith("session_") or case in {
        "client_settings", "auth_settings", "read_local_message", "list_local_mailbox",
        "preview_local_message", "stream_local_message", "reset_local_mailbox", "cancel_local_auth",
    }
    for mode in (("source",) if source else ("auto", "static", "dynamic")):
        record = out / case / mode / "inputs.json"
        proof = json.loads(record.read_bytes())
        files = [row for row in proof["files"] if Path(row["path"]).name == "session.c"
                 and "xpop3" in Path(row["path"]).parts]
        if not proof["complete"] or len(files) != int(required):
            raise ValueError(f"unexpected POP3 adapter selection in {record}")
        if files:
            path = Path(files[0]["path"])
            original = Path(__file__).resolve().parents[1] / "lib/bindings/xpop3/native/session.c"
            if files[0].get("sha256", "").lower() != sha256(original) or sha256(path) != sha256(original):
                raise ValueError(f"stale POP3 adapter in {record}")
