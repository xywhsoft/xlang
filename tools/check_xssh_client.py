"""Check the managed XSSH client, notification order and input lifetimes."""

import json
import re


EVENTS = ["Open", "Ready", "HostKey", "Authenticate", "Packet", "Data", "Rekey", "Error", "End",
          "HighWater", "LowWater", "Drain", "Close", "Channel", "Global"]
CLIENT_FIELDS = ["xsshclientevents." + name for name in EVENTS]


def client(items):
    features = {"if defined(XSSH_FEATURE_CLIENT" + suffix + ")" for suffix in ("", "_SESSION", "_PTY", "_FORWARD", "_FUTURE", "_DIAL")}
    return {name: rows for name, rows in items.items() if features.intersection(rows[0]["guards"])}


def client_api(table):
    records = client(table["records"])
    if set(records) != {"xsshclient", "xsshclientconfig", "xsshclientevents", "xsshclientstate",
                        "xsshclientchanneldecision", "xsshclientchannelevent", "xsshclientglobalevent",
                        "xsshclientchannelnotice", "xsshclientglobalnotice", "xsshclientwait", "xsshclientchannelwait"}:
        raise ValueError("review XSSH client records")
    fields = records["xsshclientevents"][0]["fieldDeclarations"]
    if [re.search(r"\(\*(\w+)\)", field)[1] for field in fields] != EVENTS:
        raise ValueError("review XSSH client notification order")
    layout = ", ".join(records["xsshclientconfig"][0]["fieldDeclarations"])
    if layout != ("xsshclientcoreconfig Core, xsshchannelsconfig Channels, int64 ReadyTimeout, "
                  "size_t ControlInitial, size_t ControlLimit, size_t GlobalReplyLimit"):
        raise ValueError("review XSSH client config layout")
    callbacks = client(table["callbacks"])
    if set(callbacks) != {"xsshclientbuildproc", "xsshclientchannelopenproc"}:
        raise ValueError("review XSSH client builder callbacks")
    for name, layout in (
            ("xsshclientchannelnotice", "xsshchannel* Channel, uint64 ReplyToken, uint32 Reason, "
             "xsshclientchannelevent Event, bool HasReplyToken, bool Incoming"),
            ("xsshclientglobalnotice", "uint64 ReplyToken, xsshclientglobalevent Event")):
        if ", ".join(records[name][0]["fieldDeclarations"]) != layout:
            raise ValueError("review XSSH client notice layout")
    tags = {name: int(row["declaration"].split()[-1]) for name, (row,) in client(table["enumerators"]).items()}
    macros = client(table["macros"])
    (session_type,) = macros.pop("XSSH_CHANNEL_TYPE_SESSION")
    for name, (row,) in macros.items():
        value = row["declaration"].split()[-1]
        tags[name] = int(value.removeprefix("INT64_C(").removesuffix(")").removesuffix("u"))
    waits = {k: v for k, v in tags.items() if k.startswith(("XSSH_CLIENT_WAIT_", "XSSH_CLIENT_CHANNEL_WAIT_"))}
    if len(waits) != 7 or any(f"export const c_uint {k} = {v}" not in DECLARATIONS.splitlines() for k, v in waits.items()):
        raise ValueError("review XSSH client wait conditions")
    if len(tags) != 29:
        raise ValueError("review XSSH client constants")
    source = []
    for name, value in tags.items():
        if name in waits:
            continue
        kind = "int64" if name == "XSSH_CLIENT_READY_TIMEOUT_DEFAULT" else "c_uint"
        source.append(f"export const {kind} {name} = {value}")
    value = tags["XSSH_CHANNEL_TYPE_SESSION"] = json.loads(session_type["declaration"].split()[-1])
    source.extend(["", f"export const string XSSH_CHANNEL_TYPE_SESSION = {json.dumps(value)}", "", *DECLARATIONS.splitlines()])
    groups = {
        "ConfigInit": "ConfigInit", "Init": "Connect ListenOnce Dial DialCancel", "Clear": "Close", "Attach": "ListenOnce",
        "Dial": "Dial DialCancel",
        "NetEvents": "Connect ListenOnce Dial DialCancel", "NetData": "Connect ListenOnce Dial DialCancel",
        "State": "State", "IsCurrent": "IsCurrent", "Stream": "Stream", "Session": "Session", "Reader": "Reader",
        "Channels": "Channels", "GlobalReplies": "GlobalReplies", "GlobalReplyReserve": "GlobalReplyReserve",
        "WaitAsync": "WaitAsync", "ChannelWaitAsync": "ChannelWaitAsync", "ChannelReadAsync": "ChannelReadAsync",
        "ChannelReplyAsync": "ChannelReplyAsync", "GlobalReplyAsync": "GlobalReplyAsync",
        "Send": "Send", "Build": "Build", "ChannelOpen": "ChannelOpen", "ChannelAccept": "ChannelAccept",
        "ChannelReject": "ChannelReject", "OwnsChannel": "OwnsChannel Lookup", "ChannelFlush": "ChannelFlush",
        "ChannelAdjust": "ChannelAdjust", "ChannelEof": "ChannelEof", "ChannelClose": "ChannelClose",
        "Continue": "Password Identity", "HostKeyAccept": "HostKeyAccept", "HostKeyReject": "HostKeyReject",
        "PacketAccept": "PacketAccept", "PacketReject": "PacketReject", "PacketRetry": "PacketRetry", "Abort": "Abort",
    }
    for method in ("SessionOpen", "SessionRequest", "SessionEnv", "SessionShell", "SessionExec", "SessionSubsystem",
                   "SessionSignal", "SessionBreak", "SessionPty", "SessionResize", "DirectTcpipOpen", "ForwardedTcpipAccept",
                   "TcpipForward", "TcpipForwardCancel"):
        groups[method] = method
    mapping = {}
    for name, methods in groups.items():
        symbols = ["xl6SshClient" + part if part != "Close" else "xl6ForeignViewCloseV1" for part in methods.split()]
        lines = [next(line.strip() for line in source if f'extern "{op}"' in line) for op in symbols]
        owner = "Client" if name in ("ConfigInit", "Init", "Clear", "NetEvents", "NetData", "Attach", "Dial") else "ClientEvent"
        mapping["xrtSshClient" + name] = dict(owner=owner, direct=False, symbol=symbols[0], overloads=lines)
    if set(mapping) != set(client(table["functions"])):
        raise ValueError("review XSSH client function coverage")
    return "\n".join(source), mapping, tags


def client_mapping(package, table):
    source, mapping, tags = client_api(table)
    if source != (package / "src/client.xl").read_text(encoding="utf8").rstrip("\n"):
        raise ValueError("review XSSH client scope and signatures")
    header = (package / "include/xlang_xssh_client.h").read_text(encoding="utf8")
    impl = (package / "native/client.c").read_text(encoding="utf8")
    if "struct XL6SshClient { XL6SshStream link;" not in " ".join(header.split()):
        raise ValueError("review XSSH client ownership prefix")
    for name in re.findall(r'extern "(xl6SshClient\w+)"', source):
        if name + "(" not in header or name + "(" not in impl:
            raise ValueError(f"missing XSSH client adapter {name}")
    for name in mapping:
        if name + "(" not in impl:
            raise ValueError(f"missing XSSH client path to {name}")
    events = ", ".join("client" + name.removesuffix("Water") for name in EVENTS)
    if "xsshclientevents clientEvents = { " + events + " };" not in " ".join(impl.split()):
        raise ValueError("review XSSH client event dispatch")

    def check(fn, *fragments):
        group = re.search(r"\n(?:static )?(?:const )?\w+\*? " + fn + r"\(.*?\n\}", impl, re.S)
        method = " ".join(group[0].split()) if group else ""
        position = 0
        for fragment in fragments:
            index = method.find(fragment, position)
            if index == -1:
                raise ValueError(f"review client lifetime or input handling in {fn}: {fragment}")
            position = index + len(fragment)

    check("clientNotify", "if (self->link.failed)", "xl6ErrorScopeBegin(&scope)", "self->handler(&event, self->link.data)",
          "xl6ErrorScopeEnd(&scope)", "self->link.failed = true;", "xrtSshClientAbort(&self->value)",
          "xl6CallbackFailureRecordV1(result)", "return XSSH_SESSION_STREAM_ABORT;")
    check("deferHost", "return XSSH_CLIENT_HOST_DEFER;")
    check("startClient", "(!listen && !port)", "version.Size > XSSH_IDENTIFICATION_MAX",
          "user.Size > SIZE_MAX - sizeof(XL6SshClient) - version.Size", "config->ReadyTimeout < 0",
          "xrtNetAddrTryParse(&target, address, port)", "xl6SshStreamAllocate(sizeof(XL6SshClient) + user.Size + version.Size",
          "memcpy(storage, user.Data, user.Size)", "memcpy(storage + user.Size, version.Data, version.Size)",
          "options.Core.HostKey = deferHost", "options.GlobalReplyLimit = config->GlobalReplyLimit",
          "xrtSshClientInit(&self->value, &options, &clientEvents, self)", "xl6SshStreamDrop(link)",
          "link->client = true", "link->session = xrtSshClientStream(&self->value)",
          "link->dispatch = xrtSshClientNetEvents()", "link->dispatchData = xrtSshClientNetData(&self->value)",
          "dialClient(self, engine, resolver, dial, address, port, cancel)", "xl6SshStreamDrop(link)",
          "xl6SshStreamSubmit(link, engine, target, listen)")
    for name, listen in (("Connect", "false"), ("ListenOnce", "true")):
        check("xl6SshClient" + name, "startClient(" + listen + ", NULL, NULL, NULL, engine, config, user, address, port, handler, data, owner, affinity, version, output)")
    check("xl6SshClientDialConfigInit", "xrtNetDialConfigInit(output)")
    check("xl6SshClientDialConfigValid", "xrtTakeError()", "xrtNetDialConfigValid(options)", "xrtSetErrorTake(saved)")
    check("xl6SshClientDial", "xrtNetDialConfigValid(options)", "startClient(false, resolver, options, NULL, engine",
          "options->Affinity, version, output)")
    check("xl6SshClientDialCancel", "xl6CancellationTokenHandlePolicyV1Get()", "xrtCancelRequested(access.raw)",
          "xrtSetErrorKind(XERR_CANCELLED)", "startClient(false, resolver, options, access.raw, engine",
          "xl6NativeHandleAccessEndV1(&access)", "xl6SshClientDrop(*output)", "*output = NULL")
    check("visitResolver", "xl6NetResolverHandlePolicyV1Get()", "XL6_NATIVE_HANDLE_ACCESS_CALL_V1",
          "xl6ExecutionResourceEnterV1(access.raw, true, &scope)", "call->resolver = scope.resolver",
          "xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, handle), NULL, submitDial, call)",
          "call->resolver = NULL", "xl6ExecutionResourceLeaveV1(&scope)", "xl6NativeHandleAccessEndV1(&access)")
    check("submitDial", "xrtNetEngineCurrent(engine)", "xrtNetEnginePin(engine)", "call->self->link.engine = engine",
          "xrtSshClientDial(&call->self->value, engine, call->resolver, call->host, call->port, call->options, dialDone, call)")
    check("dialDone", "call->peer = peer", "result == XNET_RESULT_OK && peer",
          "xl6SshStreamAdoptDial(&call->self->link, peer)", "xrtNetStreamAbort(peer)", "xrtErrorRef(error)",
          "xrtEventSet(&call->ready)", "xrtAtomic32Store(&call->completed, 1, XMEMORY_RELEASE)")
    check("dialClient", "!host.Size", "host.Size == SIZE_MAX", "memchr(host.Data, 0, host.Size)",
          "name[host.Size] = 0", "visitResolver(engine, resolver, &call)", "xrtFree(name)",
          "xrtCancelWatch(cancel, cancelDial, call.operation)", "if (!ok) (void)xrtNetDialCancel(call.operation)",
          "xrtEventWait(&call.ready)", "xrtAtomic32Load(&call.completed, XMEMORY_ACQUIRE)",
          "xrtCancelUnwatchChecked(watch)", "xrtNetDialDestroy(call.operation)", "self->link.peer = call.peer",
          "if (call.peer && !call.managed)", "xrtNetStreamAbort(call.peer)",
          "xrtNetStreamWaitRetired(call.peer, XRT_WAIT_FOREVER)", "xrtNetStreamPollRetired(call.peer)",
          "xrtEventUnit(&call.ready)", "if (ok && call.managed) return true")
    check("cancelDial", "xrtNetDialCancel(raw)")
    check("xl6SshClientPort", "xl6SshStreamPort(&self->link)")
    check("xl6SshClientAttach", "xrtSshClientAttach(&self->value, peer)")
    check("xl6SshClientRelease", "self->link.session && xrtSshClientClear(&self->value)", "self->link.session = NULL")
    check("xl6SshClientWakeNotify", "xrtSshClientIsCurrent(&self->value)", ".kind = CLIENT_WAKE")
    check("xl6SshClientGlobalReplyReserve", "capacity > event->client->value.Config.GlobalReplyLimit",
          "xrtSshClientGlobalReplyReserve(&event->client->value, capacity)")
    check("xl6SshClientHostKey", "!event->client->value.HostNotified", "xrtSshSessionReaderHostKey(reader)",
          "view.Size > capacity", "memcpy(output, view.Data, view.Size)")
    for decision in ("Accept", "Reject"):
        check("xl6SshClientHostKey" + decision, "!event->client->value.HostNotified",
              "event->kind != CLIENT_HOST_KEY && event->kind != CLIENT_WAKE", "xrtSshClientHostKey" + decision)
    check("buildAttempt", "attempt->build(core, output, auth, attempt->input)", "code != XSSH_ERROR_SPACE",
          "core->Config.Authenticate = NULL", "core->Config.AuthenticateData = NULL")
    check("authenticate", "self->authenticating", "!self->value.AuthNotified && !self->retryAuth",
          "event->kind != CLIENT_AUTHENTICATE && event->kind != CLIENT_WAKE", "self->authenticating = true",
          "core->Config.AuthenticateData = &attempt", "xrtSshClientContinue(&self->value)",
          "core->Config.Authenticate = NULL", "core->Config.AuthenticateData = NULL",
          "xrtSecureZero(core->Output, core->OutputCapacity)", "self->authenticating = false",
          "self->retryAuth = code != XSSH_OK", "XSSH_SESSION_ACTION_WRITE_AUTH_REQUEST")
    check("xl6SshClientIdentity", "xl6SshIdentityFields(input, length, view, &identity)", "xrtSshClientEd25519Auth")
    check("xl6SshClientMethods", "methods.Size > capacity", "memcpy(output, methods.Data, methods.Size)")
    check("xl6SshClientPacket", "*size > capacity", "memcpy(output, packet->Session.Payload.Data, *size)")
    check("xl6SshClientDecide", "event->kind != CLIENT_PACKET", "decision > XSSH_SESSION_STREAM_ABORT")
    for action in ("Accept", "Reject", "Retry"):
        check("xl6SshClientPacket" + action, "event->kind != CLIENT_WAKE", "xrtSshClientPacket" + action)
    check("xl6SshClientAbort", "event->kind == CLIENT_PACKET || event->kind == CLIENT_CLOSE", "xrtSshClientAbort(")
    check("clientChannel", "notice->Channel ? notice->Channel->Core.Local : 0", ".Reason = notice->Reason",
          ".ReplyToken = notice->ReplyToken", ".HasReplyToken = notice->HasReplyToken")
    check("clientGlobal", ".HasReplyToken = true", ".ReplyToken = notice->ReplyToken")
    check("clientWritable", "!event->client->building", "== XSSH_CLIENT_READY", "event->kind == CLIENT_WAKE")
    check("clientChannelAt", "xrtSshChannelsGet(channels, local)", "xrtSshClientOwnsChannel(client, channel)")
    check("buildClientOpen", "builder->client->building = true", "builder->write(&wrapper, builder->data)",
          "builder->client->building = false", "wrapper.code != XSSH_OK", "XSSH_ERROR_CALLBACK")
    check("measureClient", "!limit || limit > sizeof(scratch)", "buildClientOpen(&writer, channel, &builder)",
          "xrtSecureZero(scratch, limit)", "if (code == XSSH_OK) *size = writer.Size")
    check("xl6SshClientMeasureOpen", "xrtSshChannelCorePhase(channel) != XSSH_CHANNEL_CORE_OPENING",
          "xsshchannelcore snapshot = *channel", "measureClient(&snapshot")
    check("clientOutput", "!clientWritable(event)", "local < -1 || local > UINT32_MAX",
          "local >= 0 && !channel", "channelReply && !channel", "channelReply ? &channel->Replies : NULL",
          "xrtSshClientBuild(client, buildClientMessage, builder", "xrtSshClientSend(client, payload",
          "code == XSSH_OK && client->Stream.Session.Session.WriteBound",
          "client->Stream.Session.Session.WritePayload = (xbytesview){0}")
    check("xl6SshClientChannelOpen", "!clientWritable(event)", "xrtSshClientChannelOpen(",
          "if (code == XSSH_OK) *local = channel->Core.Local")
    check("clientIncoming", "if (event->client->building)", "event->client->value.OpenCurrent",
          "event->kind != CLIENT_WAKE", "XSSH_SESSION_PACKET_CONNECTION", "XSSH_CONNECTION_PACKET_CHANNEL_OPEN")
    for action in ("Accept", "Reject"):
        check("xl6SshClientChannel" + action, "clientIncoming(event)", "xrtSshClientChannel" + action)
    for action in ("ChannelFlush", "ChannelEof", "ChannelClose", "ChannelAdjust", "Write", "Read", "Reserve"):
        check("xl6SshClient" + action, "!clientWritable(event)", "clientChannelAt(event, local)")
    check("xl6SshClientRead", "*read = 0", "xrtSshChannelIoRead(&channel->Io, stream, output, capacity, read)")
    check("xl6SshClientWrite", "xrtSshChannelIoWrite(&channel->Io, stream, payload.Data, payload.Size)")
    for method in ("String", "Bytes", "U32", "Byte"):
        check("xl6SshClientWriter" + method, "target->code == XSSH_OK", "target->code = xrtSshWrite" + method)
    check("xl6SshClientWriterOpen", "channel ? xrtSshChannelOpenWrite", "channel->Local",
          "channel->Window.ReceiveWindow, channel->Window.ReceiveMaxPacket", "XSSH_ERROR_STATE")
    check("xl6SshClientSessionOpen", "*local = 0", "!clientWritable(event)", "xrtSshClientSessionOpen(",
          "if (code == XSSH_OK) *local = channel->Core.Local")
    for suffix in ("Request", "Env", "Shell", "Exec", "Subsystem", "Signal", "Break", "Pty", "Resize"):
        check("xl6SshClientSession" + suffix, "!clientWritable(event)", "clientChannelAt(event, local)",
              "if (!channel) return XSSH_ERROR_ARGUMENT", "xrtSshClientSession" + suffix + "(&event->client->value, channel")
    check("xl6SshClientDirectTcpipOpen", "*local = 0", "!clientWritable(event)",
          "port > UINT16_MAX || originPort > UINT16_MAX", "xrtSshClientDirectTcpipOpen(", "if (code == XSSH_OK)")
    check("xl6SshClientForwardedTcpipAccept", "*result = (XL6SshTcpipOpen){0}", "clientIncoming(event)",
          "event->packet ? event->packet", "xrtSshSessionStreamPacket", "if (!packet) return XSSH_ERROR_STATE",
          "xrtSshClientForwardedTcpipAccept(client, incoming, &fields, &channel)",
          "const void* base = packet->Session.Payload.Data",
          "xl6SshMessageRange(base, fields.Host.Data, fields.Host.Size)", "result->Port = fields.Port",
          "xl6SshMessageRange(base, fields.Originator.Data, fields.Originator.Size)",
          "result->OriginatorPort = fields.OriginatorPort")
    for suffix in ("TcpipForward", "TcpipForwardCancel"):
        check("xl6SshClient" + suffix, "!clientWritable(event)", "port > UINT16_MAX",
              "xrtSshClient" + suffix + "(&event->client->value, address, port, token)")
    check("requestFutureClose", "xrtFutureState(future) == XFUTURE_PENDING", "xrtFutureCancel(future)")
    check("xl6SshClientFutureDrop", "requestFutureClose(future)", "xrtFutureDestroy(future)")
    check("traceClientFuture", "xrtFutureOwnership(raw)")
    check("xl6SshClientTraceWaits", "block->slots[i].future", "visit(xrtFutureOwnership(block->slots[i].future), context)")
    check("xl6SshClientDropWaits", "xl6SshClientFutureDrop(block->slots[i].future)", "block != &self->waits", "xrtFree(block)")
    check("publishWait", "xrtOwnershipMutationBegin(&scope)", "lockWaits(self)", "findWait(self, 0)",
          "unlockWaits(self)", "xrtCalloc(1, sizeof(*extra))", "lockWaits(self)", "findWait(self, 0)",
          "xrtAtomic64FetchAdd(&nextWaitId, 1, XMEMORY_RELAXED)", "slot->future = future", "slot->id = id",
          "unlockWaits(self)", "xrtOwnershipScopeEnd(&scope)", "if (!id)", "xl6SshClientFutureDrop(future)")
    check("claimWait", "if (!id) return NULL", "xrtOwnershipMutationBegin(&scope)", "lockWaits(self)",
          "findWait(self, id)", "result = slot->future", "*slot = (XL6SshWaitSlot){0}",
          "unlockWaits(self)", "xrtOwnershipScopeEnd(&scope)")
    check("xl6SshClientTakeFuture", "xrtNetEngineCurrent(self->link.engine)", "claimWait(self, id)", "if (*output) return 0")
    check("xl6SshClientDiscardWait", "claimWait(event->client, id)", "xl6SshClientFutureDrop(future)")
    check("clientCanWait", "!event->client->building", "xrtSshClientIsCurrent(&event->client->value)")
    for suffix in ("WaitAsync", "ChannelWaitAsync", "ChannelReadAsync", "ChannelReplyAsync", "GlobalReplyAsync"):
        check("xl6SshClient" + suffix, "if (!clientCanWait(event))", "publishWait(event->client, xrtSshClient" + suffix)
    if ".RequestClose = requestFutureClose" not in impl or ".TraceRaw = traceClientFuture" not in impl:
        raise ValueError("review XSSH client Future ownership and cancellation")
    stream = (package / "native/stream.c").read_text(encoding="utf8")
    if ("xl6SshClientDropWaits((XL6SshClient*)self)" not in stream or
            "!xl6SshClientTraceWaits((const XL6SshClient*)self, visit, context)" not in stream):
        raise ValueError("review unclaimed client waits")
    return mapping, tags


DECLARATIONS = r'''export const c_uint CLIENT_OPEN = 1
export const c_uint CLIENT_READY = 2
export const c_uint CLIENT_HOST_KEY = 3
export const c_uint CLIENT_AUTHENTICATE = 4
export const c_uint CLIENT_PACKET = 5
export const c_uint CLIENT_DATA = 6
export const c_uint CLIENT_REKEY = 7
export const c_uint CLIENT_ERROR = 8
export const c_uint CLIENT_END = 9
export const c_uint CLIENT_HIGH_WATER = 10
export const c_uint CLIENT_LOW_WATER = 11
export const c_uint CLIENT_DRAIN = 12
export const c_uint CLIENT_CLOSE = 13
export const c_uint CLIENT_CHANNEL = 14
export const c_uint CLIENT_GLOBAL = 15
export const c_uint CLIENT_WAKE = 16

export extern "xnetstreamconfig" struct StreamConfig @header("xlang_xssh_client.h")
    c_size ReadSize
    c_size ReadLimit
    c_size WriteHighWater
    c_size WriteLowWater
    c_size WriteLimit
    int64 ConnectTimeout
    c_uint ReadMode
    bool NoDelay
    bool KeepAlive
    c_int SendBuffer
    c_int ReceiveBuffer
end

export extern "xnetdialconfig" struct DialConfig @header("xlang_xssh_client.h")
    StreamConfig Stream
    c_uint Family
    uint64 Affinity
    int64 Timeout
    int64 FallbackDelay
    c_uint MaxAttempts
end

export extern "XL6SshClientConfig" struct ClientConfig @header("xlang_xssh_client.h")
    ClientCoreConfig Core
    ChannelsConfig Channels
    int64 ReadyTimeout
    c_size ControlInitial
    c_size ControlLimit
    c_size GlobalReplyLimit
end

export extern "XL6SshClientNotice" struct ClientNotice @header("xlang_xssh_client.h")
    uint64 ReplyToken
    c_uint Local
    c_uint Reason
    bool HasChannel
    bool HasReplyToken
    bool Incoming
end

export extern "XL6SshClientWriter*" class ClientWriter @header("xlang_xssh_client.h") @lifetime("callback")
    native point handle
    static extern "xl6SshClientMeasure" @no_raise @c_sync_callback(0,-1,0,"last","xlang_xssh_client.h") @c_outputs(-1,3) func measure(func(ClientWriter) as bool write, c_size limit=4096) as (c_int, c_size)
    static extern "xl6SshClientMeasureOpen" @no_raise @c_ref(0) @c_sync_callback(1,-1,0,"last","xlang_xssh_client.h") @c_outputs(-1,4) func measureOpen(ChannelCore channel, func(ClientWriter) as bool write, c_size limit=4096) as (c_int, c_size)
    extern "xl6SshClientWriterSpace" @no_raise get remaining() as c_size
    extern "xl6SshClientWriterByte" @no_raise func putByte(c_uchar value) as bool
    extern "xl6SshClientWriterU32" @no_raise func putU32(c_uint value) as bool
    extern "xl6SshClientWriterString" @no_raise @c_bytes_view(0) func putString(bytes value) as bool
    extern "xl6SshClientWriterBytes" @no_raise @c_bytes_view(0) func putBytes(bytes value) as bool
    extern "xl6SshClientWriterOpen" @no_raise @c_text_view(0) @c_bytes_view(1) func open(string kind, bytes fields) as bool
end

export typedef ClientBuild = func(ClientWriter) as bool

export const c_uint XSSH_CLIENT_WAIT_READY = 0
export const c_uint XSSH_CLIENT_WAIT_DRAIN = 1
export const c_uint XSSH_CLIENT_WAIT_CLOSE = 2
export const c_uint XSSH_CLIENT_CHANNEL_WAIT_OPEN = 0
export const c_uint XSSH_CLIENT_CHANNEL_WAIT_WRITE = 1
export const c_uint XSSH_CLIENT_CHANNEL_WAIT_EOF = 2
export const c_uint XSSH_CLIENT_CHANNEL_WAIT_CLOSE = 3
export const c_int XFUTURE_PENDING = 0
export const c_int XFUTURE_RESOLVED = 1
export const c_int XFUTURE_FAILED = 2
export const c_int XFUTURE_CANCELLED = 3
export const c_int XFUTURE_CLOSED = 4

extern "xl6SshClientFutureDrop" @header("xlang_xssh_client.h") @no_raise @nonblocking @c_result("local_drop") func _dropSshClientFuture(ClientFuture value)

export extern "xfuture*" class ClientFuture @header("xlang_xssh_client.h") @lifetime("owned") @policy("xl6SshClientFuturePolicy")
    native point handle
    extern "xl6SshClientFutureState" @no_raise get state() as c_int
    extern "xl6SshClientFutureWait" @no_raise func waitFor(int64 timeoutMs) as c_int
    extern "xl6SshClientFutureCancel" @no_raise func cancel() as bool
    extern "xl6SshClientFutureError" @no_raise @c_result("bool_status") func raiseCause()
    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()
end

export extern "XL6SshClientEvent*" class ClientEvent @header("xlang_xssh_client.h") @lifetime("callback")
    native point handle
    extern "xl6SshClientKind" @no_raise get kind() as c_uint
    extern "xl6SshClientValue" @no_raise get value() as c_int
    extern "xl6SshClientQueued" @no_raise get queued() as c_size
    extern "xl6SshClientState" @no_raise get state() as c_uint
    extern "xl6SshClientIsCurrent" @no_raise get current() as bool
    extern "xl6SshClientStream" @no_raise get streamState() as c_uint
    extern "xl6SshClientSession" @no_raise get phase() as c_uint
    extern "xl6SshClientReader" @no_raise get readerState() as c_uint
    extern "xl6SshClientChannels" @no_raise get channels() as c_size
    extern "xl6SshClientGlobalReplies" @no_raise get globalReplies() as c_size
    extern "xl6SshClientGlobalReplyReserve" @no_raise func reserveGlobal(c_size capacity) as c_int
    extern "xl6SshClientHostKey" @no_raise @c_span(0,"void*","size_t") @c_outputs(-1,3) func hostKey(Buffer output) as (c_int, c_size)
    extern "xl6SshClientHostKeyAccept" @no_raise func acceptHostKey() as c_int
    extern "xl6SshClientHostKeyReject" @no_raise func rejectHostKey() as c_int
    extern "xl6SshClientMethods" @no_raise @c_span(0,"void*","size_t") @c_outputs(-1,3,4) func methods(Buffer output) as (c_int, c_size, bool)
    extern "xl6SshClientPassword" @no_raise @c_span(0,"const void*","size_t") func password(Buffer password) as c_int
    extern "xl6SshClientIdentity" @no_raise @c_span(0,"const void*","size_t") @c_ref(1) func ed25519(Buffer input, Ed25519IdentityView key) as c_int
    extern "xl6SshClientPacket" @no_raise @c_span(0,"void*","size_t") @c_outputs(-1,3,4) func packet(Buffer output) as (c_int, c_uint, c_size)
    extern "xl6SshClientDecide" @no_raise func decide(c_uint decision) as bool
    extern "xl6SshClientPacketAccept" @no_raise func acceptPacket() as c_int
    extern "xl6SshClientPacketReject" @no_raise func rejectPacket() as c_int
    extern "xl6SshClientPacketRetry" @no_raise func retryPacket() as c_int
    extern "xl6SshClientNotice" @no_raise @c_output(1) func notice() as ClientNotice
    extern "xl6SshClientOwnsChannel" @no_raise func ownsChannel(c_uint local) as bool
    extern "xl6SshClientLookup" @no_raise @c_outputs(2,3) func lookup(c_uint local) as (bool, ChannelInfo)
    extern "xl6SshClientReserve" @no_raise func reserveReplies(c_uint local, c_size capacity) as c_int
    extern "xl6SshClientSend" @no_raise @c_bytes_view(0) func send(bytes payload, int64 local=-1, bool channelReply=false, uint64 token=0) as c_int
    extern "xl6SshClientBuild" @no_raise @c_sync_callback(0,-1,0,"last","xlang_xssh_client.h") func build(ClientBuild write, int64 local=-1, bool channelReply=false, uint64 token=0) as c_int
    extern "xl6SshClientChannelOpen" @no_raise @c_sync_callback(0,-1,0,"last","xlang_xssh_client.h") @c_outputs(-1,3) func openChannel(ClientBuild write) as (c_int, c_uint)
    extern "xl6SshClientChannelAccept" @no_raise @c_outputs(-1,1) func acceptChannel() as (c_int, c_uint)
    extern "xl6SshClientChannelReject" @no_raise func rejectChannel(c_uint reason) as c_int
    extern "xl6SshClientReadable" @no_raise func readable(c_uint local, c_uint stream=0) as c_size
    extern "xl6SshClientRead" @no_raise @c_span(1,"void*","size_t") @c_outputs(-1,5) func read(c_uint local, Buffer output, c_uint stream=0) as (c_int, c_size)
    extern "xl6SshClientWrite" @no_raise @c_bytes_view(1) func write(c_uint local, bytes input, c_uint stream=0) as c_int
    extern "xl6SshClientPending" @no_raise func pending(c_uint local, c_uint stream=0) as c_size
    extern "xl6SshClientChannelFlush" @no_raise func flush(c_uint local, c_uint stream=0) as c_int
    extern "xl6SshClientChannelAdjust" @no_raise func adjust(c_uint local) as c_int
    extern "xl6SshClientChannelEof" @no_raise func eof(c_uint local) as c_int
    extern "xl6SshClientChannelClose" @no_raise func closeChannel(c_uint local) as c_int
    extern "xl6SshClientSessionOpen" @no_raise @c_outputs(-1,1) func openSession() as (c_int, c_uint)
    extern "xl6SshClientSessionRequest" @no_raise @c_text_view(1) @c_bytes_view(2) func request(c_uint local, string name, bytes fields, bool wantReply=false, uint64 token=0) as c_int
    extern "xl6SshClientSessionEnv" @no_raise @c_bytes_view(1) @c_bytes_view(2) func environment(c_uint local, bytes name, bytes value, bool wantReply=false, uint64 token=0) as c_int
    extern "xl6SshClientSessionShell" @no_raise func shell(c_uint local, bool wantReply=false, uint64 token=0) as c_int
    extern "xl6SshClientSessionExec" @no_raise @c_bytes_view(1) func execute(c_uint local, bytes command, bool wantReply=false, uint64 token=0) as c_int
    extern "xl6SshClientSessionSubsystem" @no_raise @c_bytes_view(1) func subsystem(c_uint local, bytes subsystem, bool wantReply=false, uint64 token=0) as c_int
    extern "xl6SshClientSessionSignal" @no_raise @c_text_view(1) func signal(c_uint local, string name) as c_int
    extern "xl6SshClientSessionBreak" @no_raise func sendBreak(c_uint local, c_uint lengthMs, bool wantReply=false, uint64 token=0) as c_int
    extern "xl6SshClientSessionPty" @no_raise @c_bytes_view(1) @c_bytes_view(6) func terminal(c_uint local, bytes terminal, c_uint columns, c_uint rows, c_uint width, c_uint height, bytes modes, bool wantReply=false, uint64 token=0) as c_int
    extern "xl6SshClientSessionResize" @no_raise func resize(c_uint local, c_uint columns, c_uint rows, c_uint width, c_uint height) as c_int
    extern "xl6SshClientDirectTcpipOpen" @no_raise @c_bytes_view(0) @c_bytes_view(2) @c_outputs(-1,5) func openDirect(bytes host, c_uint port, bytes originator, c_uint originPort) as (c_int, c_uint)
    extern "xl6SshClientForwardedTcpipAccept" @no_raise @c_outputs(-1,1,2) func acceptForwarded() as (c_int, c_uint, TcpipOpen)
    extern "xl6SshClientTcpipForward" @no_raise @c_bytes_view(0) func requestForward(bytes address, c_uint port, uint64 token) as c_int
    extern "xl6SshClientTcpipForwardCancel" @no_raise @c_bytes_view(0) func cancelForward(bytes address, c_uint port, uint64 token) as c_int
    extern "xl6SshClientWaitAsync" @no_raise func waitAsync(c_uint condition) as uint64
    extern "xl6SshClientChannelWaitAsync" @no_raise func channelWaitAsync(c_uint local, c_uint condition) as uint64
    extern "xl6SshClientChannelReadAsync" @no_raise func channelReadAsync(c_uint local, c_uint stream=0) as uint64
    extern "xl6SshClientChannelReplyAsync" @no_raise func channelReplyAsync(c_uint local, uint64 token) as uint64
    extern "xl6SshClientGlobalReplyAsync" @no_raise func globalReplyAsync(uint64 token) as uint64
    extern "xl6SshClientDiscardWait" @no_raise func discardWait(uint64 ticket) as bool
    extern "xl6SshClientAbort" @no_raise func abort() as bool
end

export typedef ClientHandler = func(ClientEvent)

extern "xl6SshClientDrop" @header("xlang_xssh_client.h") @no_raise @nonblocking @c_result("local_drop") func _dropClient(Client value)

export extern "XL6SshClient*" class Client @header("xlang_xssh_client.h") @lifetime("owned") @policy("xl6SshStreamPolicy")
    native point handle
    static extern "xl6SshClientConfigInit" @no_raise @c_outputs(0,1) func configInit() as (bool, ClientConfig)
    static extern "xl6SshClientDialConfigInit" @no_raise @c_output(0) func dialConfigInit() as DialConfig
    static extern "xl6SshClientDialConfigValid" @no_raise @c_ref(0) func dialConfigValid(DialConfig options) as bool
    static extern "xl6SshClientDial" @no_raise @c_ref(2) @c_ref(3) @c_text_view(4) @c_text_view(5) @c_owned_callback(7,-1,"XL6SshStreamOwner",0) @c_text_view(8) @c_result("owned_view") @factory(11,0,_dropClient) func dial(NetEngine engine, NetResolver resolver, ClientConfig config, DialConfig options, string user, string host, c_ushort port, ClientHandler handler, string version="SSH-2.0-xssh") as Client
    static extern "xl6SshClientDialCancel" @no_raise @c_ref(2) @c_ref(3) @c_text_view(4) @c_text_view(5) @c_owned_callback(7,-1,"XL6SshStreamOwner",0) @c_text_view(9) @c_result("owned_view") @factory(12,0,_dropClient) func dial(NetEngine engine, NetResolver resolver, ClientConfig config, DialConfig options, string user, string host, c_ushort port, ClientHandler handler, CancellationToken cancel, string version="SSH-2.0-xssh") as Client
    static extern "xl6SshClientConnect" @no_raise @c_ref(1) @c_text_view(2) @c_text_view(3) @c_owned_callback(5,-1,"XL6SshStreamOwner",0) @c_text_view(7) @c_result("owned_view") @factory(10,0,_dropClient) func connect(NetEngine engine, ClientConfig config, string user, string address, c_ushort port, ClientHandler handler, uint64 affinity=0, string version="SSH-2.0-xssh") as Client
    static extern "xl6SshClientListenOnce" @no_raise @c_ref(1) @c_text_view(2) @c_text_view(3) @c_owned_callback(5,-1,"XL6SshStreamOwner",0) @c_text_view(7) @c_result("owned_view") @factory(10,0,_dropClient) func listenOnce(NetEngine engine, ClientConfig config, string user, string address, c_ushort port, ClientHandler handler, uint64 affinity=0, string version="SSH-2.0-xssh") as Client
    extern "xl6SshClientPort" @no_raise get localPort() as c_ushort
    extern "xl6SshClientTakeFuture" @no_raise @c_result("owned_view") @factory(2,0,_dropSshClientFuture) func takeFuture(uint64 ticket) as ClientFuture
    extern "xl6SshClientWake" @no_raise func wake() as bool
    extern "xl6SshClientStop" @no_raise func stop() as bool
    extern "xl6SshClientWait" @no_raise func wait(int64 timeoutMs) as c_int
    extern "xl6SshClientFinished" @no_raise get finished() as bool
    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()
end'''