#include "xlang_xssh_session_tcp.h"
#include <xl_foreign_net.h>
#include <float.h>

typedef struct XL6SshClientCore {
    xsshclientcore core;
    XL6SshAuthFailure failure;
    bool observed;
    bool awaiting;
} XL6SshClientCore;

struct XL6SshSessionTcp {
    XL6SshClientCore* client;
    XL6SshSessionCore bridge;
    xsshsessiontcp value;
    xnetbuf input;
    size_t limit;
    /* The upstream TCP transaction retains its read buffer across retries.
     * Never lend it a span into a caller-owned, resizable Buffer. */
    uint8* plain;
    size_t capacity;
    size_t used;
    xsshsessionreader reader;
    bool reading;
};

void xl6SshSessionTcpConfigInit(uint32 role, bool* ok, xsshtransporttcpconfig* output)
{
    xsshsessiontcpconfig config = {0};
    *ok = xrtSshSessionTcpConfigInit(&config, (xsshrole)role);
    *output = config.Transport;
}

int xl6SshSessionTcpInit(const xsshtransporttcpconfig* config, const xsshchannelsconfig* channels,
    double timer, size_t limit, size_t capacity, XL6SshSessionTcp** output)
{
    *output = NULL;
    if (capacity > (SIZE_MAX - sizeof(XL6SshSessionTcp)) / sizeof(uint64)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6SshSessionTcp* self = xrtCalloc(1, sizeof(*self) + capacity * sizeof(uint64));
    if (!self) return -1;
    XL6SshConnectionSession* route = &self->bridge.route;
    uint64* tokens = capacity ? (uint64*)(self + 1) : NULL;
    xsshsessiontcpconfig settings = {
        .Transport = *config, .ChannelResolve = xrtSshChannelsResolve,
        .ChannelUserData = &route->channels, .GlobalReplies = &route->replies
    };
    if (!xrtSshReplyQueueInit(&route->replies, tokens, capacity) ||
        !xrtNetBufInit(&self->input, NULL) ||
        !xrtSshSessionTcpInit(&self->value, NULL, &settings, timer) ||
        !xrtSshChannelsInit(&route->channels, NULL, channels)) {
        xrtSshSessionTcpClear(&self->value);
        xrtNetBufClear(&self->input);
        xrtFree(self);
        if (!xrtGetError()) xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    self->bridge.state = xrtSshSessionTcpCore(&self->value);
    route->state = &self->bridge.state->Connection;
    route->ready = true;
    self->limit = xl6SshTcpLimit(&self->value.Transport, limit);
    *output = self;
    return 0;
}

int xl6SshSessionTcpConfig(const xsshtransporttcpconfig* config, double timer, size_t limit,
    size_t capacity, XL6SshSessionTcp** output)
{
    return xl6SshSessionTcpInit(config, NULL, timer, limit, capacity, output);
}

int xl6SshSessionTcpDefault(uint32 role, double timer, size_t limit, size_t capacity, XL6SshSessionTcp** output)
{
    xsshsessiontcpconfig config;
    *output = NULL;
    if (!xrtSshSessionTcpConfigInit(&config, (xsshrole)role)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    return xl6SshSessionTcpInit(&config.Transport, NULL, timer, limit, capacity, output);
}

static void forgetPlain(XL6SshSessionTcp* self)
{
    if (self->used) xrtSecureZero(self->plain, self->used);
    self->used = 0;
}

static bool readerBusy(const XL6SshSessionTcp* self)
{
    return self->reading && self->reader.State != XSSH_SESSION_READER_IDLE;
}

static void wipeReaderPlain(XL6SshSessionTcp* self)
{
    xsshsessionreader* reader = &self->reader;
    if (reader->Plain.Reserved && reader->PlainSpan.Data && reader->Need.PlainSize <= reader->PlainSpan.Size)
        xrtSecureZero(reader->PlainSpan.Data, reader->Need.PlainSize);
}

bool xl6SshSessionReaderInit(XL6SshSessionTcp* self)
{
    if (self->reading || !self->bridge.route.ready || self->value.Session.Failed ||
        self->value.Transport.ReadPending) return false;
    self->reading = xrtSshSessionReaderInit(&self->reader, NULL, &self->value);
    return self->reading;
}

bool xl6SshSessionReaderClear(XL6SshSessionTcp* self)
{
    /* The KEX session can borrow the last committed host key. Only full
     * session teardown may release a reader still backing such a key. */
    if (!self->reading || readerBusy(self) || xrtNetBufSize(&self->reader.HostKey)) return false;
    if (self->client) return false;
    xrtSshSessionReaderClear(&self->reader);
    self->reading = false;
    return true;
}

uint32 xl6SshSessionReaderState(XL6SshSessionTcp* self)
{
    return xrtSshSessionReaderState(&self->reader);
}

bool xl6SshSessionReaderSession(XL6SshSessionTcp* self)
{
    xsshsessiontcp* session = xrtSshSessionReaderSession(&self->reader);
    return session == &self->value && !readerBusy(self) && xl6SshSessionTcpTransport(self);
}

uint32 xl6SshSessionReaderSessionConst(XL6SshSessionTcp* self)
{
    const xsshsessiontcp* session = xrtSshSessionReaderSessionConst(&self->reader);
    return session ? xrtSshSessionTcpPhase(session) : XSSH_SESSION_FAILED;
}

int xl6SshSessionReaderHostKey(XL6SshSessionTcp* self, void* data, size_t capacity, size_t* size)
{
    *size = 0;
    if (!self->reading || self->value.Session.Failed ||
        (self->reader.State != XSSH_SESSION_READER_IDLE && self->reader.State != XSSH_SESSION_READER_READY))
        return XSSH_ERROR_STATE;
    xbytesview host = xrtSshSessionReaderHostKey(&self->reader);
    *size = host.Size;
    if (host.Size > capacity) return XSSH_ERROR_SPACE;
    if (host.Size) memcpy(data, host.Data, host.Size);
    return XSSH_OK;
}

int xl6SshSessionReaderAbort(XL6SshSessionTcp* self)
{
    if (!readerBusy(self)) return XSSH_ERROR_STATE;
    wipeReaderPlain(self);
    return xrtSshSessionReaderAbort(&self->reader);
}

int xl6SshSessionReaderPrepare(XL6SshSessionTcp* self, double timer, XL6SshSessionTcpPacket* packet)
{
    *packet = (XL6SshSessionTcpPacket){0};
    if (!self->reading || self->value.Session.Failed ||
        self->value.Transport.ReadPending == XSSH_TRANSPORT_TCP_PENDING_IDENTIFICATION)
        return XSSH_ERROR_STATE;
    xsshsessiontcppacket value;
    bool clean = !xrtGetError();
    int code = xrtSshSessionReaderPrepare(&self->reader, &self->input, timer, &value);
    xl6SshReadStatus(code, clean);
    if (code != XSSH_OK) return code;
    const void* base = self->reader.PlainSpan.Data;
    if (!self->reader.Need.PlainSize) {
        xnetspan front;
        if (!xrtNetBufFront(&self->input, &front) || front.Size < self->value.Transport.ReadSize) {
            (void)xl6SshSessionReaderAbort(self);
            return XSSH_ERROR_STATE;
        }
        base = front.Data;
    }
    if (self->client) {
        self->client->observed = false;
        if (value.Session.Kind == XSSH_SESSION_PACKET_AUTH &&
            value.Session.Message.Auth == XSSH_AUTH_SESSION_PACKET_FAILURE) {
            xsshauthfailure failure = self->value.Session.Auth.Failure;
            self->client->failure.Methods = xl6SshMessageRange(base, failure.Methods.Data, failure.Methods.Size);
            self->client->failure.PartialSuccess = failure.PartialSuccess;
        }
    }
    packet->Transport = xl6SshOffsets(&value.Transport, base);
    code = xl6SshSessionProject(&self->bridge, base, &value.Session, &packet->Session);
    if (code != XSSH_OK) {
        (void)xl6SshSessionReaderAbort(self);
        *packet = (XL6SshSessionTcpPacket){0};
    }
    return code;
}

int xl6SshSessionReaderCommit(XL6SshSessionTcp* self, double timer, uint32* decision)
{
    *decision = XSSH_REKEY_NONE;
    if (!(timer >= 0.0 && timer <= DBL_MAX)) return XSSH_ERROR_ARGUMENT;
    if (!self->reading || self->reader.State != XSSH_SESSION_READER_READY) return XSSH_ERROR_STATE;
    if (self->client && !self->client->observed) {
        int status = xl6SshClientCoreObserve(self);
        if (status != XSSH_OK) return status;
    }
    /* Only projected metadata is used at commit. The reader cancels the
     * reserved span as part of the call, so clear it while still owned. */
    wipeReaderPlain(self);
    xsshrekeydecision next = XSSH_REKEY_NONE;
    int code = xrtSshSessionReaderCommit(&self->reader, timer, &next);
    *decision = next;
    return code;
}

static void releaseClient(XL6SshSessionTcp* self);

void xl6SshSessionTcpClear(XL6SshSessionTcp* self)
{
    if (!self->bridge.route.ready) return;
    if (self->reading) {
        wipeReaderPlain(self);
        xrtSshSessionReaderClear(&self->reader);
        self->reading = false;
    }
    releaseClient(self);
    self->bridge.route.ready = false;
    xrtSshSessionTcpClear(&self->value);
    xrtSshChannelsClear(&self->bridge.route.channels);
    xrtNetBufClear(&self->input);
    forgetPlain(self);
    if (self->plain) xrtFree(self->plain);
    self->plain = NULL;
    self->capacity = 0;
    self->limit = 0;
    self->bridge.route.replies = (xsshreplyqueue){0};
}

void xl6SshSessionTcpDrop(XL6SshSessionTcp* self)
{
    if (!self) return;
    xl6SshSessionTcpClear(self);
    xrtFree(self);
}

uint32 xl6SshSessionTcpPhase(XL6SshSessionTcp* self)
{
    return xrtSshSessionTcpPhase(&self->value);
}

uint32 xl6SshSessionTcpAction(XL6SshSessionTcp* self)
{
    return xrtSshSessionTcpAction(&self->value);
}

bool xl6SshSessionTcpTransport(XL6SshSessionTcp* self)
{
    xsshtransporttcp* transport = xrtSshSessionTcpTransport(&self->value);
    return transport && !transport->ReadPending && !transport->WritePending && xrtSshTransportCoreRekeyRequest(&transport->Core);
}

void xl6SshSessionTcpTransportConst(XL6SshSessionTcp* self, xsshtransportstate* state)
{
    const xsshtransporttcp* transport = xrtSshSessionTcpTransportConst(&self->value);
    *state = transport ? transport->Core.State : (xsshtransportstate){0};
}

bool xl6SshSessionTcpCore(XL6SshSessionTcp* self, XL6SshKexVisit visit, void* context)
{
    if (self->value.Transport.ReadPending || self->value.Transport.WritePending) return false;
    return xrtSshSessionTcpCore(&self->value) && xl6SshSessionCoreKex(&self->bridge, visit, context);
}

bool xl6SshSessionTcpCoreConst(XL6SshSessionTcp* self, XL6SshKexInspect inspect, void* context)
{
    return xrtSshSessionTcpCoreConst(&self->value) && xl6SshSessionCoreKexConst(&self->bridge, inspect, context);
}

static int tcpKexBegin(XL6SshSessionTcp* self, xbytesview host, const xbytesview* secret)
{
    XL6SshSessionCore* bridge = &self->bridge;
    unsigned next = bridge->slot ^ 1u;
    if (host.Size > sizeof(bridge->host[next])) return XSSH_ERROR_ARGUMENT;
    if (host.Size) {
        memcpy(bridge->host[next], host.Data, host.Size);
        host.Data = bridge->host[next];
    }
    int code = secret ? xrtSshSessionTcpKexBeginWithPrivate(&self->value, host, *secret)
                      : xrtSshSessionTcpKexBegin(&self->value, host);
    if (code == XSSH_OK) bridge->slot = next;
    return code;
}

int xl6SshSessionTcpKexBegin(XL6SshSessionTcp* self, xbytesview host)
{
    return tcpKexBegin(self, host, NULL);
}

int xl6SshSessionTcpKexBeginWithPrivate(XL6SshSessionTcp* self, xbytesview host, const void* data, size_t length)
{
    if (length != XSSH_CURVE25519_PRIVATE_SIZE) return XSSH_ERROR_ARGUMENT;
    xbytesview key = {data, length};
    return tcpKexBegin(self, host, &key);
}

int xl6SshSessionTcpAuthBegin(XL6SshSessionTcp* self, const xsshauthguardpolicy* policy, double timer)
{
    return xrtSshSessionTcpAuthBegin(&self->value, policy, timer);
}

int xl6SshSessionTcpAuthDefault(XL6SshSessionTcp* self, double timer)
{
    return xl6SshSessionTcpAuthBegin(self, NULL, timer);
}

size_t xl6SshSessionTcpInputSize(XL6SshSessionTcp* self)
{
    return self->bridge.route.ready ? xrtNetBufSize(&self->input) : 0;
}

size_t xl6SshSessionTcpInputLimit(XL6SshSessionTcp* self)
{
    return self->limit;
}

int xl6SshSessionTcpFeed(XL6SshSessionTcp* self, const void* input, size_t length, const XL6SshRange* range)
{
    if (!self->bridge.route.ready || self->value.Transport.ReadPending || self->value.Session.Failed)
        return XSSH_ERROR_STATE;
    return xl6SshTcpAppend(&self->input, self->limit, input, length, range);
}

uint32 xl6SshSessionTcpReadPending(XL6SshSessionTcp* self)
{
    return self->value.Transport.ReadPending;
}

uint32 xl6SshSessionTcpWritePending(XL6SshSessionTcp* self)
{
    return self->value.Transport.WritePending;
}

int xl6SshSessionTcpIdentificationWritePrepare(XL6SshSessionTcp* self, xstrview version)
{
    return xrtSshSessionTcpIdentificationWritePrepare(&self->value, version);
}

int xl6SshSessionTcpIdentificationReadPrepare(XL6SshSessionTcp* self, XL6SshRange* version)
{
    *version = (XL6SshRange){0};
    xstrview value;
    int code = xrtSshSessionTcpIdentificationReadPrepare(&self->value, &self->input, &value);
    if (code != XSSH_OK) return code;
    xnetspan front;
    if (!xrtNetBufFront(&self->input, &front) || front.Size < self->value.Transport.ReadSize) {
        (void)xrtSshSessionTcpReadAbort(&self->value);
        return XSSH_ERROR_STATE;
    }
    *version = xl6SshMessageRange(front.Data, value.Data, value.Size);
    return XSSH_OK;
}

static int tcpSessionWrite(XL6SshSessionTcp* self, xbytesview payload, double timer, int64 local, uint64 token,
                           XL6SshPaddingSource* source, uint32* kind)
{
    *kind = XSSH_SESSION_PACKET_NONE;
    if (!self->bridge.route.ready || self->value.Session.Failed ||
        self->value.Transport.WritePending || self->value.Transport.ReadPending) return XSSH_ERROR_STATE;
    xsshchannelcore* channel;
    xsshreplyqueue* queue;
    int code = xl6SshConnectionTargets(&self->bridge.route, payload, local, &channel, &queue);
    if (code != XSSH_OK) return code;
    xsshsessionpacketkind pending = XSSH_SESSION_PACKET_NONE;
    if (source) {
        code = xrtSshSessionTcpWritePrepareWithPadding(&self->value, payload, channel, queue, token,
            xl6SshPaddingInvoke, source, timer, &pending);
    } else {
        code = xrtSshSessionTcpWritePrepare(&self->value, payload, channel, queue, token, timer, &pending);
    }
    if (code == XSSH_OK) {
        /* Both operations have already bound the packet to the transport. */
        self->value.Session.WritePayload = (xbytesview){0};
        *kind = pending;
    }
    return code;
}

int xl6SshSessionTcpWritePrepare(XL6SshSessionTcp* self, const void* input, size_t length, const XL6SshRange* range,
    double timer, int64 local, uint64 token, uint32* kind)
{
    *kind = XSSH_SESSION_PACKET_NONE;
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return tcpSessionWrite(self, payload, timer, local, token, NULL, kind);
}

int xl6SshSessionTcpWritePrepareWithPadding(XL6SshSessionTcp* self, xbytesview payload, double timer,
    XL6SshPadProc callback, void* context, int64 local, uint64 token, uint32* kind)
{
    XL6SshPaddingSource source = {callback, context};
    return tcpSessionWrite(self, payload, timer, local, token, &source, kind);
}

typedef struct XL6SshTcpSessionSubmit {
    xsshsessiontcp* session;
    double timer;
    xnetresult result;
    xsshrekeydecision decision;
} XL6SshTcpSessionSubmit;

static bool submitSession(struct xnetstream* stream, void* data)
{
    XL6SshTcpSessionSubmit* call = data;
    call->result = xrtSshSessionTcpWriteSubmit(call->session, stream, call->timer, &call->decision);
    return true;
}

int xl6SshSessionTcpWriteSubmit(XL6SshSessionTcp* self, xvalue* stream, double timer, uint32* decision)
{
    *decision = XSSH_REKEY_NONE;
    if (!self->bridge.route.ready || !self->value.Transport.WritePending || self->value.Session.Failed ||
        self->value.Transport.Core.State.Phase == XSSH_TRANSPORT_CLOSED ||
        !(timer >= 0.0 && timer <= DBL_MAX)) return XNET_RESULT_ERROR;
    xsshconnectionsession* connection = &self->value.Session.Connection;
    xsshchannel* opening = connection->WritePending == XSSH_CONNECTION_PACKET_CHANNEL_OPEN
        ? (xsshchannel*)connection->Channel : NULL;
    const xvalue* owner = xrtValueObjectGet(stream, XRT_STR_LITERAL("handle"));
    XL6SshTcpSessionSubmit call = {&self->value, timer, XNET_RESULT_ERROR, XSSH_REKEY_NONE};
    if (!xl6ForeignTcpVisitV1(owner, submitSession, &call)) return XNET_RESULT_ERROR;
    if (call.result == XNET_RESULT_OK && opening) opening->UserData = &self->bridge.route;
    *decision = call.decision;
    return call.result;
}

int xl6SshSessionTcpWriteAbort(XL6SshSessionTcp* self)
{
    return xrtSshSessionTcpWriteAbort(&self->value);
}

size_t xl6SshSessionTcpWriteSize(XL6SshSessionTcp* self)
{
    return xrtSshSessionTcpWriteSize(&self->value);
}

int xl6SshSessionTcpReadInspect(XL6SshSessionTcp* self, xsshpacketneed* need)
{
    *need = (xsshpacketneed){0};
    return xrtSshSessionTcpReadInspect(&self->value, &self->input, need);
}

static int tcpSessionWorkspace(XL6SshSessionTcp* self)
{
    if (self->value.Transport.Core.Codec.ReadMode == XSSH_PACKET_MODE_PLAIN ||
        self->value.Transport.ReadPending) return XSSH_OK;
    xsshpacketneed need;
    int code = xrtSshSessionTcpReadInspect(&self->value, &self->input, &need);
    /* Let ReadPrepare handle invalid header errors and close the session. */
    if (code != XSSH_OK) return code == XSSH_NEED_MORE ? code : XSSH_OK;
    if (need.WireSize > xrtNetBufSize(&self->input)) return XSSH_NEED_MORE;
    if (need.PlainSize > self->limit) return XSSH_ERROR_SPACE;
    if (need.PlainSize > self->capacity) {
        uint8* plain = xrtMalloc(need.PlainSize);
        if (!plain) return XSSH_ERROR_SPACE;
        if (self->plain) xrtFree(self->plain);
        self->plain = plain;
        self->capacity = need.PlainSize;
    }
    self->used = need.PlainSize;
    return XSSH_OK;
}

int xl6SshSessionTcpReadPrepare(XL6SshSessionTcp* self, double timer, XL6SshSessionTcpPacket* packet)
{
    *packet = (XL6SshSessionTcpPacket){0};
    if (!(timer >= 0.0 && timer <= DBL_MAX)) return XSSH_ERROR_ARGUMENT;
    if (self->reading || !self->bridge.route.ready || self->value.Session.Failed || self->value.Session.ReadPending ||
        self->value.Transport.ReadPending == XSSH_TRANSPORT_TCP_PENDING_IDENTIFICATION) return XSSH_ERROR_STATE;
    int code = tcpSessionWorkspace(self);
    if (code != XSSH_OK) return code;
    xsshsessiontcppacket value;
    bool clean = !xrtGetError();
    code = xrtSshSessionTcpReadPrepare(&self->value, &self->input, self->plain, self->used,
        self->bridge.access.peer, sizeof(self->bridge.access.peer), NULL, timer, &value);
    xl6SshReadStatus(code, clean);
    if (code != XSSH_OK) {
        if (!self->value.Transport.ReadPending) forgetPlain(self);
        return code;
    }
    const void* base = self->plain;
    if (!self->used) {
        xnetspan front;
        if (!xrtNetBufFront(&self->input, &front) || front.Size < self->value.Transport.ReadSize) {
            (void)xrtSshSessionTcpReadAbort(&self->value);
            return XSSH_ERROR_STATE;
        }
        base = front.Data;
    }
    packet->Transport = xl6SshOffsets(&value.Transport, base);
    code = xl6SshSessionProject(&self->bridge, base, &value.Session, &packet->Session);
    if (code != XSSH_OK) {
        (void)xrtSshSessionTcpReadAbort(&self->value);
        forgetPlain(self);
        *packet = (XL6SshSessionTcpPacket){0};
    }
    return code;
}

int xl6SshSessionTcpCopyInput(XL6SshSessionTcp* self, void* data, size_t capacity,
    const XL6SshRange* range, size_t* required)
{
    *required = 0;
    if (!self->bridge.route.ready || !self->value.Transport.ReadPending ||
        (self->value.Transport.ReadPending == XSSH_TRANSPORT_TCP_PENDING_PACKET &&
         !self->value.Session.ReadPending)) return XSSH_ERROR_STATE;
    const uint8* plain = self->plain;
    size_t used = self->used;
    if (readerBusy(self)) {
        if (self->reader.State != XSSH_SESSION_READER_READY) return XSSH_ERROR_STATE;
        plain = self->reader.PlainSpan.Data;
        used = self->reader.Need.PlainSize;
    }
    size_t count = used ? used : self->value.Transport.ReadSize;
    if (range->Offset > count || range->Size > count - range->Offset) return XSSH_ERROR_ARGUMENT;
    *required = range->Size;
    if (range->Size > capacity) return XSSH_ERROR_SPACE;
    if (!range->Size) return XSSH_OK;
    if (used) {
        memcpy(data, plain + range->Offset, range->Size);
        return XSSH_OK;
    }
    return xrtNetBufPeek(&self->input, range->Offset, data, range->Size) == range->Size ? XSSH_OK : XSSH_ERROR_STATE;
}

int xl6SshSessionTcpReadCommit(XL6SshSessionTcp* self, double timer, uint32* decision)
{
    xsshrekeydecision next = XSSH_REKEY_NONE;
    *decision = XSSH_REKEY_NONE;
    if (readerBusy(self)) return XSSH_ERROR_STATE;
    int code = xrtSshSessionTcpReadCommit(&self->value, timer, &next);
    if (!self->value.Transport.ReadPending) forgetPlain(self);
    *decision = next;
    return code;
}

int xl6SshSessionTcpReadAbort(XL6SshSessionTcp* self)
{
    if (readerBusy(self)) return XSSH_ERROR_STATE;
    int code = xrtSshSessionTcpReadAbort(&self->value);
    if (!self->value.Transport.ReadPending) forgetPlain(self);
    return code;
}

int xl6SshSessionTcpAuth(XL6SshSessionTcp* self, double timer, uint32* decision)
{
    return xl6SshSessionCoreAuth(&self->bridge, timer, decision);
}

int xl6SshSessionTcpAuthConst(XL6SshSessionTcp* self, xsshauthguard* budget)
{
    return xl6SshSessionCoreAuthConst(&self->bridge, budget);
}

uint32 xl6SshSessionTcpAuthEvent(XL6SshSessionTcp* self)
{
    return xl6SshSessionCoreAuthEvent(&self->bridge);
}

bool xl6SshSessionTcpConnectionConst(XL6SshSessionTcp* self)
{
    return xl6SshSessionCoreConnectionConst(&self->bridge);
}

int xl6SshSessionTcpConnection(XL6SshSessionTcp* self, uint32* local)
{
    return xl6SshSessionCoreConnection(&self->bridge, local);
}

int xl6SshSessionTcpAccept(XL6SshSessionTcp* self, const XL6SshConnectionPacket* packet, uint32* local)
{
    return xl6SshSessionCoreAccept(&self->bridge, packet, local);
}

int xl6SshSessionTcpConsume(XL6SshSessionTcp* self, uint32 local, uint32 amount)
{
    return xl6SshSessionCoreConsume(&self->bridge, local, amount);
}

int xl6SshSessionTcpRemove(XL6SshSessionTcp* self, uint32 local)
{
    return xl6SshSessionCoreRemove(&self->bridge, local);
}

int xl6SshSessionTcpDiscard(XL6SshSessionTcp* self, uint32 local)
{
    return xl6SshSessionCoreDiscard(&self->bridge, local);
}

int xl6SshSessionTcpReserve(XL6SshSessionTcp* self, uint32 local, size_t capacity)
{
    return xl6SshSessionCoreReserve(&self->bridge, local, capacity);
}

void xl6SshSessionTcpLookup(XL6SshSessionTcp* self, uint32 local, bool* found, XL6SshChannelInfo* info)
{
    xl6SshSessionCoreLookup(&self->bridge, local, found, info);
}

size_t xl6SshSessionTcpCount(XL6SshSessionTcp* self)
{
    return xl6SshSessionCoreCount(&self->bridge);
}

size_t xl6SshSessionTcpReplyCount(XL6SshSessionTcp* self)
{
    return xl6SshSessionCoreReplyCount(&self->bridge);
}

void xl6SshClientCoreConfigInit(bool* ok, XL6SshClientCoreConfig* config)
{
    xsshclientcoreconfig value;
    *config = (XL6SshClientCoreConfig){0};
    *ok = xrtSshClientCoreConfigInit(&value);
    if (*ok) {
        config->AuthGuard = value.AuthGuard;
        config->OutputInitial = value.OutputInitial;
        config->OutputLimit = value.OutputLimit;
        config->ProbeNone = value.ProbeNone;
    }
}

static xsshclienthostdecision deferClientHost(xsshclientcore* core, const xsshclienthost* host, void* context)
{
    (void)core;
    (void)host;
    (void)context;
    return XSSH_CLIENT_HOST_DEFER;
}

static void releaseClient(XL6SshSessionTcp* self)
{
    if (!self->client) return;
    xrtSshClientCoreClear(&self->client->core);
    xrtFree(self->client);
    self->client = NULL;
}

int xl6SshClientCoreInit(XL6SshSessionTcp* self, const XL6SshClientCoreConfig* config, xstrview user, xstrview version)
{
    if (!self->bridge.route.ready || self->client || self->value.Session.Role != XSSH_ROLE_CLIENT ||
        readerBusy(self) || self->value.Transport.ReadPending || self->value.Transport.WritePending ||
        xrtSshSessionTcpAction(&self->value) != XSSH_SESSION_ACTION_WRITE_IDENTIFICATION) return XSSH_ERROR_STATE;
    xsshclientcoreconfig settings;
    if (!xrtSshClientCoreConfigInit(&settings)) return XSSH_ERROR_STATE;
    if (config) {
        settings.AuthGuard = config->AuthGuard;
        settings.OutputInitial = config->OutputInitial;
        settings.OutputLimit = config->OutputLimit;
        settings.ProbeNone = config->ProbeNone;
    }
    if (!user.Size || !version.Size || version.Size > XSSH_IDENTIFICATION_MAX ||
        !settings.OutputInitial || settings.OutputInitial > settings.OutputLimit) return XSSH_ERROR_ARGUMENT;
    if (user.Size > SIZE_MAX - sizeof(XL6SshClientCore) - version.Size) return XSSH_ERROR_OVERFLOW;
    XL6SshClientCore* client = xrtCalloc(1, sizeof(*client) + version.Size + user.Size);
    if (!client) return XSSH_ERROR_SPACE;
    /* The core borrows these two views until clear. Keep them in one stable
     * allocation even when the language inputs were temporaries. */
    char* storage = (char*)(client + 1);
    memcpy(storage, version.Data, version.Size);
    memcpy(storage + version.Size, user.Data, user.Size);
    settings.Version = (xstrview){storage, version.Size};
    settings.User = (xstrview){storage + version.Size, user.Size};
    settings.HostKey = deferClientHost;
    if (!xrtSshClientCoreInit(&client->core, &settings)) {
        xrtFree(client);
        return XSSH_ERROR_ARGUMENT;
    }
    if (!self->reading && !xl6SshSessionReaderInit(self)) {
        xrtSshClientCoreClear(&client->core);
        xrtFree(client);
        return XSSH_ERROR_STATE;
    }
    self->client = client;
    return XSSH_OK;
}

int xl6SshClientCoreDefault(XL6SshSessionTcp* self, xstrview user)
{
    return xl6SshClientCoreInit(self, NULL, user, XRT_STR_LITERAL(XSSH_CLIENT_VERSION_DEFAULT));
}

bool xl6SshClientCoreClear(XL6SshSessionTcp* self)
{
    if (!self->client || readerBusy(self) || self->value.Transport.ReadPending ||
        self->value.Transport.WritePending) return false;
    releaseClient(self);
    return true;
}

int xl6SshClientCoreObserve(XL6SshSessionTcp* self)
{
    XL6SshClientCore* client = self->client;
    if (!client || self->reader.State != XSSH_SESSION_READER_READY) return XSSH_ERROR_STATE;
    if (client->observed) return XSSH_OK;
    xsshsessiontcppacket packet = {0};
    xsshsessioncore* session = &self->value.Session;
    packet.Session.Kind = session->ReadPending;
    if (packet.Session.Kind == XSSH_SESSION_PACKET_AUTH) {
        packet.Session.Message.Auth = session->Auth.ReadPending;
        if (packet.Session.Message.Auth == XSSH_AUTH_SESSION_PACKET_FAILURE) {
            /* The language projection discarded the borrow. Rebuild only
             * while the reader still pins this exact packet. */
            const void* base = self->reader.PlainSpan.Data;
            size_t length = self->reader.Need.PlainSize;
            if (!length) {
                xnetspan front;
                length = self->value.Transport.ReadSize;
                if (!xrtNetBufFront(&self->input, &front) || front.Size < length) return XSSH_ERROR_STATE;
                base = front.Data;
            }
            xbytesview methods;
            if (!xl6SshMessagePayload(base, length, &client->failure.Methods, &methods)) return XSSH_ERROR_STATE;
            session->Auth.Failure.Methods = (xstrview){(const char*)methods.Data, methods.Size};
            session->Auth.Failure.PartialSuccess = client->failure.PartialSuccess;
        }
    }
    int code = xrtSshClientCoreObserve(&client->core, &self->value, &packet);
    session->Auth.Failure = (xsshauthfailure){0};
    client->observed = code == XSSH_OK;
    return code;
}

int xl6SshClientCoreAuthMethods(XL6SshSessionTcp* self, void* output, size_t capacity, size_t* size, bool* partial)
{
    *size = 0;
    *partial = false;
    if (!self->client) return XSSH_ERROR_STATE;
    xstrview methods = xrtSshClientCoreAuthMethods(&self->client->core, partial);
    *size = methods.Size;
    if (methods.Size > capacity) return XSSH_ERROR_SPACE;
    if (methods.Size) memcpy(output, methods.Data, methods.Size);
    return XSSH_OK;
}

static int advanceClient(XL6SshSessionTcp* self, double timer, xsshclientauthproc authenticate,
                         void* context, uint32* kind)
{
    *kind = XSSH_CLIENT_NEXT_INPUT;
    if (!(timer >= 0.0 && timer <= DBL_MAX)) return XSSH_ERROR_ARGUMENT;
    XL6SshClientCore* client = self->client;
    if (!client || !self->reading || self->value.Session.Failed) return XSSH_ERROR_STATE;
    if (authenticate && (!client->awaiting || xrtSshSessionTcpAction(&self->value) != XSSH_SESSION_ACTION_WRITE_AUTH_REQUEST))
        return XSSH_ERROR_STATE;
    if (readerBusy(self) || self->value.Transport.ReadPending || self->value.Transport.WritePending) {
        *kind = XSSH_CLIENT_NEXT_TRANSACTION;
        return XSSH_OK;
    }
    xsshclientnext next;
    xsshclientcore* core = &client->core;
    /* Secret views and the native builder are scoped to this synchronous
     * call. Do not keep a password, seed or xlang callback in the core. */
    core->Config.Authenticate = authenticate;
    core->Config.AuthenticateData = context;
    int code = xrtSshClientCoreNext(core, &self->value, &self->reader, timer, &next);
    core->Config.Authenticate = NULL;
    core->Config.AuthenticateData = NULL;
    if (code == XSSH_OK) {
        if (next.Kind == XSSH_CLIENT_NEXT_IDENTIFICATION) {
            code = xrtSshSessionTcpIdentificationWritePrepare(&self->value, next.Text);
        } else if (next.Kind == XSSH_CLIENT_NEXT_PAYLOAD) {
            uint32 packet;
            code = tcpSessionWrite(self, next.Data, timer, -1, 0, NULL, &packet);
        }
        if (code == XSSH_OK) {
            *kind = next.Kind;
            client->awaiting = next.Kind == XSSH_CLIENT_NEXT_AUTH;
        }
    }
    if (authenticate && core->Output) xrtSecureZero(core->Output, core->OutputCapacity);
    return code;
}

int xl6SshClientCoreNext(XL6SshSessionTcp* self, double timer, uint32* kind)
{
    return advanceClient(self, timer, NULL, NULL, kind);
}

int xl6SshClientCoreHostKeyAccept(XL6SshSessionTcp* self)
{
    if (!self->client || readerBusy(self)) return XSSH_ERROR_STATE;
    return xrtSshClientCoreHostKeyAccept(&self->client->core, &self->value);
}

int xl6SshClientCoreHostKeyReject(XL6SshSessionTcp* self)
{
    if (!self->client || readerBusy(self)) return XSSH_ERROR_STATE;
    return xrtSshClientCoreHostKeyReject(&self->client->core, &self->value);
}

int xl6SshClientPasswordAuth(XL6SshSessionTcp* self, const void* data, size_t size, double timer, uint32* kind)
{
    xstrview password = {data, size};
    return advanceClient(self, timer, xrtSshClientPasswordAuth, &password, kind);
}

int xl6SshClientEd25519Auth(XL6SshSessionTcp* self, const void* input, size_t length,
                           const XL6SshEd25519IdentityView* view, double timer, uint32* kind)
{
    xsshed25519identity identity;
    *kind = XSSH_CLIENT_NEXT_INPUT;
    if (!xl6SshIdentityFields(input, length, view, &identity)) return XSSH_ERROR_ARGUMENT;
    return advanceClient(self, timer, xrtSshClientEd25519Auth, &identity, kind);
}

static bool destroySessionTcp(void* raw)
{
    xl6SshSessionTcpDrop(raw);
    return true;
}

static bool beginSessionTcp(void* raw, void* scope)
{
    XL6SshSessionTcp* session = raw;
    if (session->bridge.active) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    session->bridge.active = true;
    *(XL6SshSessionTcp**)scope = session;
    return true;
}

static bool endSessionTcp(void* scope)
{
    (*(XL6SshSessionTcp**)scope)->bridge.active = false;
    return true;
}

static bool busySessionTcp(const void* raw)
{
    return ((const XL6SshSessionTcp*)raw)->bridge.active;
}

/* Block reentry. A close request defers physical release until the callback unwinds. */
const XL6_ForeignViewDescriptorV1 xl6SshSessionTcpPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.session.tcp", .watchAlignment = 1,
    .callBytes = sizeof(XL6SshSessionTcpScope), .callAlignment = _Alignof(XL6SshSessionTcpScope),
    .CallBegin = beginSessionTcp, .CallEnd = endSessionTcp, .Busy = busySessionTcp,
    .Destroy = destroySessionTcp, .DestroyUnadopted = destroySessionTcp,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};
