"""Audit the synchronous TCP session ABI and owned input spans."""

import re

from check_xssh_client_core import client_methods, check_client_core
from check_xssh_session_reader import check_reader, reader_methods


def session_tcp(items):
    sections = {"if defined(XSSH_FEATURE_SESSION_TCP)", "if defined(XSSH_FEATURE_SESSION_TCP_RANDOM)"}
    return {name: rows for name, rows in items.items() if sections.intersection(rows[0]["guards"])}


def render(table):
    records = {
        "xsshsessiontcpconfig": "xsshtransporttcpconfig Transport, xsshchannelresolveproc ChannelResolve, ptr ChannelUserData, xsshreplyqueue* GlobalReplies",
        "xsshsessiontcppacket": "xsshpacketview Transport, xsshsessionpacket Session",
        "xsshsessiontcp": "xsshtransporttcp Transport, xsshsessioncore Session, xsshpacketview ReadPacket, xstrview ReadVersion, "
                         "void* ReadPlain, size_t ReadPlainCapacity, uint32 Guard",
    }
    if (records != {name: ", ".join(row.get("fieldDeclarations", [])) for name, (row,) in session_tcp(table["records"]).items()}
            or session_tcp(table["macros"]) or session_tcp(table["enumerators"])):
        raise ValueError("review SSH TCP session records and constants")
    source = ['export extern "XL6SshSessionTcpPacket" struct SessionTcpPacket @header("xlang_xssh_session_tcp.h")',
              '    PacketView Transport', '    SessionPacket Session', 'end', '',
              'extern "xl6SshSessionTcpDrop" @header("xlang_xssh_session_tcp.h") @no_raise func _dropSessionTcp(SessionTcp value)',
              '', 'export extern "XL6SshSessionTcp*" class SessionTcp @header("xlang_xssh_session_tcp.h") '
              '@lifetime("owned") @policy("xl6SshSessionTcpPolicy") @scope("XL6SshSessionTcpScope")', '    native point handle']
    mapping = {}

    def method(op, signature, suffix="", helper=False):
        symbol = "xl6SshSessionTcp" + op + suffix
        line = ("static " if op in ("Init", "ConfigInit", "Config", "Default") else "") + f'extern "{symbol}" @no_raise ' + signature
        source.append("    " + line)
        if not helper:
            target = {"Default": "Init", "Config": "Init", "AuthDefault": "AuthBegin"}.get(op, op)
            mapping.setdefault("xrtSshSessionTcp" + target, dict(owner="SessionTcp", symbol=symbol, direct=False, overloads=[]))["overloads"].append(line)

    method("ConfigInit", "@c_outputs(1,2) func configInit(c_uint role) as (bool, TransportTcpConfig)")
    options = "c_double timerSeconds, c_size inputLimit=0, c_size globalReplies=32) as SessionTcp"
    method("Init", '@c_ref(0) @c_ref(1) @c_result("owned_view") @factory(5,0,_dropSessionTcp) '
           'func init(TransportTcpConfig config, ChannelsConfig channels, ' + options)
    method("Config", '@c_ref(0) @c_result("owned_view") @factory(4,0,_dropSessionTcp) func init(TransportTcpConfig config, ' + options)
    method("Default", '@c_result("owned_view") @factory(4,0,_dropSessionTcp) func init(c_uint role, ' + options)
    method("Clear", "func clear()")
    method("Phase", "func phase() as c_uint")
    method("Action", "func action() as c_uint")
    method("Transport", "func rekeyRequest() as bool")
    method("TransportConst", "@c_output(1) func snapshot() as TransportState")
    method("Core", '@c_sync_callback(0,-1,0,"last","xlang_xssh_session_core.h") func withKex(func(KexSessionRef) as bool visit) as bool')
    method("CoreConst", '@c_sync_callback(0,-1,0,"last","xlang_xssh_session_core.h") func inspectKex(func(KexSessionView) as bool inspect) as bool')
    method("KexBegin", "@c_bytes_view(0) func kexBegin(bytes serverHostKey) as c_int")
    method("KexBeginWithPrivate", '@c_bytes_view(0) @c_span(1,"const void*","size_t") '
           'func kexBeginWithPrivate(bytes serverHostKey, Buffer privateKey) as c_int')
    method("AuthBegin", "@c_ref(0) func authBegin(AuthGuardPolicy policy, c_double timerSeconds) as c_int")
    method("AuthDefault", "func authBegin(c_double timerSeconds) as c_int")
    method("Auth", "@c_outputs(-1,2) func checkAuth(c_double timerSeconds) as (c_int, c_uint)", helper=True)
    method("AuthConst", "@c_outputs(-1,1) func authBudget() as (c_int, AuthGuardState)", helper=True)
    method("AuthEvent", "func authEvent() as c_uint", helper=True)
    method("ConnectionConst", "get connected() as bool", helper=True)
    method("Connection", "@c_outputs(-1,1) func openChannel() as (c_int, c_uint)", helper=True)
    method("Accept", "@c_ref(0) @c_outputs(-1,2) func acceptChannel(ConnectionPacket packet) as (c_int, c_uint)", helper=True)
    method("Lookup", "@c_outputs(2,3) func lookup(c_uint local) as (bool, ChannelInfo)", helper=True)
    method("Count", "get count() as c_size", helper=True)
    method("ReplyCount", "get globalReplyCount() as c_size", helper=True)
    method("Reserve", "func reserveReplies(c_uint local, c_size capacity) as c_int", helper=True)
    method("Consume", "func consume(c_uint local, c_uint amount) as c_int", helper=True)
    method("Remove", "func removeChannel(c_uint local) as c_int", helper=True)
    method("Discard", "func discardOpening(c_uint local) as c_int", helper=True)
    method("ReadPending", "get readPending() as c_uint", helper=True)
    method("WritePending", "get writePending() as c_uint", helper=True)
    method("InputSize", "get inputSize() as c_size", helper=True)
    method("InputLimit", "get inputLimit() as c_size", helper=True)
    method("IdentificationWritePrepare", "@c_text_view(0) func identificationWritePrepare(string version) as c_int")
    method("IdentificationReadPrepare", "@c_outputs(-1,1) func identificationReadPrepare() as (c_int, WireRange)")
    for kind in ("bytes", "Buffer"):
        for sliced in (False, True):
            tail = "" if sliced else "All"
            args = kind + " input" + (", WireRange range" if sliced else "")
            attrs = '@c_span(0,"const void*","size_t")' + (" @c_ref(1)" if sliced else "")
            method("Feed", f"{attrs} func feed({args}) as c_int", tail, helper=True)
            method("WritePrepare", f"{attrs} @c_outputs(-1,{7 if sliced else 6}) func writePrepare({args}, "
                   "c_double timerSeconds, int64 local=-1, uint64 token=0) as (c_int, c_uint)", tail)
    method("WritePrepareWithPadding", '@c_bytes_view(0) @c_sync_callback(2,-1,0,"last","xlang_xssh_packet.h") @c_outputs(-1,7) '
           'func writePrepareWithPadding(bytes input, c_double timerSeconds, func(Padding) as bool padding, '
           'int64 local=-1, uint64 token=0) as (c_int, c_uint)')
    method("WriteSubmit", "@c_outputs(-1,3) func writeSubmit(TcpStream stream, c_double timerSeconds) as (c_int, c_uint)")
    method("WriteAbort", "func writeAbort() as c_int")
    method("WriteSize", "get writeSize() as c_size")
    method("ReadInspect", "@c_outputs(-1,1) func readInspect() as (c_int, PacketNeed)")
    method("ReadPrepare", "@c_outputs(-1,2) func readPrepare(c_double timerSeconds) as (c_int, SessionTcpPacket)")
    method("CopyInput", '@c_span(0,"void*","size_t") @c_ref(1) @c_outputs(-1,4) '
           'func copyInput(Buffer output, WireRange range) as (c_int, c_size)', helper=True)
    method("ReadCommit", "@c_outputs(-1,2) func readCommit(c_double timerSeconds) as (c_int, c_uint)")
    method("ReadAbort", "func readAbort() as c_int")
    lines, reader, tags = reader_methods(table)
    source[:0] = [f"export const c_uint {name} = {value}" for name, value in tags.items()] + [""]
    source.extend(lines)
    prefix, methods, client, constants = client_methods(table)
    source[:0] = prefix
    source.extend(methods)
    source.extend(['    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()', "end", ""])
    if set(mapping) != set(session_tcp(table["functions"])):
        raise ValueError("review SSH TCP session API")
    return "\n".join(source), mapping | reader | client, tags | constants


def session_tcp_mapping(package, table):
    expected, mapping, tags = render(table)
    if expected != (package / "src/session_tcp.xl").read_text(encoding="utf8"):
        raise ValueError("SSH TCP session method or ownership boundary")
    native = (package / "native/session_tcp.c").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_session_tcp.h").read_text(encoding="utf8")
    bodies = {name: " ".join(body.split()) for name, body in re.findall(
        r"^(?:static (?:inline )?)?[\w*]+ (\w+)\([^;{]+\)\n\{\n(.*?)^\}", native + "\n" + header, re.M | re.S)}

    def check(op, *parts):
        name = op if op[0].islower() else "xl6SshSessionTcp" + op
        body = bodies.get(name, "")
        for part in parts:
            if part not in body:
                raise ValueError("TCP session adapter " + name + " missing " + part)
            body = body.split(part, 1)[1]

    if (".CallBegin = beginSessionTcp, .CallEnd = endSessionTcp, .Busy = busySessionTcp" not in native
            or ".Destroy = destroySessionTcp, .DestroyUnadopted = destroySessionTcp" not in native
            or "XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE" not in native):
        raise ValueError("TCP session callback lifetime and deferred close")
    check("ConfigInit", "xrtSshSessionTcpConfigInit(&config, (xsshrole)role)", "*output = config.Transport;")
    check("Default", "xrtSshSessionTcpConfigInit(&config, (xsshrole)role)",
          "xl6SshSessionTcpInit(&config.Transport, NULL, timer, limit, capacity, output)")
    check("Config", "xl6SshSessionTcpInit(config, NULL, timer, limit, capacity, output)")
    check("Init", "*output = NULL;", "capacity > (SIZE_MAX - sizeof(XL6SshSessionTcp)) / sizeof(uint64)",
          "xrtCalloc(1, sizeof(*self) + capacity * sizeof(uint64))", "if (!self) return -1;",
          "route = &self->bridge.route;", "capacity ? (uint64*)(self + 1) : NULL", ".Transport = *config",
          ".ChannelResolve = xrtSshChannelsResolve", ".ChannelUserData = &route->channels", ".GlobalReplies = &route->replies",
          "xrtSshReplyQueueInit(&route->replies, tokens, capacity)", "xrtNetBufInit(&self->input, NULL)",
          "xrtSshSessionTcpInit(&self->value, NULL, &settings, timer)", "xrtSshChannelsInit(&route->channels, NULL, channels)",
          "xrtSshSessionTcpClear(&self->value)", "xrtNetBufClear(&self->input)", "xrtFree(self)",
          "self->bridge.state = xrtSshSessionTcpCore(&self->value);", "route->state = &self->bridge.state->Connection;",
          "route->ready = true;", "self->limit = xl6SshTcpLimit(&self->value.Transport, limit);", "*output = self;")
    check("Clear", "if (!self->bridge.route.ready) return;", "self->bridge.route.ready = false;",
          "xrtSshSessionTcpClear(&self->value)", "xrtSshChannelsClear(&self->bridge.route.channels)",
          "xrtNetBufClear(&self->input)", "forgetPlain(self);", "xrtFree(self->plain)", "self->plain = NULL;")
    check("Drop", "xl6SshSessionTcpClear(self);", "xrtFree(self);")
    check("destroySessionTcp", "xl6SshSessionTcpDrop(raw);")
    check("beginSessionTcp", "if (session->bridge.active)", "return false;", "session->bridge.active = true;", "*(XL6SshSessionTcp**)scope = session;")
    check("endSessionTcp", "->bridge.active = false;")
    check("busySessionTcp", "((const XL6SshSessionTcp*)raw)->bridge.active")
    for name in ("Phase", "Action", "WriteAbort", "WriteSize"):
        check(name, "xrtSshSessionTcp" + name + "(&self->value)")
    check("Transport", "xrtSshSessionTcpTransport(&self->value)", "!transport->ReadPending && !transport->WritePending",
          "xrtSshTransportCoreRekeyRequest(&transport->Core)")
    check("TransportConst", "xrtSshSessionTcpTransportConst(&self->value)", "transport ? transport->Core.State")
    check("Core", "self->value.Transport.ReadPending || self->value.Transport.WritePending",
          "xrtSshSessionTcpCore(&self->value) && xl6SshSessionCoreKex(&self->bridge, visit, context)")
    check("CoreConst", "xrtSshSessionTcpCoreConst(&self->value) && xl6SshSessionCoreKexConst(&self->bridge, inspect, context)")
    check("tcpKexBegin", "bridge->slot ^ 1u", "host.Size > sizeof(bridge->host[next])",
          "memcpy(bridge->host[next], host.Data, host.Size)", "host.Data = bridge->host[next];",
          "xrtSshSessionTcpKexBeginWithPrivate(&self->value, host, *secret)", "xrtSshSessionTcpKexBegin(&self->value, host)",
          "if (code == XSSH_OK) bridge->slot = next;")
    check("KexBegin", "tcpKexBegin(self, host, NULL)")
    check("KexBeginWithPrivate", "length != XSSH_CURVE25519_PRIVATE_SIZE", "tcpKexBegin(self, host, &key)")
    check("AuthBegin", "xrtSshSessionTcpAuthBegin(&self->value, policy, timer)")
    check("AuthDefault", "xl6SshSessionTcpAuthBegin(self, NULL, timer)")
    for op in ("Auth", "AuthConst", "AuthEvent", "ConnectionConst", "Connection", "Accept", "Consume",
               "Remove", "Discard", "Reserve", "Lookup", "Count", "ReplyCount"):
        check(op, f"xl6SshSessionCore{op}(&self->bridge")
    check("FeedAll", "xl6SshSessionTcpFeed(self, input, length, NULL)")
    check("Feed", "!self->bridge.route.ready || self->value.Transport.ReadPending || self->value.Session.Failed",
          "xl6SshTcpAppend(&self->input, self->limit, input, length, range)")
    check("IdentificationWritePrepare", "xrtSshSessionTcpIdentificationWritePrepare(&self->value, version)")
    front = "!xrtNetBufFront(&self->input, &front) || front.Size < self->value.Transport.ReadSize"
    abort = "xrtSshSessionTcpReadAbort(&self->value)"
    check("IdentificationReadPrepare", "xrtSshSessionTcpIdentificationReadPrepare(&self->value, &self->input, &value)",
          "if (code != XSSH_OK) return code;", front, abort, "xl6SshMessageRange(front.Data, value.Data, value.Size)")
    check("tcpSessionWrite", "self->value.Session.Failed", "self->value.Transport.WritePending || self->value.Transport.ReadPending",
          "xl6SshConnectionTargets(&self->bridge.route, payload, local, &channel, &queue)", "if (code != XSSH_OK) return code;",
          "xrtSshSessionTcpWritePrepareWithPadding(&self->value, payload, channel, queue, token, xl6SshPaddingInvoke, source, timer, &pending)",
          "xrtSshSessionTcpWritePrepare(&self->value, payload, channel, queue, token, timer, &pending)",
          "if (code == XSSH_OK)", "self->value.Session.WritePayload = (xbytesview){0};", "*kind = pending;")
    check("WritePrepareAll", "xl6SshSessionTcpWritePrepare(self, input, length, NULL, timer, local, token, kind)")
    check("WritePrepare", "xl6SshMessagePayload(input, length, range, &payload)",
          "tcpSessionWrite(self, payload, timer, local, token, NULL, kind)")
    check("WritePrepareWithPadding", "{callback, context}", "tcpSessionWrite(self, payload, timer, local, token, &source, kind)")
    check("submitSession", "xrtSshSessionTcpWriteSubmit(call->session, stream, call->timer, &call->decision)")
    check("WriteSubmit", "*decision = XSSH_REKEY_NONE;", "!self->value.Transport.WritePending || self->value.Session.Failed",
          "self->value.Transport.Core.State.Phase == XSSH_TRANSPORT_CLOSED", "!(timer >= 0.0 && timer <= DBL_MAX)",
          "connection->WritePending == XSSH_CONNECTION_PACKET_CHANNEL_OPEN",
          'xrtValueObjectGet(stream, XRT_STR_LITERAL("handle"))', "{&self->value, timer, XNET_RESULT_ERROR, XSSH_REKEY_NONE}",
          "if (!xl6ForeignTcpVisitV1(owner, submitSession, &call)) return XNET_RESULT_ERROR;",
          "if (call.result == XNET_RESULT_OK && opening) opening->UserData = &self->bridge.route;", "*decision = call.decision;")
    check("forgetPlain", "if (self->used) xrtSecureZero(self->plain, self->used)", "self->used = 0;")
    check("ReadInspect", "xrtSshSessionTcpReadInspect(&self->value, &self->input, need)")
    check("tcpSessionWorkspace", "self->value.Transport.Core.Codec.ReadMode == XSSH_PACKET_MODE_PLAIN || self->value.Transport.ReadPending",
          "xrtSshSessionTcpReadInspect(&self->value, &self->input, &need)", "need.WireSize > xrtNetBufSize(&self->input)",
          "need.PlainSize > self->limit", "need.PlainSize > self->capacity", "xrtMalloc(need.PlainSize)",
          "if (!plain) return XSSH_ERROR_SPACE;", "xrtFree(self->plain)", "self->plain = plain;", "self->used = need.PlainSize;")
    forget = "if (!self->value.Transport.ReadPending) forgetPlain(self);"
    check("ReadPrepare", "*packet = (XL6SshSessionTcpPacket){0};", "!(timer >= 0.0 && timer <= DBL_MAX)",
          "self->value.Session.Failed || self->value.Session.ReadPending", "tcpSessionWorkspace(self)",
          "xrtSshSessionTcpReadPrepare(&self->value, &self->input, self->plain, self->used, self->bridge.access.peer, "
          "sizeof(self->bridge.access.peer), NULL, timer, &value)", "xl6SshReadStatus(code, clean);", forget,
          "base = self->plain;", "if (!self->used)", front, abort, "base = front.Data;",
          "xl6SshOffsets(&value.Transport, base)", "xl6SshSessionProject(&self->bridge, base, &value.Session, &packet->Session)",
          abort, "forgetPlain(self);", "*packet = (XL6SshSessionTcpPacket){0};")
    check("CopyInput", "*required = 0;", "!self->value.Transport.ReadPending", "!self->value.Session.ReadPending",
          "count = used ? used : self->value.Transport.ReadSize",
          "range->Offset > count || range->Size > count - range->Offset", "*required = range->Size;",
          "range->Size > capacity", "memcpy(data, plain + range->Offset, range->Size)",
          "xrtNetBufPeek(&self->input, range->Offset, data, range->Size) == range->Size")
    check("ReadCommit", "xrtSshSessionTcpReadCommit(&self->value, timer, &next)", forget, "*decision = next;")
    check("ReadAbort", abort, forget)
    check_reader(check)
    check_client_core(check)
    return mapping, tags
