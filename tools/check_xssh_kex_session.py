"""Validate the lifetime and value boundaries of the XRT key exchange session."""

import re


def kex_session(items):
    guards = {"if defined(XSSH_FEATURE_KEX_SESSION)", "if defined(XSSH_FEATURE_KEX_SESSION_RANDOM)"}
    return {name: rows for name, rows in items.items()
            if guards.intersection(rows[0]["guards"])
            and name != "xsshkextranscript" and not name.startswith("xrtSshKexTranscript")}


def render(table):
    tags = {name: int(row["declaration"].split()[-1].removesuffix("u"))
            for group in ("macros", "enumerators") for name, (row,) in kex_session(table[group]).items()}
    records = kex_session(table["records"])
    if set(records) != {"xsshkexsession", "xsshkexsessionphase", "xsshkexsessionevent", "xsshkexsessionpacket"}:
        raise ValueError("review KEX session records")
    source = [f"export const c_uint {name} = {value}" for name, value in tags.items()]
    source.extend(['', 'extern "xl6SshKexSessionDrop" @header("xlang_xssh_kex_session.h") @no_raise '
                   'func _dropKexSession(KexSession value)', '',
                   'export extern "XL6SshKexSession*" class KexSession @header("xlang_xssh_kex_session.h") '
                   '@lifetime("owned") @policy("xl6SshKexSessionPolicy")', "    native point handle"])
    mapping = {}

    def method(op, signature, suffix=""):
        symbol = "xl6SshKexSession" + op + suffix
        line = ("static " if op == "Init" else "") + f'extern "{symbol}" @no_raise ' + signature
        source.append("    " + line)
        mapping.setdefault("xrtSshKexSession" + op, dict(owner="KexSession", symbol=symbol,
                           direct=False, overloads=[]))["overloads"].append(line)

    method("Init", '@c_result("owned_view") @factory(1,0,_dropKexSession) func init(c_uint role) as KexSession')
    method("Clear", "func clear()")
    attrs = " ".join(f"@c_bytes_view({n})" for n in range(1, 6))
    inputs = ("TransportCore core, bytes clientVersion, bytes serverVersion, bytes clientKexInit, "
              "bytes serverKexInit, bytes serverHostKey")
    method("Begin", f"{attrs} func begin({inputs}) as c_int")
    method("BeginWithPrivate", f'{attrs} @c_span(6,"const void*","size_t") '
           f'func beginWithPrivate({inputs}, Buffer privateKey) as c_int')
    method("Event", "func nextEvent() as c_uint")
    method("Negotiation", "@c_outputs(-1,1) func negotiation() as (c_int, KexSelection)")
    output = '@c_span(0,"void*","size_t")'
    for op, name in (("ExchangeHash", "exchangeHash"), ("Id", "sessionId"), ("HostKey", "hostKey")):
        method(op, f"{output} @c_outputs(-1,3) func {name}(Buffer output) as (c_int, c_size)")
    method("HostKeyAccept", "func acceptHostKey() as c_int")
    method("Fail", "func fail()")
    for op, name in (("EcdhInit", "ecdhInit"), ("EcdhReply", "ecdhReply"), ("NewKeys", "newKeys")):
        extra = " @c_bytes_view(1)" if op == "EcdhReply" else ""
        arg = ", bytes signature" if extra else ""
        method(op + "Prepare", f"{output}{extra} @c_outputs(-1,{5 if extra else 4}) "
               f"func {name}Prepare(Buffer output{arg}, c_size size=0) as (c_int, c_size)")
    span = '@c_span(1,"const void*","size_t")'
    for kind in ("Buffer", "bytes"):
        args = f"TransportCore core, {kind} input"
        method("ReadPrepare", f"{span} @c_outputs(-1,4) func readPrepare({args}) as (c_int, c_size)", "All")
        method("ReadPrepare", f"{span} @c_ref(2) @c_outputs(-1,5) func readPrepare({args}, WireRange range) as (c_int, c_size)")
    for direction in ("Write", "Read"):
        method(direction + "Commit", f"func {direction.lower()}Commit(TransportCore core) as c_int")
        method(direction + "Abort", f"func {direction.lower()}Abort() as c_int")
        method("Activate" + direction, f"func activate{direction}(TransportCore core, c_double timerSeconds) as c_int")
    method("Complete", "func complete(TransportCore core) as bool")
    for op, name in (("Phase", "phase"), ("ReadPending", "readPending"), ("WritePending", "writePending")):
        source.append(f'    extern "xl6SshKexSession{op}" @no_raise get {name}() as c_uint')
    source.extend(['    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()', "end", ""])
    if set(mapping) != set(kex_session(table["functions"])):
        raise ValueError("review KEX session API")
    return "\n".join(source), mapping, tags


def session_mapping(package, table):
    expected, mapping, tags = render(table)
    if expected != (package / "src/kex_session.xl").read_text(encoding="utf8"):
        raise ValueError("KEX session lifetime or language interface")
    header = (package / "include/xlang_xssh_kex_session.h").read_text(encoding="utf8")
    native = (package / "native/kex_session.c").read_text(encoding="utf8")
    adapters = {name: " ".join(body.split()) for name, body in re.findall(
        r"^(?:static (?:inline )?)?\w+ (\w+)\([^;{]+\)\n\{\n(.*?)^\}", native + "\n" + header, re.M | re.S)}

    def check(op, *parts):
        name = op if op[0].islower() else "xl6SshKexSession" + op
        if any(item not in adapters.get(name, "") for item in parts):
            raise ValueError("KEX session adapter " + name)

    check("Init", "xrtSshKexSessionInit(&self->value, (xsshrole)role)", "xrtFree(self)")
    check("Init", "self->access.view = &self->value;", "self->access.writable = &self->value;",
          "*output = &self->access;")
    check("Clear", "xrtSshKexSessionClear(&self->value); releaseTranscript(self, self->backing); self->backing = NULL;")
    check("Drop", "xl6SshKexSessionClear(self); xrtFree(self);")
    check("destroyKexSession", "xl6SshKexSessionDrop(raw);")
    if ".Destroy = destroyKexSession, .DestroyUnadopted = destroyKexSession" not in native:
        raise ValueError("KEX session cleanup")
    check("Begin", "beginSession(self, core, cv, sv, ci, si, host, NULL)")
    check("BeginWithPrivate", "length != XSSH_CURVE25519_PRIVATE_SIZE",
          "beginSession(self, core, cv, sv, ci, si, host, &secret)")
    check("releaseTranscript", "data != self->local[0] && data != self->local[1]")
    check("beginSession", "host.Size > SIZE_MAX - size", "self->local[self->backing == self->local[0]]",
          "xrtSshKexTranscriptWrite(&writer, &original, &packed)", "host.Data = next + size;",
          "xrtSshKexSessionBeginWithPrivate(&self->value, &core->value, &packed, host, *key)",
          "xrtSshKexSessionBegin(&self->value, &core->value, &packed, host)",
          "if (code == XSSH_OK) { releaseTranscript(self, self->backing); self->backing = next; } else { releaseTranscript(self, next); }")
    check("Negotiation", "xrtSshKexSessionNegotiation(self->view, &value)", "self->view->Transcript.ClientKexInit.Data")
    for field in ("KexAlgorithm", "ServerHostKeyAlgorithm", "CipherClientToServer", "CipherServerToClient",
                  "MacClientToServer", "MacServerToClient", "CompressionClientToServer", "CompressionServerToClient"):
        check("Negotiation", f"if (value.{field}.Size) result->{field} = xl6SshMessageRange(client, value.{field}.Data, value.{field}.Size)")
    check("Copy", "if (code != XSSH_OK) return code; *required = view->Size;",
          "if (length < view->Size) return XSSH_ERROR_SPACE;", "memcpy(data, view->Data, view->Size)")
    for op in ("ExchangeHash", "Id", "HostKey"):
        check(op, f"xrtSshKexSession{op}(self->view, &view)", "xl6SshKexSessionCopy(code, &view, data, length, required)")
    check("Event", "xrtSshKexSessionEvent(self->view)")
    for op in ("Fail", "HostKeyAccept", "ReadAbort", "WriteAbort"):
        check(op, f"xrtSshKexSession{op}(self->writable)")
    for op in ("EcdhInit", "EcdhReply", "NewKeys"):
        extra = ", signature" if op == "EcdhReply" else ""
        check(op + "Prepare", "xsshwriter writer = {data, length, size}",
              f"xrtSshKexSession{op}Prepare(self->writable, &writer{extra})", "*next = writer.Size;")
    check("ReadPrepare", "xl6SshMessagePayload(data, length, range, &payload)",
          "xrtSshKexSessionReadPrepare(self->writable, &core->value, payload, self->peer, sizeof(self->peer), required)",
          "return xl6SshKexSessionStatus(code, prior);")
    check("EcdhReplyPrepare", "return xl6SshKexSessionStatus(code, prior);")
    check("Status", "xrtSetErrorTake(prior)", "XCRYPTO_ERROR_SIGNATURE", "XCRYPTO_ERROR_KEY_AGREEMENT")
    check("ReadPrepareAll", "xl6SshKexSessionReadPrepare(self, core, data, length, NULL, required)")
    for op in ("ReadCommit", "WriteCommit", "ActivateWrite", "ActivateRead"):
        extra = ", timer" if op.startswith("Activate") else ""
        check(op, f"xrtSshKexSession{op}(self->writable, &core->value{extra})")
    check("Complete", "xrtSshKexSessionComplete(self->view, &core->value)")
    for name in ("Phase", "ReadPending", "WritePending"):
        check(name, f"return self->view->{name};")
    return mapping, tags
