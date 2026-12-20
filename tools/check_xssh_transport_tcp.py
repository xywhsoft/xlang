"""Verify the SSH TCP adapter, bounded input and scoped Stream access."""

import re


def transport_tcp(items):
    sections = {"if defined(XSSH_FEATURE_TRANSPORT_TCP)", "if defined(XSSH_FEATURE_TRANSPORT_TCP_RANDOM)"}
    return {name: rows for name, rows in items.items() if sections.intersection(rows[0]["guards"])}


def render(table):
    tags = {name: int(row["declaration"].split()[-1].rstrip("u"))
            for key in ("macros", "enumerators") for name, (row,) in transport_tcp(table[key]).items()}
    records = {
        "xsshtransporttcppending": "",
        "xsshtransporttcpconfig": "xsshrekeypolicy Rekey, size_t MaxBannerBytes, uint32 MaxPacketSize, xsshrole Role",
        "xsshtransporttcp": "xsshtransportcore Core, xnetbuf Output, xnetbuf* Input, size_t MaxBannerBytes, size_t ReadSize, "
                            "xsshtransporttcppending WritePending, xsshtransporttcppending ReadPending, uint32 Guard",
    }
    if records != {name: ", ".join(row.get("fieldDeclarations", [])) for name, (row,) in transport_tcp(table["records"]).items()}:
        raise ValueError("review SSH TCP transport and configuration records")
    source = [f"export const c_uint {name} = {value}" for name, value in tags.items()]
    source.extend(['', 'export extern "xsshtransporttcpconfig" struct TransportTcpConfig @header("xlang_xssh_transport_tcp.h")',
                   '    RekeyPolicy Rekey', '    c_size MaxBannerBytes', '    c_uint MaxPacketSize', '    c_uint Role', 'end', '',
                   'extern "xl6SshTransportTcpDrop" @header("xlang_xssh_transport_tcp.h") @no_raise func _dropTransportTcp(TransportTcp value)',
                   '', 'export extern "XL6SshTransportTcp*" class TransportTcp @header("xlang_xssh_transport_tcp.h") '
                   '@lifetime("owned") @policy("xl6SshTransportTcpPolicy") @scope("XL6SshTransportTcpScope")', '    native point handle'])
    mapping = {}

    def method(op, signature, suffix="", helper=False):
        symbol = "xl6SshTransportTcp" + op + suffix
        line = ("static " if op in ("Init", "ConfigInit", "Default") else "") + f'extern "{symbol}" @no_raise ' + signature
        source.append("    " + line)
        if not helper:
            name = "xrtSshTransportTcp" + ("Init" if op == "Default" else op)
            mapping.setdefault(name, dict(owner="TransportTcp", symbol=symbol, direct=False, overloads=[]))["overloads"].append(line)

    method("ConfigInit", "@c_outputs(1,2) func configInit(c_uint role) as (bool, TransportTcpConfig)")
    method("Init", '@c_ref(0) @c_result("owned_view") @factory(3,0,_dropTransportTcp) '
           'func init(TransportTcpConfig config, c_double timerSeconds, c_size inputLimit=0) as TransportTcp')
    method("Default", '@c_result("owned_view") @factory(3,0,_dropTransportTcp) '
           'func init(c_uint role, c_double timerSeconds, c_size inputLimit=0) as TransportTcp')
    method("Clear", "func clear()")
    method("CoreConst", "@c_output(1) func snapshot() as TransportState")
    method("Core", "func rekeyRequest() as bool")
    method("Budget", "@c_output(1) func budget() as RekeyState", helper=True)
    for kind in ("bytes", "Buffer"):
        method("KexConfigure", '@c_span(0,"const void*","size_t") @c_span(1,"const void*","size_t") @c_ref(2) @c_ref(3) '
               f'func kexConfigure({kind} client, {kind} server, KexSelection selection, KexRules rules) as c_int', helper=True)
    for op in ("Read", "Write"):
        method("Set" + op + "AesGcm", f"@c_bytes_view(0) @c_bytes_view(1) func set{op}AesGcm("
               "bytes key, bytes initialIv, c_double timerSeconds) as c_int", helper=True)
        method(op + "Pending", f"get {op.lower()}Pending() as c_uint", helper=True)
    for op in ("KexComplete", "KexReplyNeeded", "ReadKeysPending", "WriteKeysPending"):
        method(op, f"func {op[0].lower() + op[1:]}() as bool", helper=True)
    method("CanApplication", "func canApplication(c_uint direction) as bool", helper=True)
    method("ReadSequence", "get readSequence() as c_uint", helper=True)
    method("WriteSequence", "get writeSequence() as c_uint", helper=True)
    method("InputSize", "get inputSize() as c_size", helper=True)
    method("InputLimit", "get inputLimit() as c_size", helper=True)
    for op in ("Feed", "WritePrepare"):
        for kind in ("bytes", "Buffer"):
            for sliced in (False, True):
                args = kind + " input" + (", WireRange range" if sliced else "")
                if op == "WritePrepare":
                    args += ", c_double timerSeconds"
                attrs = '@c_span(0,"const void*","size_t")' + (" @c_ref(1)" if sliced else "")
                name = op[0].lower() + op[1:]
                method(op, f"{attrs} func {name}({args}) as c_int", "" if sliced else "All", op == "Feed")
    method("IdentificationPrepare", "@c_text_view(0) func identificationPrepare(string banner) as c_int")
    method("IdentificationReadPrepare", "@c_outputs(-1,1) func identificationReadPrepare() as (c_int, WireRange)")
    method("WritePrepareWithPadding", '@c_bytes_view(0) @c_sync_callback(2,-1,0,"last","xlang_xssh_packet.h") '
           'func writePrepareWithPadding(bytes input, c_double timerSeconds, func(Padding) as bool padding) as c_int')
    method("WriteSubmit", "@c_outputs(-1,3) func writeSubmit(TcpStream stream, c_double timerSeconds) as (c_int, c_uint)")
    method("WriteAbort", "func writeAbort() as c_int")
    method("WriteSize", "get writeSize() as c_size")
    method("ReadInspect", "@c_outputs(-1,1) func readInspect() as (c_int, PacketNeed)")
    method("ReadPrepare", '@c_span(0,"void*","size_t") @c_outputs(-1,4,5) '
           'func readPrepare(Buffer plain, c_double timerSeconds) as (c_int, PacketView, bool)')
    method("CopyInput", '@c_span(0,"void*","size_t") @c_ref(1) @c_outputs(-1,4) '
           'func copyInput(Buffer output, WireRange range) as (c_int, c_size)', helper=True)
    method("ReadCommit", "@c_outputs(-1,2) func readCommit(c_double timerSeconds) as (c_int, c_uint)")
    method("ReadAbort", "func readAbort() as c_int")
    source.extend(['    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()', "end", ""])
    if set(mapping) != set(transport_tcp(table["functions"])):
        raise ValueError("review SSH TCP transport API")
    return "\n".join(source), mapping, tags


def transport_tcp_mapping(package, table):
    expected, mapping, tags = render(table)
    if expected != (package / "src/transport_tcp.xl").read_text(encoding="utf8"):
        raise ValueError("SSH TCP transport method or ownership boundary")
    native = (package / "native/transport_tcp.c").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_transport_tcp.h").read_text(encoding="utf8")
    bodies = {name: " ".join(body.split()) for name, body in re.findall(
        r"^(?:static (?:inline )?)?[\w*]+ (\w+)\([^;{]+\)\n\{\n(.*?)^\}", native + "\n" + header, re.M | re.S)}

    def check(op, *parts):
        name = op if op[0].islower() else "xl6SshTransportTcp" + op
        body = bodies.get(name, "")
        for part in parts:
            if part not in body:
                raise ValueError("TCP transport adapter " + name + " missing " + part)
            body = body.split(part, 1)[1]

    if (".CallBegin = beginTransportTcp, .CallEnd = endTransportTcp, .Busy = busyTransportTcp" not in native
            or ".Destroy = destroyTransportTcp, .DestroyUnadopted = destroyTransportTcp" not in native
            or "XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE" not in native):
        raise ValueError("TCP transport callback lifetime and deferred close")
    check("ConfigInit", "*output = (xsshtransporttcpconfig){0};", "*ok = xrtSshTransportTcpConfigInit(output, (xsshrole)role)")
    check("Default", "xrtSshTransportTcpConfigInit(&config, (xsshrole)role)", "xl6SshTransportTcpInit(&config, timer, limit, output)")
    check("Init", "*output = NULL;", "xrtCalloc(1, sizeof(*self))", "if (!self) return -1;",
          "xrtNetBufInit(&self->input, NULL)", "xrtSshTransportTcpInit(&self->value, NULL, config, timer)",
          "xrtNetBufClear(&self->input);", "xrtFree(self);", "self->limit = xl6SshTcpLimit(&self->value, limit);", "self->ready = true;", "*output = self;")
    check("xl6SshTcpLimit", "if (!limit)", "(uint64)transport->Core.Codec.MaxPacketSize + 4u + XSSH_AES_GCM_TAG_SIZE",
          "maximum > SIZE_MAX ? SIZE_MAX", "limit < transport->MaxBannerBytes", "return limit;")
    check("Clear", "if (!self->ready) return;", "self->ready = false;", "xrtSshTransportTcpClear(&self->value);", "xrtNetBufClear(&self->input);")
    check("Drop", "xl6SshTransportTcpClear(self);", "xrtFree(self);")
    check("destroyTransportTcp", "xl6SshTransportTcpDrop(raw);")
    check("beginTransportTcp", "if (core->active)", "return false;", "core->active = true;", "*(XL6SshTransportTcp**)scope = core;")
    check("endTransportTcp", "->active = false;")
    check("busyTransportTcp", "((const XL6SshTransportTcp*)raw)->active")
    check("idleTcpCore", "!self->ready || self->value.ReadPending || self->value.WritePending", "return NULL;", "xrtSshTransportTcpCore(&self->value)")
    check("Core", "idleTcpCore(self)", "core && xrtSshTransportCoreRekeyRequest(core)")
    const = "xrtSshTransportTcpCoreConst(&self->value)"
    check("CoreConst", const, "core ? core->State")
    check("Budget", const, "core ? core->Rekey")
    for op in ("KexComplete", "KexReplyNeeded", "ReadKeysPending", "WriteKeysPending", "CanApplication"):
        check(op, const, "core && xrtSshTransportCore" + op + "(core")
    for direction in ("Read", "Write"):
        check(direction + "Sequence", const, f"core ? core->Codec.{direction}Sequence")
        check(direction + "Pending", f"self->value.{direction}Pending")
        op = "Set" + direction + "AesGcm"
        check(op, "idleTcpCore(self)", "core ? xrtSshTransportCore" + op + "(core, key, iv, timer)")
    check("KexConfigure", "idleTcpCore(self)", "if (!core) return XSSH_ERROR_STATE;",
          "xl6SshTransportProposals(client, clientSize, NULL, server, serverSize, NULL, selection, &left, &right, &chosen)",
          "if (code != XSSH_OK) return code;", "core->State.Role == XSSH_ROLE_CLIENT",
          "xrtSshTransportCoreKexConfigure(core, localClient ? &left : &right, localClient ? &right : &left, &chosen, rules)")
    bounded = "if (!xl6SshMessagePayload(input, length, range, &"
    check("FeedAll", "xl6SshTransportTcpFeed(self, input, length, NULL)")
    check("Feed", "!self->ready || self->value.ReadPending",
          "xl6SshTcpAppend(&self->input, self->limit, input, length, range)")
    check("xl6SshTcpAppend", bounded + "data))", "used = xrtNetBufSize(queue)",
          "used > limit || data.Size > limit - used", "if (!xrtNetBufReserve(queue, data.Size, &span))",
          "memcpy(span.Data, data.Data, data.Size)", "xrtNetBufCommit(queue, data.Size)", "xrtNetBufCancel(queue)")
    check("IdentificationPrepare", "state->Phase != XSSH_TRANSPORT_IDENTIFICATION || state->LocalIdentification",
          "xrtSshTransportTcpIdentificationPrepare(&self->value, banner)")
    front = "!xrtNetBufFront(&self->input, &front) || front.Size < self->value.ReadSize"
    abort = "xrtSshTransportTcpReadAbort(&self->value)"
    check("IdentificationReadPrepare", "*banner = (XL6SshRange){0};",
          "state->Phase != XSSH_TRANSPORT_IDENTIFICATION || state->PeerIdentification",
          "xrtSshTransportTcpIdentificationReadPrepare(&self->value, &self->input, &view)", "if (code != XSSH_OK) return code;",
          front, abort, "xl6SshMessageRange(front.Data, view.Data, view.Size)")
    check("WritePrepareAll", "xl6SshTransportTcpWritePrepare(self, input, length, NULL, timer)")
    check("WritePrepare", bounded + "payload))", "xrtSshTransportTcpWritePrepare(&self->value, payload, timer)")
    check("WritePrepareWithPadding", "{callback, user}", "xrtSshTransportTcpWritePrepareWithPadding(&self->value, payload, xl6SshPaddingInvoke, &source, timer)")
    check("submitTransport", "xrtSshTransportTcpWriteSubmit(call->transport, stream, call->timer, &call->decision)")
    check("WriteSubmit", "*decision = XSSH_REKEY_NONE;", "!self->ready || !self->value.WritePending || !(timer >= 0.0 && timer <= DBL_MAX)",
          "self->value.Core.State.Phase == XSSH_TRANSPORT_CLOSED",
          'xrtValueObjectGet(transport, XRT_STR_LITERAL("handle"))', "{&self->value, timer, XNET_RESULT_ERROR, XSSH_REKEY_NONE}",
          "if (!xl6ForeignTcpVisitV1(owner, submitTransport, &call)) return XNET_RESULT_ERROR;", "*decision = call.decision;", "return call.result;")
    for op in ("WriteAbort", "WriteSize", "ReadAbort"):
        check(op, "xrtSshTransportTcp" + op + "(&self->value)")
    check("ReadInspect", "xrtSshTransportTcpReadInspect(&self->value, &self->input, need)")
    check("ReadPrepare", "*packet = (XL6SshPacketView){0};", "*decoded = false;", "self->value.Core.Codec.ReadMode != XSSH_PACKET_MODE_PLAIN",
          "xrtSshTransportTcpReadPrepare(&self->value, &self->input, &value, plain, capacity, timer)",
          "xl6SshReadStatus(code, clean);", "if (code != XSSH_OK) return code;", "if (workspace)", "xl6SshOffsets(&value, plain)",
          "*decoded = true;", front, abort, "xl6SshOffsets(&value, front.Data)")
    check("CopyInput", "*required = 0;", "!self->ready || !self->value.ReadPending",
          "self->value.ReadPending == XSSH_TRANSPORT_TCP_PENDING_PACKET && self->value.Core.Codec.ReadMode != XSSH_PACKET_MODE_PLAIN",
          "count = self->value.ReadSize", "range->Offset > count || range->Size > count - range->Offset",
          "*required = range->Size;", "range->Size > capacity", "xrtNetBufPeek(&self->input, range->Offset, data, range->Size) == range->Size")
    check("ReadCommit", "xrtSshTransportTcpReadCommit(&self->value, timer, &next)", "*decision = next;")
    return mapping, tags
