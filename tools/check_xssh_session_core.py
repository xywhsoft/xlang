"""Verify the session core, scoped key exchange access and transaction boundaries."""

import re


def session_core(items):
    sections = {"if defined(XSSH_FEATURE_SESSION_CORE)", "if defined(XSSH_FEATURE_SESSION_CORE_RANDOM)"}
    return {name: rows for name, rows in items.items() if sections.intersection(rows[0]["guards"])}


def render(table):
    tags = {name: int(row["declaration"].split()[-1]) for name, (row,) in session_core(table["enumerators"]).items()}
    records = {
        "xsshsessionphase": "", "xsshsessionaction": "", "xsshsessionpacketkind": "",
        "xsshsessionmessage": "xsshdisconnect Disconnect, xsshignore Ignore, uint32 UnimplementedSequence, xsshdebug Debug, "
                              "xsshextinfo ExtInfo, xsshkexsessionpacket Kex, xsshauthsessionpacket Auth, xsshconnectionpacket Connection",
        "xsshsessionpacket": "xsshsessionmessage Message, xbytesview Payload, xsshsessionpacketkind Kind, uint8 Number",
        "xsshsessioncore": "xsshkexexchange Kex, xsshauthsession Auth, xsshconnectionsession Connection, xbytesview WritePayload, "
                           "uint64 WriteOrdinal, uint64 ReadOrdinal, xsshrole Role, xsshsessionpacketkind WritePending, "
                           "xsshsessionpacketkind ReadPending, uint8 WriteMessage, uint8 ReadMessage, bool WriteBound, "
                           "bool Initialized, bool Failed, uint32 Guard",
    }
    if records != {name: ", ".join(row.get("fieldDeclarations", [])) for name, (row,) in session_core(table["records"]).items()}:
        raise ValueError("review SSH session core and packet records")
    source = [f"export const c_uint {name} = {value}" for name, value in tags.items()]
    source.extend(['', 'export extern "XL6SshSessionPacket" struct SessionPacket @header("xlang_xssh_session_core.h")',
                   '    c_uint Kind', '    c_uint Number', '    c_uint Kex', '    c_uint Auth', '    c_uint UnimplementedSequence',
                   '    WireRange Payload', '    ConnectionPacket Connection', 'end', '',
                   'extern "xl6SshSessionCoreDrop" @header("xlang_xssh_session_core.h") @no_raise func _dropSessionCore(SessionCore value)',
                   '', 'export extern "XL6SshSessionCore*" class SessionCore @header("xlang_xssh_session_core.h") '
                   '@lifetime("owned") @policy("xl6SshSessionCorePolicy") @scope("XL6SshSessionScope")', '    native point handle'])
    mapping = {}

    def method(op, signature, suffix="", helper=False):
        symbol = "xl6SshSessionCore" + op + suffix
        line = ("static " if op == "Init" else "") + f'extern "{symbol}" @no_raise ' + signature
        source.append("    " + line)
        if not helper:
            mapping.setdefault("xrtSshSessionCore" + op, dict(owner="SessionCore", symbol=symbol,
                               direct=False, overloads=[]))["overloads"].append(line)

    method("Init", '@c_ref(1) @c_result("owned_view") @factory(4,0,_dropSessionCore) '
           'func init(c_uint role, ChannelsConfig config, c_size globalReplies, ChannelPool pool) as SessionCore')
    method("Init", '@c_ref(1) @c_result("owned_view") @factory(3,0,_dropSessionCore) '
           'func init(c_uint role, ChannelsConfig config, c_size globalReplies=32) as SessionCore', "Config")
    method("Init", '@c_result("owned_view") @factory(2,0,_dropSessionCore) '
           'func init(c_uint role, c_size globalReplies=32) as SessionCore', "Default")
    method("Clear", "func clear()")
    method("Fail", "func fail()")
    method("Phase", "func phase(TransportCore core) as c_uint")
    method("Action", "func action(TransportCore core) as c_uint")
    method("ReadPending", "get readPending() as c_uint", helper=True)
    method("WritePending", "get writePending() as c_uint", helper=True)
    method("WriteBound", "get writeBound() as bool", helper=True)
    method("VersionPrepare", "@c_text_view(2) func versionPrepare(TransportCore core, c_uint direction, string version) as c_int")
    method("VersionCommit", "func versionCommit(TransportCore core) as c_int")
    method("VersionAbort", "func versionAbort(TransportCore core) as c_int")
    method("KexBegin", "@c_bytes_view(1) func kexBegin(TransportCore core, bytes serverHostKey) as c_int")
    method("KexBeginWithPrivate", '@c_bytes_view(1) @c_span(2,"const void*","size_t") '
           'func kexBeginWithPrivate(TransportCore core, bytes serverHostKey, Buffer privateKey) as c_int')
    callback = '@c_sync_callback(0,-1,0,"last","xlang_xssh_session_core.h")'
    method("Kex", callback + " func withKex(func(KexSessionRef) as bool visit) as bool")
    method("KexConst", callback + " func inspectKex(func(KexSessionView) as bool inspect) as bool")
    method("AuthBegin", "@c_ref(1) func authBegin(TransportCore core, AuthGuardPolicy policy, c_double timerSeconds) as c_int")
    method("AuthBegin", "func authBegin(TransportCore core, c_double timerSeconds) as c_int", "Default")
    method("Auth", "@c_outputs(-1,2) func checkAuth(c_double timerSeconds) as (c_int, c_uint)")
    method("AuthConst", "@c_outputs(-1,1) func authBudget() as (c_int, AuthGuardState)")
    method("AuthEvent", "func authEvent() as c_uint", helper=True)
    method("ConnectionConst", "get connected() as bool")
    method("Connection", "@c_outputs(-1,1) func openChannel() as (c_int, c_uint)")
    method("Accept", "@c_ref(0) @c_outputs(-1,2) func acceptChannel(ConnectionPacket packet) as (c_int, c_uint)", helper=True)
    method("Lookup", "@c_outputs(2,3) func lookup(c_uint local) as (bool, ChannelInfo)", helper=True)
    method("Count", "get count() as c_size", helper=True)
    method("ReplyCount", "get globalReplyCount() as c_size", helper=True)
    method("Reserve", "func reserveReplies(c_uint local, c_size capacity) as c_int", helper=True)
    method("Consume", "func consume(c_uint local, c_uint amount) as c_int", helper=True)
    method("Remove", "func removeChannel(c_uint local) as c_int", helper=True)
    method("Discard", "func discardOpening(c_uint local) as c_int", helper=True)
    for op in ("WritePrepare", "WriteTogether", "ReadPrepare"):
        together = op == "WriteTogether"
        read = op == "ReadPrepare"
        for kind in ("bytes", "Buffer"):
            for sliced in (False, True):
                n = (9 if together else 5 if read else 7) + int(sliced)
                idx = 2 if together else 1
                attrs = '@c_span(1,"void*","size_t") ' if together else ""
                attrs += f'@c_span({idx},"const void*","size_t")'
                if sliced:
                    attrs += f" @c_ref({idx + 1})"
                attrs += f" @c_outputs(-1,{n}" + (f",{n + 1}" if together else "") + ")"
                name = "writePrepareAndBind" if together else "readPrepare" if read else "writePrepare"
                args = "TransportCore core, " + ("Buffer wire, " if together else "") + kind + " payload"
                args += (", WireRange range" if sliced else "") + ", c_double timerSeconds"
                if not read:
                    args += ", int64 local=-1, uint64 token=0"
                result = "SessionPacket" if read else "c_uint, c_size" if together else "c_uint"
                method(op, f"{attrs} func {name}({args}) as (c_int, {result})", "" if sliced else "All", together)
    method("WriteBind", '@c_span(1,"void*","size_t") @c_outputs(-1,5) '
           'func writeBind(TransportCore core, Buffer wire, c_double timerSeconds) as (c_int, c_size)')
    method("WriteCommit", "func writeCommit(TransportCore core, c_double timerSeconds) as c_int")
    method("WriteAbort", "func writeAbort(TransportCore core) as c_int")
    method("ReadCommit", "func readCommit(TransportCore core, c_double timerSeconds) as c_int")
    method("ReadAbort", "func readAbort() as c_int")
    source.extend(['    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()', "end", ""])
    if set(mapping) != set(session_core(table["functions"])):
        raise ValueError("review SSH session core API")
    return "\n".join(source), mapping, tags


def session_core_mapping(package, table):
    expected, mapping, tags = render(table)
    if expected != (package / "src/session_core.xl").read_text(encoding="utf8"):
        raise ValueError("SSH session core method or ownership boundary")
    native = (package / "native/session_core.c").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_session_core.h").read_text(encoding="utf8")
    bodies = {name: " ".join(body.split()) for name, body in re.findall(
        r"^(?:static (?:inline )?)?\w+ (\w+)\([^;{]+\)\n\{\n(.*?)^\}", native + "\n" + header, re.M | re.S)}

    def check(op, *parts):
        name = op if op[0].islower() else "xl6SshSessionCore" + op
        body = bodies.get(name, "")
        for part in parts:
            if part not in body:
                raise ValueError("session core adapter " + name + " missing " + part)
            body = body.split(part, 1)[1]

    if (".CallBegin = beginSessionCore, .CallEnd = endSessionCore, .Busy = busySessionCore" not in native
            or ".Destroy = destroySessionCore, .DestroyUnadopted = destroySessionCore" not in native
            or "XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE" not in native):
        raise ValueError("session core callback lifetime and deferred close")
    check("Init", "*output = NULL;", "capacity > (SIZE_MAX - sizeof(XL6SshSessionRoot)) / sizeof(uint64)",
          "xrtCalloc(1, sizeof(*root) + capacity * sizeof(uint64))", "if (!root) return -1;",
          "self = &root->bridge;", "self->state = &root->value;",
          "xl6SshPoolAcquire(pool)", "if (pool && !native)", "tokens = capacity ? (uint64*)(root + 1) : NULL;",
          "xrtSshReplyQueueInit(&route->replies, tokens, capacity)",
          "xrtSshSessionCoreInit(self->state, native, (xsshrole)role, xrtSshChannelsResolve, &route->channels, &route->replies)",
          "xl6SshPoolDrop(pool);", "xrtFree(self);", "if (!xrtSshChannelsInit(&route->channels, native, config))",
          "xrtSshSessionCoreClear(self->state);", "xl6SshPoolDrop(pool);", "xrtFree(self);",
          "route->state = &self->state->Connection;", "route->ready = true;", "self->pool = pool;", "*output = self;")
    check("InitDefault", "xl6SshSessionCoreInit(role, NULL, capacity, NULL, output)")
    check("InitConfig", "xl6SshSessionCoreInit(role, config, capacity, NULL, output)")
    check("Clear", "if (!self->route.ready) return;", "self->route.ready = false;", "xrtSshSessionCoreClear(self->state);",
          "releaseWrite(self);", "xrtSshChannelsClear(&self->route.channels);", "xl6SshPoolDrop(self->pool);", "self->pool = NULL;")
    check("Drop", "xl6SshSessionCoreClear(self);", "xrtFree(self);")
    check("Fail", "xrtSshSessionCoreFail(self->state);", "releaseWrite(self);")
    check("destroySessionCore", "xl6SshSessionCoreDrop(raw);")
    check("beginSessionCore", "if (session->active)", "return false;", "session->active = true;")
    check("endSessionCore", "->active = false;")
    check("VersionPrepare", "xrtSshSessionCoreVersionPrepare(self->state, &core->value, (xsshtransportdirection)direction, version)")
    for op in ("Phase", "Action", "VersionCommit", "VersionAbort"):
        check(op, f"xrtSshSessionCore{op}(self->state, &core->value)")
    for field in ("ReadPending", "WritePending", "WriteBound"):
        check(field, f"return self->state->{field};")
    check("sessionKexBegin", "self->slot ^ 1u;", "host.Size > sizeof(self->host[next])", "host.Data = self->host[next];",
          "xrtSshSessionCoreKexBeginWithPrivate(self->state, &core->value, host, *secret)",
          "xrtSshSessionCoreKexBegin(self->state, &core->value, host)", "if (code == XSSH_OK) self->slot = next;")
    check("KexBeginWithPrivate", "length != XSSH_CURVE25519_PRIVATE_SIZE", "sessionKexBegin(self, core, host, &key)")
    check("KexBegin", "sessionKexBegin(self, core, host, NULL)")
    check("Kex", "self->state->WritePending || self->state->ReadPending", "xrtSshSessionCoreKex(self->state)",
          "xrtSshKexExchangeSession(exchange)", "self->access.writable = state;", "visit(&self->access, context)",
          "self->access.writable = NULL;", "self->access.view = NULL;")
    check("KexConst", "xrtSshSessionCoreKexConst(self->state)", "xrtSshKexExchangeSessionConst(exchange)",
          "XL6SshKexView view = {.view = state};", "inspect(&view, context)")
    check("AuthBegin", "xrtSshSessionCoreAuthBegin(self->state, &core->value, policy, timer)")
    check("Auth", "xrtSshSessionCoreAuth(self->state)", "xrtSshAuthSessionCheck(auth, timer, &result)")
    check("AuthConst", "xrtSshSessionCoreAuthConst(self->state)", "xrtSshAuthSessionBudget(auth, budget)")
    check("ConnectionConst", "xrtSshSessionCoreConnectionConst(self->state)", "xrtSshConnectionSessionActive(connection)")
    check("sessionCanChange", "self->route.ready && !self->state->WritePending && !self->state->ReadPending",
          "xrtSshSessionCoreConnection(self->state) == self->route.state")
    for op in ("Connection", "Accept", "Reserve", "Consume", "Remove", "Discard"):
        target = "Open" if op == "Connection" else op
        check(op, "if (!sessionCanChange(self)) return XSSH_ERROR_STATE;", f"xl6SshConnection{target}(&self->route,")
    check("releaseWrite", "self->state->WritePayload = (xbytesview){0};", "if (self->staged)",
          "xrtSecureZero(self->staged, self->used);", "xrtFree(self->staged);", "self->staged = NULL;", "self->used = 0;")
    check("sessionPrepare", "xl6SshConnectionTargets(&self->route, payload, local, &channel, &queue)",
          "xrtSshSessionCoreWritePrepare(self->state, &core->value, payload, channel, queue, token, timer, &pending)",
          "if (code == XSSH_OK) *kind = pending;")
    bounded = "xl6SshMessagePayload(input, length, range, &payload)"
    stable = "!self->route.ready || self->state->Failed || self->state->WritePending || self->state->ReadPending"
    write = "sessionPrepare(self, core, payload, timer, local, token, kind)"
    bind = "sessionBind(self, core, wire, capacity, timer, size)"
    check("WritePrepare", "*kind = XSSH_SESSION_PACKET_NONE;", bounded, stable, "payload.Size > core->value.Codec.MaxPacketSize",
          "self->staged = xrtMalloc(payload.Size);", "if (!self->staged) return XSSH_ERROR_SPACE;",
          "memcpy(self->staged, payload.Data, payload.Size);", "payload.Data = self->staged;", write,
          "if (code != XSSH_OK) releaseWrite(self);")
    check("sessionBind", "xbytesview payload = self->state->WritePayload;",
          "xl6SshTransportCoreWritePrepare(core, wire, capacity, payload, timer, 0, &written)",
          "xrtSshSessionCoreWriteBind(self->state, &core->value, payload)", "xrtSshTransportCoreWriteAbort(&core->value)",
          "releaseWrite(self);", "*size = written;")
    check("WriteBind", "!self->staged || !self->state->WritePending || self->state->WriteBound", bind)
    check("WriteTogether", bounded, "xrtMemRangesOverlap(wire, capacity, payload.Data, payload.Size)", stable, write, bind,
          "*kind = XSSH_SESSION_PACKET_NONE;", "xl6SshSessionCoreWriteAbort(self, core) != XSSH_OK", "xl6SshSessionCoreFail(self);")
    check("WriteCommit", "connection->WritePending == XSSH_CONNECTION_PACKET_CHANNEL_OPEN",
          "xrtSshSessionCoreWriteCommit(self->state, &core->value, timer)",
          "if (code == XSSH_OK && opening) opening->UserData = &self->route;")
    check("WriteAbort", "xrtSshSessionCoreWriteAbort(self->state, &core->value)", "if (code == XSSH_OK) releaseWrite(self);")
    check("ReadPrepare", "*packet = (XL6SshSessionPacket){0};", bounded,
          "xrtSshSessionCoreReadPrepare(self->state, &core->value, payload, self->access.peer, sizeof(self->access.peer), NULL, timer, &value)",
          "if (code != XSSH_OK) return code;", "xl6SshSessionProject(self, input, &value, packet)")
    check("xl6SshSessionProject", "packet->Kind = value->Kind;", "packet->Number = value->Number;",
          "xl6SshMessageRange(input, value->Payload.Data, value->Payload.Size)", "packet->Kex = value->Message.Kex;",
          "packet->Auth = value->Message.Auth;", "xl6SshConnectionProject(&self->route, input, &value->Message.Connection, &packet->Connection)",
          "xl6SshSessionCoreFail(self);")
    for field in ("Request", "Failure", "Banner", "Method"):
        check("xl6SshSessionProject", "case XSSH_SESSION_PACKET_AUTH:", f"self->state->Auth.{field} = (", "){0};")
    check("ReadCommit", "xrtSshSessionCoreReadCommit(self->state, &core->value, timer)")
    check("ReadAbort", "xrtSshSessionCoreReadAbort(self->state)")
    return mapping, tags
