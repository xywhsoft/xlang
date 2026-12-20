"""Check the managed XSSH client, notification order and input lifetimes."""

import re


EVENTS = ["Open", "Ready", "HostKey", "Authenticate", "Packet", "Data", "Rekey", "Error", "End",
          "HighWater", "LowWater", "Drain", "Close", "Channel", "Global"]
CLIENT_FIELDS = ["xsshclientevents." + name for name in EVENTS]
PENDING = {"Attach", "OwnsChannel", "ChannelAccept", "ChannelReject", "Send", "Build", "ChannelOpen",
           "ChannelFlush", "ChannelAdjust", "ChannelEof", "ChannelClose"}


def client(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_CLIENT)" in rows[0]["guards"]}


def client_api(table):
    records = client(table["records"])
    if set(records) != {"xsshclient", "xsshclientconfig", "xsshclientevents", "xsshclientstate",
                        "xsshclientchanneldecision", "xsshclientchannelevent", "xsshclientglobalevent",
                        "xsshclientchannelnotice", "xsshclientglobalnotice"}:
        raise ValueError("review XSSH client records")
    fields = records["xsshclientevents"][0]["fieldDeclarations"]
    if [re.search(r"\(\*(\w+)\)", field)[1] for field in fields] != EVENTS:
        raise ValueError("review XSSH client notification order")
    layout = ", ".join(records["xsshclientconfig"][0]["fieldDeclarations"])
    if layout != ("xsshclientcoreconfig Core, xsshchannelsconfig Channels, int64 ReadyTimeout, "
                  "size_t ControlInitial, size_t ControlLimit, size_t GlobalReplyLimit"):
        raise ValueError("review XSSH client config layout")
    tags = {name: int(row["declaration"].split()[-1]) for name, (row,) in client(table["enumerators"]).items()}
    for name, (row,) in client(table["macros"]).items():
        value = row["declaration"].split()[-1]
        tags[name] = int(value.removeprefix("INT64_C(").removesuffix(")").removesuffix("u"))
    if len(tags) != 22:
        raise ValueError("review XSSH client constants")
    source = []
    for name, value in tags.items():
        kind = "int64" if name == "XSSH_CLIENT_READY_TIMEOUT_DEFAULT" else "c_uint"
        source.append(f"export const {kind} {name} = {value}")
    source.extend(["", *DECLARATIONS.splitlines()])
    groups = {
        "ConfigInit": "ConfigInit", "Init": "Connect", "Clear": "Close", "NetEvents": "Connect", "NetData": "Connect",
        "State": "State", "IsCurrent": "IsCurrent", "Stream": "Stream", "Session": "Session", "Reader": "Reader",
        "Channels": "Channels", "GlobalReplies": "GlobalReplies", "GlobalReplyReserve": "GlobalReplyReserve",
        "Continue": "Password Identity", "HostKeyAccept": "HostKeyAccept", "HostKeyReject": "HostKeyReject",
        "PacketAccept": "PacketAccept", "PacketReject": "PacketReject", "PacketRetry": "PacketRetry", "Abort": "Abort",
    }
    mapping = {}
    for name, methods in groups.items():
        symbols = ["xl6SshClient" + part if part != "Close" else "xl6ForeignViewCloseV1" for part in methods.split()]
        lines = [next(line.strip() for line in source if f'extern "{op}"' in line) for op in symbols]
        owner = "Client" if name in ("ConfigInit", "Init", "Clear", "NetEvents", "NetData") else "ClientEvent"
        mapping["xrtSshClient" + name] = dict(owner=owner, direct=False, symbol=symbols[0], overloads=lines)
    if set(mapping) | {"xrtSshClient" + name for name in PENDING} != set(client(table["functions"])) or PENDING & groups.keys():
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
        group = re.search(r"\n(?:static )?\w+\*? " + fn + r"\(.*?\n\}", impl, re.S)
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
    check("xl6SshClientConnect", "!port", "version.Size > XSSH_IDENTIFICATION_MAX",
          "user.Size > SIZE_MAX - sizeof(XL6SshClient) - version.Size", "config->ReadyTimeout < 0",
          "xrtNetAddrTryParse(&target, address, port)", "xl6SshStreamAllocate(sizeof(XL6SshClient) + user.Size + version.Size",
          "memcpy(storage, user.Data, user.Size)", "memcpy(storage + user.Size, version.Data, version.Size)",
          "options.Core.HostKey = deferHost", "options.GlobalReplyLimit = config->GlobalReplyLimit",
          "xrtSshClientInit(&self->value, &options, &clientEvents, self)", "xl6SshStreamDrop(link)",
          "link->client = true", "link->session = xrtSshClientStream(&self->value)",
          "link->dispatch = xrtSshClientNetEvents()", "link->dispatchData = xrtSshClientNetData(&self->value)",
          "xl6SshStreamSubmit(link, engine, target, false)")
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

export extern "XL6SshClientConfig" struct ClientConfig @header("xlang_xssh_client.h")
    ClientCoreConfig Core
    ChannelsConfig Channels
    int64 ReadyTimeout
    c_size ControlInitial
    c_size ControlLimit
    c_size GlobalReplyLimit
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
    extern "xl6SshClientAbort" @no_raise func abort() as bool
end

export typedef ClientHandler = func(ClientEvent)

extern "xl6SshClientDrop" @header("xlang_xssh_client.h") @no_raise @nonblocking @c_result("local_drop") func _dropClient(Client value)

export extern "XL6SshClient*" class Client @header("xlang_xssh_client.h") @lifetime("owned") @policy("xl6SshStreamPolicy")
    native point handle
    static extern "xl6SshClientConfigInit" @no_raise @c_outputs(0,1) func configInit() as (bool, ClientConfig)
    static extern "xl6SshClientConnect" @no_raise @c_ref(1) @c_text_view(2) @c_text_view(3) @c_owned_callback(5,-1,"XL6SshStreamOwner",0) @c_text_view(7) @c_result("owned_view") @factory(10,0,_dropClient) func connect(NetEngine engine, ClientConfig config, string user, string address, c_ushort port, ClientHandler handler, uint64 affinity=0, string version="SSH-2.0-xssh") as Client
    extern "xl6SshClientWake" @no_raise func wake() as bool
    extern "xl6SshClientStop" @no_raise func stop() as bool
    extern "xl6SshClientWait" @no_raise func wait(int64 timeoutMs) as c_int
    extern "xl6SshClientFinished" @no_raise get finished() as bool
    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()
end'''