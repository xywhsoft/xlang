"""Check the event driver, Worker affinity, callback registration and scoped views."""

import re


EVENTS = ["Open", "Action", "Identification", "Packet", "Rekey", "Error", "End", "HighWater", "LowWater", "Drain", "Close"]
EVENT_FIELDS = ["xsshsessionstreamevents." + name for name in EVENTS]


def session_stream(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_SESSION_STREAM)" in rows[0]["guards"]}


def stream_api(table):
    records = session_stream(table["records"])
    if set(records) != {"xsshsessionstream", "xsshsessionstreamevents", "xsshsessionstreamdecision", "xsshsessionstreamstate"}:
        raise ValueError("review XSSH stream records")
    fields = [" ".join(v.split()) for v in records["xsshsessionstreamevents"][0]["fieldDeclarations"]]
    if [re.search(r"\(\*(\w+)\)", field)[1] for field in fields] != EVENTS:
        raise ValueError("review XSSH stream notification order")
    layout = ", ".join(records["xsshsessionstream"][0]["fieldDeclarations"])
    if layout != ("xsshsessiontcp Session, xsshsessionreader Reader, xsshsessiontcpconfig Config, "
                  "xsshsessionstreamevents Events, xsshsessiontcppacket Packet, xnetstream* Stream, xnetbuf* Input, "
                  "ptr UserData, xstrview Version, xsshsessionaction NotifiedAction, xsshsessionstreamstate State, "
                  "bool SessionReady, bool Driving, bool DriveAgain, bool Paused, bool WritePaused, bool ReadEnded, uint32 Guard"):
        raise ValueError("review XSSH stream layout")
    tags = {name: int(row["declaration"].split()[-1]) for name, (row,) in session_stream(table["enumerators"]).items()}
    if len(tags) != 11 or session_stream(table["macros"]):
        raise ValueError("review XSSH stream constants")
    source = [f"export const c_uint {name} = {value}" for name, value in tags.items()]
    source.extend(["", *DECLARATIONS.splitlines()])
    # connect installs the entire native event table and initializes the
    # driver in one call. Both API relationships point to that one factory.
    groups = {
        "Attach": "ListenOnce", "Init": "Connect ListenOnce", "Clear": "Close", "NetEvents": "Connect", "State": "State", "Tcp": "Tcp",
        "Session": "Session Action Identify Prepare KexBegin Kex KexConst AuthBegin AuthDefault",
        "Reader": "Reader HostKey", "Version": "Version", "Packet": "Packet", "Drive": "Drive",
        "Accept": "Accept", "Reject": "Reject", "Abort": "Abort",
    }
    mapping = {}
    for name, methods in groups.items():
        symbols = ["xl6SshStream" + part if part != "Close" else "xl6ForeignViewCloseV1" for part in methods.split()]
        lines = [next(line.strip() for line in source if f'extern "{op}"' in line) for op in symbols]
        owner = "SessionStream" if name in ("Init", "Clear", "NetEvents", "Attach") else "StreamEvent"
        mapping["xrtSshSessionStream" + name] = dict(owner=owner, direct=False, symbol=symbols[0], overloads=lines)
    if set(mapping) != set(session_stream(table["functions"])):
        raise ValueError("review XSSH stream function coverage")
    return "\n".join(source), mapping, tags


def stream_mapping(package, table):
    source, mapping, tags = stream_api(table)
    if source != (package / "src/stream.xl").read_text(encoding="utf8").rstrip("\n"):
        raise ValueError("review XSSH callback scope and stream signatures")
    header = (package / "include/xlang_xssh_stream.h").read_text(encoding="utf8")
    impl = (package / "native/stream.c").read_text(encoding="utf8")
    for name in re.findall(r'extern "(xl6SshStream\w+)"', source):
        if name + "(" not in header or name + "(" not in impl:
            raise ValueError(f"missing XSSH stream adapter {name}")
    for suffix in ("Open", "Read", "End", "HighWater", "LowWater", "Drain", "Close"):
        if "self->dispatch->" + suffix + "(" not in impl:
            raise ValueError(f"missing native stream handler {suffix}")
    for name in mapping:
        if name + "(" not in impl:
            raise ValueError(f"missing XSSH stream path to {name}")

    def check(fn, *fragments):
        group = re.search(r"\n(?:static )?\w+\*? " + fn + r"\(.*?\n\}", impl, re.S)
        method = " ".join(group[0].split()) if group else ""
        position = 0
        for fragment in fragments:
            index = method.find(fragment, position)
            if index == -1:
                raise ValueError(f"review stream lifetime or input handling in {fn}: {fragment}")
            position = index + len(fragment)

    check("traceStream", "{self, &streamOps}", "xrtNetStreamOwnership(self->peer)", "xrtNetEngineOwnership(self->engine)")
    check("streamTrace", "xrtNetStreamOwnership(accepted)", "visit(self->owner.reference, context)")
    check("acceptStream", "xrtAtomic32Load(&self->stopped, XMEMORY_SEQ_CST)",
          "xrtAtomic32CompareExchange(&self->claimed, &expected, 1, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE)",
          "xrtOwnershipRefRetain(&self->refs)", "xrtNetListenerClose(listener)",
          "self->affinity = xrtNetWorkerIndex(xrtNetStreamWorker(peer))",
          "xrtAtomic32Store(&self->claimed, 2, XMEMORY_RELEASE)", "self->client ? xl6SshClientAttach((XL6SshClient*)self, peer)",
          ": xrtSshSessionStreamAttach(self->session, peer)", "if (!attached ||",
          "xrtNetStreamSetEventsOwnedV1(peer, self, &streamPolicy)", "self->session->Stream == peer",
          "netClose(peer, XNET_RESULT_CANCELLED, NULL, self)",
          "netDropped(self)", "return false;", "xrtAtomicPtrStore(&self->accepted, peer, XMEMORY_SEQ_CST)",
          "xrtAtomic32Load(&self->stopped, XMEMORY_SEQ_CST)", "xrtNetStreamAbort(peer)")
    check("listenerDropped", "!xrtAtomic32Load(&self->claimed, XMEMORY_ACQUIRE)", "netDropped(self)", "else releaseStream(self)")
    check("startListener", "config.Address = call->target;", "config.AcceptConcurrency = 1;", "xrtNetEnginePin(engine)",
          "xrtNetListenOwnedV1(engine, &config, self, &listenerPolicy)", "xrtNetEngineUnpin(engine)")
    check("createStream", "listen && config->Role != XSSH_ROLE_SERVER", "xl6SshStreamAllocate(sizeof(XL6SshStreamRoot)")
    check("xl6SshStreamAllocate", "xrtAtomicPtrInit(&self->accepted, NULL)",
          "xrtAtomic32Init(&self->claimed, 0)", "xrtAtomic32Init(&self->stopped, 0)")
    check("xl6SshStreamListenOnce", "createStream(true, engine, config, address, port, handler, data, owner, affinity, output)")
    check("xl6SshStreamConnect", "createStream(false, engine, config, address, port, handler, data, owner, affinity, output)")
    check("xl6SshStreamStop", "xrtAtomic32Store(&self->stopped, 1, XMEMORY_SEQ_CST)",
          "xrtAtomicPtrLoad(&self->accepted, XMEMORY_SEQ_CST)", "if (peer) return xrtNetStreamAbort(peer);")
    check("xl6SshStreamDrop", "xl6SshStreamStop(self)", "xrtNetListenerDestroy(self->listener)")
    check("xl6SshStreamWake", "xrtAtomic32Load(&self->claimed, XMEMORY_ACQUIRE) != 2")
    check("releaseStream", "xrtNetStreamDestroy(accepted)")
    check("traceStream", "xrtNetListenerOwnership(self->listener)")
    check("xl6SshStreamPort", "xrtNetListenerLocal(self->listener, &address)", "xrtNetStreamLocal(self->peer, &address)")
    check("releaseStream", "xrtOwnershipRefRelease(&self->refs) != 0", "xrtSshSessionStreamClear(self->session)",
          "xrtEventUnit(&self->done)", "self->owner.Drop(self->owner.reference.Data)", "xrtFree(self)")
    check("streamNotify", "if (self->failed)", "XSSH_SESSION_STREAM_HOLD", "xl6ErrorScopeBegin(&scope)",
          "self->handler(&event, self->data)", "xl6ErrorScopeEnd(&scope)", "self->failed = true;",
          "xl6CallbackFailureRecordV1(result)", "return XSSH_SESSION_STREAM_ABORT;")
    check("netDropped", "xrtAtomic32Store(&self->finished, 1, XMEMORY_RELEASE)", "xrtEventSet(&self->done)", "releaseStream(self)")
    check("xl6SshStreamAdoptDial", "xrtOwnershipRefRetain(&self->refs)",
          "xrtNetStreamSetEventsOwnedV1(peer, self, &streamPolicy)", "releaseStream(self)", "return false;")
    check("startStream", "xrtNetEnginePin(engine)", "xrtNetStreamConnectOwnedV1(engine, &call->target, self->affinity, NULL, self, &streamPolicy)",
          "xrtNetEngineUnpin(engine)")
    check("createStream", "!port", "xrtNetAddrTryParse(&target, address, port)",
          "self->session = &root->driver", "self->bridge = &root->bridge",
          "self->dispatch = xrtSshSessionStreamNetEvents()", "self->dispatchData = self->session",
          "xrtSshSessionStreamInit(self->session, &setup, &sshEvents, self)",
          "xl6SshStreamSubmit(self, engine, target, listen)")
    check("xl6SshStreamAllocate", "xrtEventInit(&self->done, true, false)", "owner->Hold(owner->reference.Data)", "self->refs = 1;")
    check("netClose", "self->dispatch->Close(peer, result, error, self->dispatchData)",
          "if (self->client) xl6SshClientRelease((XL6SshClient*)self)")
    check("xl6SshStreamSubmit", "self->refs = 2;",
          "xl6ForeignNetClientVisitV1(handle, NULL, listen ? startListener : startStream, &call)", "if (!self->peer && !self->listener) releaseStream(self);",
          "xl6SshStreamDrop(self)")
    check("xl6SshStreamDrop", "xrtNetStreamAbort(self->peer)", "xrtNetStreamDestroy(self->peer)",
          "xrtNetEngineUnpin(self->engine)", "releaseStream(self)")
    check("xl6SshStreamWait", "xrtNetEngineCurrent(self->engine)", "return XWAIT_ERROR;", "xrtEventWaitFor(&self->done, timeout)")
    check("streamWakeTask", "xrtNetWorkerIsCurrent(worker)", "!xl6SshStreamFinished(self)", "< XSSH_SESSION_STREAM_CLOSING",
          "streamNotify(self, STREAM_WAKE")
    check("xl6SshStreamWake", "xrtOwnershipRefRetain(&self->refs)", "xrtNetEnginePostOwnedV1(self->engine, self->affinity, self, &wakePolicy)",
          "releaseStream(self)")
    check("streamWritable", "!event->visiting", "event->kind == STREAM_ACTION", "event->kind == STREAM_WAKE",
          "xl6SshStreamState(event) == XSSH_SESSION_STREAM_OPEN")
    check("xl6SshStreamVersion", "version.Size > capacity", "memcpy(output, version.Data, version.Size)")
    check("xl6SshStreamPacket", "if (!packet) return XSSH_ERROR_STATE;", "*size > capacity", "memcpy(output, packet->Session.Payload.Data, *size)")
    check("xl6SshStreamPrepare", "!streamWritable(event)", "xl6SshMessagePayload(data, length, range, &payload)",
          "xrtSshSessionTcpWritePrepare(session, payload", "session->Session.WritePayload = (xbytesview){0};")
    check("xl6SshStreamKexBegin", "host.Size > sizeof(bridge->host[next])", "memcpy(bridge->host[next], host.Data, host.Size)",
          "xrtSshSessionTcpKexBegin(session, host)", "if (code == XSSH_OK) bridge->slot = next;")
    for name in ("Kex", "KexConst"):
        check("xl6SshStream" + name, "event->visiting = true;", "xl6SshSessionCore" + name + "(bridge,", "event->visiting = false;")
    check("xl6SshStreamHostKey", "xrtSshSessionReaderHostKey(reader)", "host.Size > capacity", "memcpy(output, host.Data, host.Size)")
    check("xl6SshStreamDecide", "event->kind != STREAM_VERSION", "event->kind != STREAM_PACKET", "decision > XSSH_SESSION_STREAM_ABORT")
    for name in ("Drive", "Accept", "Reject"):
        check("xl6SshStream" + name, "event->visiting || event->kind != STREAM_WAKE", f"xrtSshSessionStream{name}(event->stream->session)")
    check("xl6SshStreamAbort", "event->visiting", "event->kind == STREAM_PACKET", "event->kind == STREAM_VERSION", "event->kind == STREAM_CLOSE")
    return mapping, tags


DECLARATIONS = '''export const c_uint STREAM_OPEN = 1
export const c_uint STREAM_ACTION = 2
export const c_uint STREAM_VERSION = 3
export const c_uint STREAM_PACKET = 4
export const c_uint STREAM_REKEY = 5
export const c_uint STREAM_ERROR = 6
export const c_uint STREAM_END = 7
export const c_uint STREAM_HIGH_WATER = 8
export const c_uint STREAM_LOW_WATER = 9
export const c_uint STREAM_DRAIN = 10
export const c_uint STREAM_CLOSE = 11
export const c_uint STREAM_WAKE = 12

export extern "XL6SshStreamEvent*" class StreamEvent @header("xlang_xssh_stream.h") @lifetime("callback")
    native point handle
    extern "xl6SshStreamKind" @no_raise get kind() as c_uint
    extern "xl6SshStreamValue" @no_raise get value() as c_int
    extern "xl6SshStreamQueued" @no_raise get queued() as c_size
    extern "xl6SshStreamState" @no_raise get state() as c_uint
    extern "xl6SshStreamTcp" @no_raise get attached() as bool
    extern "xl6SshStreamSession" @no_raise get phase() as c_uint
    extern "xl6SshStreamAction" @no_raise get action() as c_uint
    extern "xl6SshStreamReader" @no_raise get readerState() as c_uint
    extern "xl6SshStreamVersion" @no_raise @c_span(0,"void*","size_t") @c_outputs(-1,3) func version(Buffer output) as (c_int, c_size)
    extern "xl6SshStreamPacket" @no_raise @c_span(0,"void*","size_t") @c_outputs(-1,3,4) func packet(Buffer output) as (c_int, c_uint, c_size)
    extern "xl6SshStreamIdentify" @no_raise @c_text_view(0) func identify(string version) as c_int
    extern "xl6SshStreamPrepare" @no_raise @c_span(0,"const void*","size_t") @c_ref(1) func prepare(Buffer data, WireRange range) as c_int
    extern "xl6SshStreamKexBegin" @no_raise @c_bytes_view(0) func kexBegin(bytes serverHostKey) as c_int
    extern "xl6SshStreamKex" @no_raise @c_sync_callback(0,-1,0,"last","xlang_xssh_session_core.h") func withKex(func(KexSessionRef) as bool visit) as bool
    extern "xl6SshStreamKexConst" @no_raise @c_sync_callback(0,-1,0,"last","xlang_xssh_session_core.h") func inspectKex(func(KexSessionView) as bool inspect) as bool
    extern "xl6SshStreamHostKey" @no_raise @c_span(0,"void*","size_t") @c_outputs(-1,3) func readerHostKey(Buffer output) as (c_int, c_size)
    extern "xl6SshStreamAuthBegin" @no_raise @c_ref(0) func authBegin(AuthGuardPolicy policy) as c_int
    extern "xl6SshStreamAuthDefault" @no_raise func authBegin() as c_int
    extern "xl6SshStreamDecide" @no_raise func decide(c_uint decision) as bool
    extern "xl6SshStreamDrive" @no_raise func drive() as c_int
    extern "xl6SshStreamAccept" @no_raise func accept() as c_int
    extern "xl6SshStreamReject" @no_raise func reject() as c_int
    extern "xl6SshStreamAbort" @no_raise func abort() as bool
end

export typedef StreamHandler = func(StreamEvent)

extern "xl6SshStreamDrop" @header("xlang_xssh_stream.h") @no_raise @nonblocking @c_result("local_drop") func _dropSessionStream(SessionStream value)

export extern "XL6SshStream*" class SessionStream @header("xlang_xssh_stream.h") @lifetime("owned") @policy("xl6SshStreamPolicy")
    native point handle
    static extern "xl6SshStreamConnect" @no_raise @c_ref(1) @c_text_view(2) @c_owned_callback(4,-1,"XL6SshStreamOwner",0) @c_result("owned_view") @factory(8,0,_dropSessionStream) func connect(NetEngine engine, TransportTcpConfig config, string address, c_ushort port, StreamHandler handler, uint64 affinity=0) as SessionStream
    static extern "xl6SshStreamListenOnce" @no_raise @c_ref(1) @c_text_view(2) @c_owned_callback(4,-1,"XL6SshStreamOwner",0) @c_result("owned_view") @factory(8,0,_dropSessionStream) func listenOnce(NetEngine engine, TransportTcpConfig config, string address, c_ushort port, StreamHandler handler, uint64 affinity=0) as SessionStream
    extern "xl6SshStreamPort" @no_raise get localPort() as c_ushort
    extern "xl6SshStreamWake" @no_raise func wake() as bool
    extern "xl6SshStreamStop" @no_raise func stop() as bool
    extern "xl6SshStreamWait" @no_raise func wait(int64 timeoutMs) as c_int
    extern "xl6SshStreamFinished" @no_raise get finished() as bool
    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()
end'''
