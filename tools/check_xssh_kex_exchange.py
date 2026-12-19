"""Check the SSH connection transcript, pool ownership and scoped session methods."""

import re

from check_xssh_kex_session import render as session_api


def kex_exchange(items):
    guards = {"if defined(XSSH_FEATURE_KEX_EXCHANGE)", "if defined(XSSH_FEATURE_KEX_EXCHANGE_RANDOM)"}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


def render(table):
    labels = {k: int(row["declaration"].split()[-1]) for k, (row,) in kex_exchange(table["enumerators"]).items()}
    if set(kex_exchange(table["records"])) != {"xsshkexexchange", "xsshkexexchangephase", "xsshkexexchangepending"}:
        raise ValueError("unexpected KEX exchange type")
    lines = [f"export const c_uint {key} = {value}" for key, value in labels.items()]
    # A scoped session shares the ordinary session projection. The owner
    # retains exclusive control over creation, rekey, clear and destruction.
    _, sessions, _ = session_api(table)
    fields = [f'    extern "xl6SshKexSession{op}" @no_raise get {name}() as c_uint'
              for op, name in (("Phase", "phase"), ("ReadPending", "readPending"), ("WritePending", "writePending"))]
    queries = {"Negotiation", "Event", "HostKey", "ExchangeHash", "Id", "Complete"}
    for kind in ("Ref", "View"):
        lines.extend(["", f'export extern "XL6SshKex{kind}*" class KexSession{kind} '
                      '@header("xlang_xssh_kex_exchange.h") @lifetime("callback")', "    native point handle"])
        for name, row in sessions.items():
            op = name.removeprefix("xrtSshKexSession")
            if op in {"Init", "Clear", "Begin", "BeginWithPrivate"} or (kind == "View" and op not in queries):
                continue
            lines.extend("    " + item for item in row["overloads"])
        lines.extend([*fields, "end"])
    lines.extend(["", 'extern "xl6SshKexExchangeDrop" @header("xlang_xssh_kex_exchange.h") @no_raise '
                  'func _dropKexExchange(KexExchange value)', "",
                  'export extern "XL6SshKexExchange*" class KexExchange @header("xlang_xssh_kex_exchange.h") '
                  '@lifetime("owned") @policy("xl6SshKexExchangePolicy") @scope("XL6SshExchangeScope")',
                  "    native point handle"])
    mapping = {}

    def expose(op, attrs, target=None):
        symbol = "xl6SshKexExchange" + (target or op)
        line = ("static " if op == "Init" else "") + f'extern "{symbol}" @no_raise ' + attrs
        lines.append("    " + line)
        mapping.setdefault("xrtSshKexExchange" + op, dict(owner="KexExchange", symbol=symbol,
                           direct=False, overloads=[]))["overloads"].append(line)

    expose("Init", '@c_result("owned_view") @factory(1,0,_dropKexExchange) func init(c_uint role) as KexExchange')
    expose("Init", '@c_result("owned_view") @factory(2,0,_dropKexExchange) '
           'func init(c_uint role, ChannelPool pool) as KexExchange', "WithPool")
    expose("Clear", "func clear()")
    expose("VersionPrepare", "@c_text_view(2) func versionPrepare(TransportCore core, c_uint direction, string version) as c_int")
    for kind in ("bytes", "Buffer"):
        span = '@c_span(2,"const void*","size_t")'
        args = f"TransportCore core, c_uint direction, {kind} input"
        expose("KexInitPrepare", f"{span} func kexInitPrepare({args}) as c_int", "KexInitPrepareAll")
        expose("KexInitPrepare", f"{span} @c_ref(3) func kexInitPrepare({args}, WireRange range) as c_int")
    for op in ("VersionCommit", "VersionAbort", "KexInitCommit", "KexInitAbort", "Complete", "Ready"):
        result = "bool" if op == "Ready" else "c_int"
        expose(op, f"func {op[0].lower() + op[1:]}(TransportCore core) as {result}")
    expose("Transcript", "@c_outputs(-1,1) func transcriptSize() as (c_int, c_size)", "TranscriptSize")
    expose("Transcript", '@c_span(0,"void*","size_t") @c_outputs(-1,4,5) '
           'func transcript(Buffer output, c_size size=0) as (c_int, KexTranscript, c_size)')
    expose("Begin", "@c_bytes_view(1) func begin(TransportCore core, bytes serverHostKey) as c_int")
    expose("BeginWithPrivate", '@c_bytes_view(1) @c_span(2,"const void*","size_t") '
           'func beginWithPrivate(TransportCore core, bytes serverHostKey, Buffer privateKey) as c_int')
    sync = '@c_sync_callback(0,-1,0,"last","xlang_xssh_kex_exchange.h")'
    expose("Session", f"{sync} func withSession(func(KexSessionRef) as bool visit) as bool")
    expose("SessionConst", f"{sync} func inspectSession(func(KexSessionView) as bool inspect) as bool")
    expose("Fail", "func fail()")
    lines.extend(['    extern "xl6SshKexExchangePhase" @no_raise get phase() as c_uint',
                  '    extern "xl6SshKexExchangePending" @no_raise get pending() as c_uint',
                  '    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
                  "end", ""])
    if set(mapping) != set(kex_exchange(table["functions"])):
        raise ValueError("review KEX exchange entry points")
    return "\n".join(lines), mapping, labels


def exchange_mapping(package, table):
    language, mapping, labels = render(table)
    if language != (package / "src/kex_exchange.xl").read_text(encoding="utf8"):
        raise ValueError("KEX exchange lifetime, read access or language signature")
    native = (package / "native/kex_exchange.c").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_kex_exchange.h").read_text(encoding="utf8")
    bodies = {name: " ".join(body.split()) for name, body in re.findall(
        r"^(?:static (?:inline )?)?\w+ (\w+)\([^;{]+\)\n\{\n(.*?)^\}", native + "\n" + header, re.M | re.S)}

    def check(name, *items):
        key = name if name[0].islower() else "xl6SshKexExchange" + name
        if any(item not in bodies.get(key, "") for item in items):
            raise ValueError("KEX exchange boundary " + key)

    check("Init", "xl6SshKexExchangeWithPool(role, NULL, output)")
    check("WithPool", "pool ? xl6SshPoolAcquire(pool) : NULL", "xrtSshKexExchangeInit(&self->value, native, (xsshrole)role)",
          "xl6SshPoolDrop(pool); xrtFree(self);", "self->pool = pool;")
    check("Clear", "xrtSshKexExchangeClear(&self->value); xl6SshPoolDrop(self->pool); self->pool = NULL;")
    check("Drop", "xl6SshKexExchangeClear(self); xrtFree(self);")
    check("Fail", "xrtSshKexExchangeFail(&self->value)")
    check("Phase", "return self->value.Phase;")
    check("Pending", "return self->value.Pending;")
    check("beginKexExchange", "if (exchange->active)", "exchange->active = true;")
    check("endKexExchange", "(*(XL6SshKexExchange**)scope)->active = false;")
    if (".CallBegin = beginKexExchange, .CallEnd = endKexExchange, .Busy = busyKexExchange" not in native
            or ".Destroy = destroyKexExchange, .DestroyUnadopted = destroyKexExchange" not in native):
        raise ValueError("KEX exchange callback scope")
    for op in ("VersionCommit", "VersionAbort", "KexInitCommit", "KexInitAbort", "Ready", "Complete"):
        check(op, f"xrtSshKexExchange{op}(&self->value, &core->value)")
    for op, item in (("VersionPrepare", "version"), ("KexInitPrepare", "payload")):
        check(op, f"xrtSshKexExchange{op}(&self->value, &core->value, (xsshtransportdirection)direction, {item})")
    check("KexInitPrepare", "xl6SshMessagePayload(input, size, range, &payload)")
    check("KexInitPrepareAll", "xl6SshKexExchangeKexInitPrepare(self, core, direction, input, size, NULL)")
    for op in ("Transcript", "TranscriptSize"):
        check(op, "xrtSshKexExchangeTranscript(&self->value, &record)", "if (status != XSSH_OK) return status;")
    check("TranscriptSize", "xrtSshKexTranscriptMeasure(&record, required)")
    check("Transcript", "xl6SshKexTranscriptWrite(data, length, record.ClientVersion, record.ServerVersion, "
          "record.ClientKexInit, record.ServerKexInit, size, result, next)")
    check("Begin", "exchangeBegin(self, core, host, NULL)")
    check("BeginWithPrivate", "size != XSSH_CURVE25519_PRIVATE_SIZE", "exchangeBegin(self, core, host, &key)")
    check("exchangeBegin", "const unsigned next = self->slot ^ 1u;", "host.Size > sizeof(self->host[next])",
          "host.Data = self->host[next];", "xrtSshKexExchangeBeginWithPrivate(&self->value, &core->value, host, *secret)",
          "xrtSshKexExchangeBegin(&self->value, &core->value, host)", "if (status == XSSH_OK) self->slot = next;")
    check("Session", "xrtSshKexExchangeSession(&self->value)", "self->access.view = state; self->access.writable = state;",
          "visit(&self->access, context); self->access.writable = NULL; self->access.view = NULL;")
    check("SessionConst", "const xsshkexsession* state = xrtSshKexExchangeSessionConst(&self->value);",
          "XL6SshKexView view = {.view = state}; return inspect(&view, context);")
    return mapping, labels
