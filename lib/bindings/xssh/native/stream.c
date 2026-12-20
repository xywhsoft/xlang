#include "xlang_xssh_client.h"
#include <xl_foreign_net.h>
#include <__xl_runtime/xl6_callback_failure.h>
#include <__xl_runtime/xl_foreign_error.h>

enum {
    STREAM_OPEN = 1, STREAM_ACTION, STREAM_VERSION, STREAM_PACKET, STREAM_REKEY, STREAM_ERROR,
    STREAM_END, STREAM_HIGH_WATER, STREAM_LOW_WATER, STREAM_DRAIN, STREAM_CLOSE, STREAM_WAKE
};

static bool streamCount(const void* raw, size_t* count)
{
    const XL6SshStream* self = raw;
    *count = (size_t)self->refs;
    return true;
}

static bool streamTrace(const void* raw, xrtownershipvisitor visit, void* context)
{
    const XL6SshStream* self = raw;
    xnetstream* accepted = xrtAtomicPtrLoad(&self->accepted, XMEMORY_ACQUIRE);
    if (accepted && !visit(xrtNetStreamOwnership(accepted), context)) return false;
    if (self->client && !xl6SshClientTraceWaits((const XL6SshClient*)self, visit, context)) return false;
    return visit(self->owner.reference, context);
}

static const xrtownershipops streamOps = {streamCount, streamTrace};

static void releaseStream(XL6SshStream* self)
{
    if (xrtOwnershipRefRelease(&self->refs) != 0) return;
    xerror* saved = xrtTakeError();
    xnetstream* accepted = xrtAtomicPtrLoad(&self->accepted, XMEMORY_ACQUIRE);
    if (accepted) xrtNetStreamDestroy(accepted);
    if (self->client) {
        xl6SshClientRelease((XL6SshClient*)self);
        xl6SshClientDropWaits((XL6SshClient*)self);
    } else if (self->session) (void)xrtSshSessionStreamClear(self->session);
    (void)xrtEventUnit(&self->done);
    (void)self->owner.Drop(self->owner.reference.Data);
    xrtFree(self);
    xrtSetErrorTake(saved);
}

static xsshsessionstreamdecision streamNotify(XL6SshStream* self, uint32 kind, int value, size_t queued,
                                             xstrview version, const xsshsessiontcppacket* packet)
{
    if (self->failed) return XSSH_SESSION_STREAM_ABORT;
    XL6SshStreamEvent event = {self, kind, value, queued, version, packet, XSSH_SESSION_STREAM_HOLD, false};
    xl6_error_scope scope = {0};
    xl6_error_result result;
    if (xl6ErrorScopeBegin(&scope)) {
        self->handler(&event, self->data);
        result = xl6ErrorScopeEnd(&scope);
    } else {
        result = (xl6_error_result){false, xrtTakeError()};
    }
    if (!result.ok) {
        self->failed = true;
        if (kind != STREAM_VERSION && kind != STREAM_PACKET && kind != STREAM_CLOSE)
            (void)xrtSshSessionStreamAbort(self->session);
        xl6CallbackFailureRecordV1(result);
        return XSSH_SESSION_STREAM_ABORT;
    }
    return event.decision;
}

static void streamOpen(xsshsessionstream* session, void* data)
{
    (void)session;
    streamNotify(data, STREAM_OPEN, 0, 0, (xstrview){0}, NULL);
}

static void streamAction(xsshsessionstream* session, xsshsessionaction action, void* data)
{
    (void)session;
    streamNotify(data, STREAM_ACTION, (int)action, 0, (xstrview){0}, NULL);
}

static xsshsessionstreamdecision streamVersion(xsshsessionstream* session, xstrview version, void* data)
{
    (void)session;
    return streamNotify(data, STREAM_VERSION, 0, 0, version, NULL);
}

static xsshsessionstreamdecision streamPacket(xsshsessionstream* session, const xsshsessiontcppacket* packet, void* data)
{
    (void)session;
    return streamNotify(data, STREAM_PACKET, (int)packet->Session.Kind, 0, (xstrview){0}, packet);
}

static void streamRekey(xsshsessionstream* session, xsshrekeydecision decision, void* data)
{
    (void)session;
    streamNotify(data, STREAM_REKEY, (int)decision, 0, (xstrview){0}, NULL);
}

static void streamError(xsshsessionstream* session, xsshcode code, const xerror* error, void* data)
{
    (void)session;
    (void)error;
    streamNotify(data, STREAM_ERROR, (int)code, 0, (xstrview){0}, NULL);
}

static void streamEnd(xsshsessionstream* session, void* data)
{
    (void)session;
    streamNotify(data, STREAM_END, 0, 0, (xstrview){0}, NULL);
}

static void streamHigh(xsshsessionstream* session, size_t queued, void* data)
{
    (void)session;
    streamNotify(data, STREAM_HIGH_WATER, 0, queued, (xstrview){0}, NULL);
}

static void streamLow(xsshsessionstream* session, size_t queued, void* data)
{
    (void)session;
    streamNotify(data, STREAM_LOW_WATER, 0, queued, (xstrview){0}, NULL);
}

static void streamDrain(xsshsessionstream* session, void* data)
{
    (void)session;
    streamNotify(data, STREAM_DRAIN, 0, 0, (xstrview){0}, NULL);
}

static void streamClose(xsshsessionstream* session, xnetresult result, const xerror* error, void* data)
{
    (void)session;
    (void)error;
    streamNotify(data, STREAM_CLOSE, (int)result, 0, (xstrview){0}, NULL);
}

static const xsshsessionstreamevents sshEvents = {
    streamOpen, streamAction, streamVersion, streamPacket, streamRekey, streamError,
    streamEnd, streamHigh, streamLow, streamDrain, streamClose
};

/* Keep the ownership policy immutable for concurrent connections. Route
 * every network event to the upstream driver, with its expected argument. */
static void netOpen(xnetstream* peer, void* raw)
{
    XL6SshStream* self = raw;
    self->dispatch->Open(peer, self->dispatchData);
}

static void netRead(xnetstream* peer, xnetbuf* input, void* raw)
{
    XL6SshStream* self = raw;
    self->dispatch->Read(peer, input, self->dispatchData);
}

static void netEnd(xnetstream* peer, void* raw)
{
    XL6SshStream* self = raw;
    self->dispatch->End(peer, self->dispatchData);
}

static void netHigh(xnetstream* peer, size_t queued, void* raw)
{
    XL6SshStream* self = raw;
    self->dispatch->HighWater(peer, queued, self->dispatchData);
}

static void netLow(xnetstream* peer, size_t queued, void* raw)
{
    XL6SshStream* self = raw;
    self->dispatch->LowWater(peer, queued, self->dispatchData);
}

static void netDrain(xnetstream* peer, void* raw)
{
    XL6SshStream* self = raw;
    self->dispatch->Drain(peer, self->dispatchData);
}

static void netClose(xnetstream* peer, xnetresult result, const xerror* error, void* raw)
{
    XL6SshStream* self = raw;
    self->dispatch->Close(peer, result, error, self->dispatchData);
    if (self->client) xl6SshClientRelease((XL6SshClient*)self);
}

static void netDropped(const void* raw)
{
    XL6SshStream* self = (XL6SshStream*)raw;
    xrtAtomic32Store(&self->finished, 1, XMEMORY_RELEASE);
    (void)xrtEventSet(&self->done);
    releaseStream(self);
}

static const xnetstreameventsownershipv1 streamPolicy = {
    sizeof(xnetstreameventsownershipv1), {netOpen, netRead, netEnd, netHigh, netLow, netDrain, netClose},
    netDropped, &streamOps
};

bool xl6SshStreamAdoptDial(XL6SshStream* self, xnetstream* peer)
{
    if (xrtOwnershipRefRetain(&self->refs) <= 0) return false;
    if (xrtNetStreamSetEventsOwnedV1(peer, self, &streamPolicy)) return true;
    releaseStream(self);
    return false;
}

typedef struct XL6SshConnect {
    XL6SshStream* self;
    xnetaddr target;
} XL6SshConnect;

static bool startStream(xnetengine* engine, const struct xtlsclientconfig* tls, void* context)
{
    XL6SshConnect* call = context;
    XL6SshStream* self = call->self;
    (void)tls;
    if (!xrtNetEnginePin(engine)) return false;
    self->engine = engine;
    self->peer = xrtNetStreamConnectOwnedV1(engine, &call->target, self->affinity, NULL, self, &streamPolicy);
    if (!self->peer) {
        (void)xrtNetEngineUnpin(engine);
        self->engine = NULL;
        return false;
    }
    return true;
}

/* The listener claims one accepted stream. Attach runs Open synchronously,
 * before the network stack emits its Open. Do not publish the accepted
 * stream's ownership credit until its managed event policy is installed. */
static bool acceptStream(xnetlistener* listener, xnetstream* peer, void* raw)
{
    XL6SshStream* self = raw;
    uint32 expected = 0;
    if (xrtAtomic32Load(&self->stopped, XMEMORY_SEQ_CST) ||
        !xrtAtomic32CompareExchange(&self->claimed, &expected, 1, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE))
        return false;

    /* A pending listener credit keeps self alive through this call.
     * The separate event credit survives listener retirement. */
    if (xrtOwnershipRefRetain(&self->refs) <= 0) {
        xrtAtomic32Store(&self->claimed, 0, XMEMORY_RELEASE);
        return false;
    }
    (void)xrtNetListenerClose(listener);
    self->affinity = xrtNetWorkerIndex(xrtNetStreamWorker(peer));
    xrtAtomic32Store(&self->claimed, 2, XMEMORY_RELEASE);
    bool attached = self->client ? xl6SshClientAttach((XL6SshClient*)self, peer)
                                 : xrtSshSessionStreamAttach(self->session, peer);
    if (!attached || !xrtNetStreamSetEventsOwnedV1(peer, self, &streamPolicy)) {
        /* Rejected accepts have their callbacks discarded by XRT. Finish
         * any synchronous Open here, before the worker releases the peer. */
        if (self->session->Stream == peer)
            netClose(peer, XNET_RESULT_CANCELLED, NULL, self);
        netDropped(self);
        return false;
    }
    xrtAtomicPtrStore(&self->accepted, peer, XMEMORY_SEQ_CST);
    if (xrtAtomic32Load(&self->stopped, XMEMORY_SEQ_CST)) (void)xrtNetStreamAbort(peer);
    return true;
}

static void listenerDropped(const void* raw)
{
    XL6SshStream* self = (XL6SshStream*)raw;
    if (!xrtAtomic32Load(&self->claimed, XMEMORY_ACQUIRE)) netDropped(self);
    else releaseStream(self);
}

static const xnetlistenereventsownershipv1 listenerPolicy = {
    sizeof(xnetlistenereventsownershipv1), {acceptStream, NULL, NULL}, listenerDropped, &streamOps
};

static bool startListener(xnetengine* engine, const struct xtlsclientconfig* tls, void* context)
{
    XL6SshConnect* call = context;
    XL6SshStream* self = call->self;
    xnetlistenconfig config;
    (void)tls;
    xrtNetListenConfigInit(&config);
    config.Address = call->target;
    config.Affinity = self->affinity;
    config.AcceptConcurrency = 1;
    if (!xrtNetEnginePin(engine)) return false;
    self->engine = engine;
    self->listener = xrtNetListenOwnedV1(engine, &config, self, &listenerPolicy);
    if (!self->listener) {
        (void)xrtNetEngineUnpin(engine);
        self->engine = NULL;
        return false;
    }
    return true;
}

typedef struct XL6SshStreamRoot {
    XL6SshStream link;
    xsshsessionstream driver;
    XL6SshSessionCore bridge;
} XL6SshStreamRoot;

XL6SshStream* xl6SshStreamAllocate(size_t size, void* data, const XL6SshStreamOwner* owner, uint64 affinity)
{
    XL6SshStream* self = xrtCalloc(1, size);
    if (!self) return NULL;
    if (!xrtEventInit(&self->done, true, false)) {
        xrtFree(self);
        return NULL;
    }
    if (!owner->Hold(owner->reference.Data)) {
        (void)xrtEventUnit(&self->done);
        xrtFree(self);
        return NULL;
    }
    self->refs = 1;
    self->owner = *owner;
    self->data = data;
    self->affinity = affinity;
    xrtAtomic32Init(&self->finished, 0);
    xrtAtomicPtrInit(&self->accepted, NULL);
    xrtAtomic32Init(&self->claimed, 0);
    xrtAtomic32Init(&self->stopped, 0);
    return self;
}

int xl6SshStreamSubmit(XL6SshStream* self, xvalue* engine, xnetaddr target, bool listen)
{
    XL6SshConnect call = {self, target};
    const xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    if (!handle) {
        releaseStream(self);
        return -1;
    }
    /* Connect can finish on another thread before it returns. Publish the
     * network credit before posting, and undo it only if submission fails. */
    self->refs = 2;
    if (!xl6ForeignNetClientVisitV1(handle, NULL, listen ? startListener : startStream, &call)) {
        if (!self->peer && !self->listener) releaseStream(self);
        xl6SshStreamDrop(self);
        return -1;
    }
    return 0;
}

static int createStream(bool listen, xvalue* engine, const xsshtransporttcpconfig* config, xstrview address, uint16 port,
    XL6SshStreamHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, XL6SshStream** output)
{
    *output = NULL;
    xnetaddr target;
    if ((!listen && !port) || (listen && config->Role != XSSH_ROLE_SERVER) || !handler || !owner || !xrtNetAddrTryParse(&target, address, port) ||
        (config->Role != XSSH_ROLE_CLIENT && config->Role != XSSH_ROLE_SERVER)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    XL6SshStream* self = xl6SshStreamAllocate(sizeof(XL6SshStreamRoot), data, owner, affinity);
    if (!self) return -1;
    XL6SshStreamRoot* root = (XL6SshStreamRoot*)self;
    self->handler = handler;
    self->session = &root->driver;
    self->bridge = &root->bridge;
    self->dispatch = xrtSshSessionStreamNetEvents();
    self->dispatchData = self->session;
    xsshsessiontcpconfig setup = {.Transport = *config};
    if (!xrtSshSessionStreamInit(self->session, &setup, &sshEvents, self)) {
        releaseStream(self);
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    if (xl6SshStreamSubmit(self, engine, target, listen) != 0) return -1;
    *output = self;
    return 0;
}

int xl6SshStreamConnect(xvalue* engine, const xsshtransporttcpconfig* config, xstrview address, uint16 port,
    XL6SshStreamHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, XL6SshStream** output)
{
    return createStream(false, engine, config, address, port, handler, data, owner, affinity, output);
}

int xl6SshStreamListenOnce(xvalue* engine, const xsshtransporttcpconfig* config, xstrview address, uint16 port,
    XL6SshStreamHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, XL6SshStream** output)
{
    return createStream(true, engine, config, address, port, handler, data, owner, affinity, output);
}

uint16 xl6SshStreamPort(XL6SshStream* self)
{
    xnetaddr address;
    if (self->listener)
        return xrtNetListenerLocal(self->listener, &address) ? address.Port : 0;
    return xrtNetStreamLocal(self->peer, &address) ? address.Port : 0;
}

bool xl6SshStreamFinished(XL6SshStream* self)
{
    return xrtAtomic32Load(&self->finished, XMEMORY_ACQUIRE) != 0;
}

int xl6SshStreamWait(XL6SshStream* self, int64 timeout)
{
    if (xl6SshStreamFinished(self)) return XWAIT_OK;
    if (xrtNetEngineCurrent(self->engine)) return XWAIT_ERROR;
    return xrtEventWaitFor(&self->done, timeout);
}

bool xl6SshStreamStop(XL6SshStream* self)
{
    if (self->listener) {
        xrtAtomic32Store(&self->stopped, 1, XMEMORY_SEQ_CST);
        xnetstream* peer = xrtAtomicPtrLoad(&self->accepted, XMEMORY_SEQ_CST);
        if (peer) return xrtNetStreamAbort(peer);
        return xrtNetListenerClose(self->listener) || xrtAtomic32Load(&self->claimed, XMEMORY_ACQUIRE) != 0;
    }
    return xrtNetStreamAbort(self->peer);
}

void xl6SshStreamDrop(XL6SshStream* self)
{
    if (!self) return;
    xerror* saved = xrtTakeError();
    if (self->listener) {
        (void)xl6SshStreamStop(self);
        xrtNetListenerDestroy(self->listener);
    }
    if (self->peer) {
        (void)xrtNetStreamAbort(self->peer);
        xrtNetStreamDestroy(self->peer);
    }
    if (self->engine) (void)xrtNetEngineUnpin(self->engine);
    releaseStream(self);
    xrtSetErrorTake(saved);
}

static void streamWakeTask(xnetworker* worker, void* raw)
{
    XL6SshStream* self = raw;
    if (xrtNetWorkerIsCurrent(worker) && !xl6SshStreamFinished(self) &&
        self->session && xrtSshSessionStreamState(self->session) < XSSH_SESSION_STREAM_CLOSING) {
        if (self->client) xl6SshClientWakeNotify((XL6SshClient*)self);
        else streamNotify(self, STREAM_WAKE, 0, 0, (xstrview){0}, NULL);
    }
}

static void streamWakeDrop(void* raw)
{
    releaseStream(raw);
}

static const xnettaskownershipv1 wakePolicy = {
    sizeof(xnettaskownershipv1), streamWakeTask, streamWakeDrop, &streamOps
};

bool xl6SshStreamWake(XL6SshStream* self)
{
    if (self->listener && xrtAtomic32Load(&self->claimed, XMEMORY_ACQUIRE) != 2) return false;
    if (xl6SshStreamFinished(self) || xrtOwnershipRefRetain(&self->refs) <= 0) return false;
    if (xrtNetEnginePostOwnedV1(self->engine, self->affinity, self, &wakePolicy)) return true;
    releaseStream(self);
    return false;
}

static bool destroyStream(void* raw)
{
    xl6SshStreamDrop(raw);
    return true;
}

/* The shell owns one credit each on the independent registration context,
 * the outbound stream or listener and the engine pin. Only the context owns the closure. */
static bool traceStream(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6SshStream* self = raw;
    return visit((xrtownershipref){self, &streamOps}, context) &&
           (self->listener ? visit(xrtNetListenerOwnership(self->listener), context)
                           : visit(xrtNetStreamOwnership(self->peer), context)) &&
           visit(xrtNetEngineOwnership(self->engine), context);
}

const XL6_ForeignViewDescriptorV1 xl6SshStreamPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.session.stream", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyStream,
    .TraceRaw = traceStream, .DestroyUnadopted = destroyStream
};

uint32 xl6SshStreamKind(XL6SshStreamEvent* event)
{
    return event->kind;
}

int xl6SshStreamValue(XL6SshStreamEvent* event)
{
    return event->value;
}

size_t xl6SshStreamQueued(XL6SshStreamEvent* event)
{
    return event->queued;
}

uint32 xl6SshStreamState(XL6SshStreamEvent* event)
{
    return xrtSshSessionStreamState(event->stream->session);
}

bool xl6SshStreamTcp(XL6SshStreamEvent* event)
{
    return xrtSshSessionStreamTcp(event->stream->session) != NULL;
}

uint32 xl6SshStreamSession(XL6SshStreamEvent* event)
{
    xsshsessiontcp* session = xrtSshSessionStreamSession(event->stream->session);
    return session ? xrtSshSessionTcpPhase(session) : XSSH_SESSION_FAILED;
}

uint32 xl6SshStreamAction(XL6SshStreamEvent* event)
{
    xsshsessiontcp* session = xrtSshSessionStreamSession(event->stream->session);
    return session ? xrtSshSessionTcpAction(session) : XSSH_SESSION_ACTION_FAILED;
}

uint32 xl6SshStreamReader(XL6SshStreamEvent* event)
{
    xsshsessionreader* reader = xrtSshSessionStreamReader(event->stream->session);
    return reader ? xrtSshSessionReaderState(reader) : XSSH_SESSION_READER_INVALID;
}

int xl6SshStreamVersion(XL6SshStreamEvent* event, void* output, size_t capacity, size_t* size)
{
    xstrview version = event->kind == STREAM_VERSION ? event->version : xrtSshSessionStreamVersion(event->stream->session);
    *size = version.Size;
    if (!version.Data) return XSSH_ERROR_STATE;
    if (version.Size > capacity) return XSSH_ERROR_SPACE;
    if (version.Size) memcpy(output, version.Data, version.Size);
    return XSSH_OK;
}

int xl6SshStreamPacket(XL6SshStreamEvent* event, void* output, size_t capacity, uint32* kind, size_t* size)
{
    const xsshsessiontcppacket* packet = event->packet ? event->packet : xrtSshSessionStreamPacket(event->stream->session);
    *kind = XSSH_SESSION_PACKET_NONE;
    *size = 0;
    if (!packet) return XSSH_ERROR_STATE;
    *kind = packet->Session.Kind;
    *size = packet->Session.Payload.Size;
    if (*size > capacity) return XSSH_ERROR_SPACE;
    if (*size) memcpy(output, packet->Session.Payload.Data, *size);
    return XSSH_OK;
}

static bool streamWritable(XL6SshStreamEvent* event)
{
    return !event->visiting && (event->kind == STREAM_ACTION || event->kind == STREAM_WAKE) &&
        xl6SshStreamState(event) == XSSH_SESSION_STREAM_OPEN;
}

int xl6SshStreamIdentify(XL6SshStreamEvent* event, xstrview version)
{
    xsshsessiontcp* session = xrtSshSessionStreamSession(event->stream->session);
    if (!session || !streamWritable(event)) return XSSH_ERROR_STATE;
    return xrtSshSessionTcpIdentificationWritePrepare(session, version);
}

int xl6SshStreamPrepare(XL6SshStreamEvent* event, const void* data, size_t length, const XL6SshRange* range)
{
    xsshsessiontcp* session = xrtSshSessionStreamSession(event->stream->session);
    xsshsessionpacketkind kind;
    xbytesview payload;
    if (!session || !streamWritable(event)) return XSSH_ERROR_STATE;
    if (!xl6SshMessagePayload(data, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshSessionTcpWritePrepare(session, payload, NULL, NULL, 0, xrtTimer(), &kind);
    if (code == XSSH_OK) session->Session.WritePayload = (xbytesview){0};
    return code;
}

int xl6SshStreamKexBegin(XL6SshStreamEvent* event, xbytesview host)
{
    xsshsessiontcp* session = xrtSshSessionStreamSession(event->stream->session);
    XL6SshSessionCore* bridge = event->stream->bridge;
    unsigned next = bridge->slot ^ 1u;
    if (!session || !streamWritable(event)) return XSSH_ERROR_STATE;
    if (host.Size > sizeof(bridge->host[next])) return XSSH_ERROR_ARGUMENT;
    if (host.Size) {
        memcpy(bridge->host[next], host.Data, host.Size);
        host.Data = bridge->host[next];
    }
    int code = xrtSshSessionTcpKexBegin(session, host);
    if (code == XSSH_OK) bridge->slot = next;
    return code;
}

bool xl6SshStreamKex(XL6SshStreamEvent* event, XL6SshKexVisit visit, void* context)
{
    xsshsessiontcp* session = xrtSshSessionStreamSession(event->stream->session);
    if (!session || !streamWritable(event) || session->Transport.ReadPending || session->Transport.WritePending)
        return false;
    XL6SshSessionCore* bridge = event->stream->bridge;
    bridge->state = xrtSshSessionTcpCore(session);
    event->visiting = true;
    bool ok = bridge->state && xl6SshSessionCoreKex(bridge, visit, context);
    event->visiting = false;
    return ok;
}

bool xl6SshStreamKexConst(XL6SshStreamEvent* event, XL6SshKexInspect inspect, void* context)
{
    xsshsessiontcp* session = xrtSshSessionStreamSession(event->stream->session);
    if (!session || event->visiting) return false;
    XL6SshSessionCore* bridge = event->stream->bridge;
    bridge->state = xrtSshSessionTcpCore(session);
    event->visiting = true;
    bool ok = bridge->state && xl6SshSessionCoreKexConst(bridge, inspect, context);
    event->visiting = false;
    return ok;
}

int xl6SshStreamHostKey(XL6SshStreamEvent* event, void* output, size_t capacity, size_t* size)
{
    xsshsessionreader* reader = xrtSshSessionStreamReader(event->stream->session);
    *size = 0;
    if (!reader || (reader->State != XSSH_SESSION_READER_IDLE && reader->State != XSSH_SESSION_READER_READY))
        return XSSH_ERROR_STATE;
    xbytesview host = xrtSshSessionReaderHostKey(reader);
    *size = host.Size;
    if (host.Size > capacity) return XSSH_ERROR_SPACE;
    if (host.Size) memcpy(output, host.Data, host.Size);
    return XSSH_OK;
}

int xl6SshStreamAuthBegin(XL6SshStreamEvent* event, const xsshauthguardpolicy* policy)
{
    xsshsessiontcp* session = xrtSshSessionStreamSession(event->stream->session);
    if (!session || !streamWritable(event)) return XSSH_ERROR_STATE;
    return xrtSshSessionTcpAuthBegin(session, policy, xrtTimer());
}

int xl6SshStreamAuthDefault(XL6SshStreamEvent* event)
{
    return xl6SshStreamAuthBegin(event, NULL);
}

bool xl6SshStreamDecide(XL6SshStreamEvent* event, uint32 decision)
{
    if ((event->kind != STREAM_VERSION && event->kind != STREAM_PACKET) || decision > XSSH_SESSION_STREAM_ABORT)
        return false;
    event->decision = (xsshsessionstreamdecision)decision;
    return true;
}

int xl6SshStreamDrive(XL6SshStreamEvent* event)
{
    if (event->visiting || event->kind != STREAM_WAKE) return XSSH_ERROR_STATE;
    return xrtSshSessionStreamDrive(event->stream->session);
}

int xl6SshStreamAccept(XL6SshStreamEvent* event)
{
    if (event->visiting || event->kind != STREAM_WAKE) return XSSH_ERROR_STATE;
    return xrtSshSessionStreamAccept(event->stream->session);
}

int xl6SshStreamReject(XL6SshStreamEvent* event)
{
    if (event->visiting || event->kind != STREAM_WAKE) return XSSH_ERROR_STATE;
    return xrtSshSessionStreamReject(event->stream->session);
}

bool xl6SshStreamAbort(XL6SshStreamEvent* event)
{
    if (event->visiting || event->kind == STREAM_PACKET || event->kind == STREAM_VERSION || event->kind == STREAM_CLOSE) return false;
    return xrtSshSessionStreamAbort(event->stream->session);
}
