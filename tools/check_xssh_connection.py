"""Check the connection session and its private channel and FIFO ownership."""

import re


def connection_session(items):
    return {name: rows for name, rows in items.items()
            if "if defined(XSSH_FEATURE_CONNECTION_SESSION)" in rows[0]["guards"]}


def render(table):
    tags = {name: int(row["declaration"].split()[-1]) for name, (row,) in connection_session(table["enumerators"]).items()}
    fields = {
        "xsshconnectionpacketkind": "",
        "xsshconnectionqueueaction": "",
        "xsshconnectionmessage": "xsshglobalrequest GlobalRequest, xbytesview GlobalSuccess, xsshchannelopen ChannelOpen, "
                                 "xsshchannelconfirmation ChannelConfirmation, xsshchannelopenfailure ChannelOpenFailure, "
                                 "xsshchanneladjust ChannelAdjust, xsshchanneldata ChannelData, "
                                 "xsshchannelextendeddata ChannelExtendedData, xsshchannelrequest ChannelRequest, uint32 Recipient",
        "xsshconnectionpacket": "xsshconnectionmessage Message, uint64 ReplyToken, xsshconnectionpacketkind Kind, bool HasReplyToken",
        "xsshconnectionsession": "xsshchannelcore ChannelBefore, xsshchannelcore ChannelPending, xsshreplyqueue QueueBefore, "
                                 "xsshchannelcore* Channel, xsshreplyqueue* Queue, xsshreplyqueue* GlobalReplies, "
                                 "xsshchannelresolveproc Resolve, ptr UserData, uint64 QueueToken, uint64 WriteOrdinal, "
                                 "uint64 ReadOrdinal, xsshconnectionpacketkind WritePending, xsshconnectionpacketkind ReadPending, "
                                 "xsshconnectionqueueaction QueueAction, xsshrole Role, bool Active, bool Failed, uint32 ObjectGuard",
    }
    if ({key: ", ".join(row.get("fieldDeclarations", [])) for key, (row,) in connection_session(table["records"]).items()} != fields
            or set(connection_session(table["callbacks"])) != {"xsshchannelresolveproc"}):
        raise ValueError("review SSH connection packet, queue and resolver records")
    source = [f"export const c_uint {name} = {value}" for name, value in tags.items()]
    source.extend(['', 'export extern "XL6SshConnectionPacket" struct ConnectionPacket @header("xlang_xssh_connection.h")'])
    packet = ("c_uint Kind, bool HasReplyToken, uint64 ReplyToken, c_uint Recipient, c_uint Sender, c_uint Window, "
              "c_uint MaxPacket, c_uint Reason, c_uint Bytes, c_uint DataType, bool WantReply, WireRange Name, "
              "WireRange Fields, WireRange Description, WireRange Language, WireRange Data")
    source.extend("    " + field for field in packet.split(", "))
    source.extend(['end', '', 'extern "xl6SshConnectionDrop" @header("xlang_xssh_connection.h") @no_raise '
                   'func _dropConnection(ConnectionSession value)', '',
                   'export extern "XL6SshConnectionSession*" class ConnectionSession @header("xlang_xssh_connection.h") '
                   '@lifetime("owned") @policy("xl6SshConnectionPolicy")', "    native point handle"])
    mapping = {}

    def method(op, signature, suffix="", helper=False):
        symbol = "xl6SshConnection" + op + suffix
        line = ("static " if op == "Init" else "") + f'extern "{symbol}" @no_raise ' + signature
        source.append("    " + line)
        if not helper:
            mapping.setdefault("xrtSshConnectionSession" + op, dict(owner="ConnectionSession", symbol=symbol,
                               direct=False, overloads=[]))["overloads"].append(line)

    method("Init", '@c_ref(1) @c_result("owned_view") @factory(3,0,_dropConnection) '
           'func init(c_uint role, ChannelsConfig config, c_size globalReplies=32) as ConnectionSession')
    method("Init", '@c_result("owned_view") @factory(2,0,_dropConnection) '
           'func init(c_uint role, c_size globalReplies=32) as ConnectionSession', "Default")
    method("Clear", "func clear()")
    method("Begin", "func begin(TransportCore core) as c_int")
    method("Active", "get active() as bool")
    method("Count", "get count() as c_size", helper=True)
    method("ReplyCount", "get globalReplyCount() as c_size", helper=True)
    method("Open", "@c_outputs(-1,1) func openChannel() as (c_int, c_uint)", helper=True)
    method("Accept", "@c_ref(0) @c_outputs(-1,2) func acceptChannel(ConnectionPacket packet) as (c_int, c_uint)", helper=True)
    method("Lookup", "@c_outputs(2,3) func lookup(c_uint local) as (bool, ChannelInfo)", helper=True)
    method("Reserve", "func reserveReplies(c_uint local, c_size capacity) as c_int", helper=True)
    method("Consume", "func consume(c_uint local, c_uint amount) as c_int", helper=True)
    method("Remove", "func removeChannel(c_uint local) as c_int", helper=True)
    method("Discard", "func discardOpening(c_uint local) as c_int", helper=True)
    for direction in ("write", "read"):
        op = direction.title()
        method(op + "Pending", f"get {direction}Pending() as c_uint", helper=True)
        for kind in ("bytes", "Buffer"):
            for sliced in (False, True):
                attrs = '@c_span(1,"const void*","size_t")' + (" @c_ref(2)" if sliced else "")
                args = f"TransportCore core, {kind} input" + (", WireRange range" if sliced else "")
                if direction == "read":
                    attrs += f" @c_outputs(-1,{5 if sliced else 4})"
                    result = "(c_int, ConnectionPacket)"
                else:
                    args += ", int64 local=-1, uint64 token=0"
                    result = "c_int"
                method(op + "Prepare", f"{attrs} func {direction}Prepare({args}) as {result}", "" if sliced else "All")
        method(op + "Commit", f"func {direction}Commit(TransportCore core) as c_int")
        method(op + "Abort", f"func {direction}Abort() as c_int")
    method("Fail", "func fail()")
    source.extend(['    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()', "end", ""])
    if set(mapping) != set(connection_session(table["functions"])):
        raise ValueError("review SSH connection session API")
    return "\n".join(source), mapping, tags


def connection_mapping(package, table):
    expected, mapping, tags = render(table)
    if expected != (package / "src/connection.xl").read_text(encoding="utf8"):
        raise ValueError("SSH connection session method or ownership boundary")
    native = (package / "native/connection.c").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_connection.h").read_text(encoding="utf8")
    bodies = {name: " ".join(body.split()) for name, body in re.findall(
        r"^(?:static (?:inline )?)?\w+ (\w+)\([^;{]+\)\n\{\n(.*?)^\}", native + "\n" + header, re.M | re.S)}

    def check(op, *parts):
        name = op if op[0].islower() else "xl6SshConnection" + op
        body = bodies.get(name, "")
        for part in parts:
            if part not in body:
                raise ValueError("connection adapter " + name + " missing " + part)
            body = body.split(part, 1)[1]

    if ".Destroy = destroyConnectionSession, .DestroyUnadopted = destroyConnectionSession" not in native:
        raise ValueError("connection session adoption policy")
    check("Init", "*output = NULL;", "replies > (SIZE_MAX - sizeof(XL6SshConnectionRoot)) / sizeof(uint64)",
          "xrtCalloc(1, sizeof(*root) + replies * sizeof(uint64))", "if (!root) return -1;",
          "self->state = &root->state;",
          "xrtSshReplyQueueInit(&self->replies, tokens, replies)",
          "xrtSshConnectionSessionInit(self->state, (xsshrole)role, xrtSshChannelsResolve, &self->channels, &self->replies)",
          "xrtFree(self);", "if (!xrtSshChannelsInit(&self->channels, NULL, config))", "xrtFree(self);",
          "self->ready = true;", "*output = self;")
    check("InitDefault", "xl6SshConnectionInit(role, NULL, replies, output)")
    check("Drop", "xl6SshConnectionClear(self);", "xrtFree(self);")
    check("Clear", "if (!self->ready) return;", "self->ready = false;", "xrtSshConnectionSessionClear(self->state);",
          "xrtSshChannelsClear(&self->channels);", "self->replies = (xsshreplyqueue){0};")
    check("destroyConnectionSession", "xl6SshConnectionDrop(raw);")
    check("canChangeChannels", "xrtSshConnectionSessionActive(self->state) &&",
          "self->state->ReadPending == XSSH_CONNECTION_PACKET_NONE &&",
          "self->state->WritePending == XSSH_CONNECTION_PACKET_NONE;")
    guard = "if (!canChangeChannels(self)) return XSSH_ERROR_STATE;"
    check("Open", guard, "xrtSshChannelsOpen(&self->channels, &channel)")
    check("Accept", guard, "packet->Kind != XSSH_CONNECTION_PACKET_CHANNEL_OPEN", "open.Sender = packet->Sender;",
          "open.Window = packet->Window;", "open.MaxPacket = packet->MaxPacket;", "xrtSshChannelsAccept(&self->channels, &open, &channel)")
    check("Reserve", guard, "if (capacity > channel->ReplyLimit) return XSSH_ERROR_SPACE;", "xrtSshChannelReplyReserve(channel, capacity)")
    check("Consume", guard, "xrtSshChannelsGet(&self->channels, local)", "xrtSshChannelCoreDataConsume(&channel->Core, amount)")
    check("Discard", "channel->UserData || xrtSshChannelCorePhase(&channel->Core) != XSSH_CHANNEL_CORE_OPENING")
    check("Targets", "payload.Data[0] == XSSH_MSG_CHANNEL_OPEN && channel->UserData")
    check("WriteCommit", "self->state->WritePending == XSSH_CONNECTION_PACKET_CHANNEL_OPEN",
          "xrtSshConnectionSessionWriteCommit(self->state, &core->value)", "if (code == XSSH_OK && opening) opening->UserData = self;")
    check("Project", "packet->Kind == XSSH_CONNECTION_PACKET_CHANNEL_CONFIRMATION",
          "packet->Kind == XSSH_CONNECTION_PACKET_CHANNEL_OPEN_FAILURE", "((xsshchannel*)self->state->Channel)->UserData != self",
          "xrtSshConnectionSessionFail(self->state);", "return XSSH_ERROR_PROTOCOL;")
    check("Lookup", "xrtSshChannelsConstGet(&self->channels, local)", "*found = xl6SshChannelInfo(channel, result) == 0;")
    for op in ("Remove", "Discard"):
        check(op, guard, "xrtSshReplyQueueCount(&channel->Replies)", f"xrtSshChannels{op}(&self->channels, local)")
    bounded = "if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;"
    check("WritePrepare", bounded, "if (local < -1 || local > (int64)UINT32_MAX)", guard,
          "xl6SshConnectionTargets(self, payload, local, &target, &replies)", "if (status != XSSH_OK) return status;",
          "xrtSshConnectionSessionWritePrepare(self->state, &core->value, payload, target, replies, token)")
    check("Targets", "if (local < -1 || local > (int64)UINT32_MAX)", "*target = NULL;", "*replies = NULL;",
          "xrtSshChannelsGet(&self->channels, (uint32)local)", "*target = &channel->Core;",
          "xrtSshChannelRequestRead(payload, &request)", "if (request.WantReply) *replies = &channel->Replies;")
    check("ReadPrepare", "*result = (XL6SshConnectionPacket){0};", bounded,
          "xrtSshConnectionSessionReadPrepare(self->state, &core->value, payload, &packet)",
          "if (status != XSSH_OK) return status;", "xl6SshConnectionProject(self, input, &packet, result)")
    check("Project", "result->Kind = packet->Kind;",
          "result->HasReplyToken = packet->HasReplyToken;", "if (packet->HasReplyToken) result->ReplyToken = packet->ReplyToken;")
    for name in tags:
        if name.startswith("XSSH_CONNECTION_PACKET_") and not name.endswith("_NONE"):
            check("Project", "case " + name + ":")
    for member, field in (("GlobalRequest", "Name"), ("GlobalRequest", "Fields"), ("ChannelOpen", "Type"),
                          ("ChannelOpen", "Fields"), ("ChannelConfirmation", "Fields"), ("ChannelOpenFailure", "Language"),
                          ("ChannelOpenFailure", "Description"), ("ChannelData", "Data"), ("ChannelExtendedData", "Data"),
                          ("ChannelRequest", "Type"), ("ChannelRequest", "Fields"), ("GlobalSuccess", "")):
        path = "message->" + member + ("." + field if field else "")
        target = {"Type": "Name", "": "Fields"}.get(field, field)
        check("Project", f"result->{target} = xl6SshMessageRange(input, {path}.Data, {path}.Size);")
    for op in ("Begin", "WriteCommit", "ReadCommit"):
        check(op, f"xrtSshConnectionSession{op}(self->state, &core->value)")
    for op in ("WriteAbort", "ReadAbort", "Fail", "Active"):
        check(op, f"xrtSshConnectionSession{op}(self->state)")
    check("WritePrepareAll", "xl6SshConnectionWritePrepare(self, core, input, length, NULL, local, token)")
    check("ReadPrepareAll", "xl6SshConnectionReadPrepare(self, core, input, length, NULL, result)")
    return mapping, tags
