#include "xlang_xssh_session_core.h"

/* SessionTcp uses the same channel and KEX projection against its own
 * embedded core. Standalone sessions keep the core in this allocation. */
typedef struct XL6SshSessionRoot {
    XL6SshSessionCore bridge;
    xsshsessioncore value;
} XL6SshSessionRoot;

static void releaseWrite(XL6SshSessionCore* self)
{
    self->state->WritePayload = (xbytesview){0};
    if (self->staged) {
        xrtSecureZero(self->staged, self->used);
        xrtFree(self->staged);
        self->staged = NULL;
        self->used = 0;
    }
}

int xl6SshSessionCoreInit(uint32 role, const xsshchannelsconfig* config, size_t capacity,
    XL6SshPool* pool, XL6SshSessionCore** output)
{
    *output = NULL;
    if (capacity > (SIZE_MAX - sizeof(XL6SshSessionRoot)) / sizeof(uint64)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6SshSessionRoot* root = xrtCalloc(1, sizeof(*root) + capacity * sizeof(uint64));
    if (!root) return -1;
    XL6SshSessionCore* self = &root->bridge;
    self->state = &root->value;
    xnetbufpool* native = pool ? xl6SshPoolAcquire(pool) : NULL;
    if (pool && !native) {
        xrtFree(self);
        return -1;
    }
    XL6SshConnectionSession* route = &self->route;
    uint64* tokens = capacity ? (uint64*)(root + 1) : NULL;
    if (!xrtSshReplyQueueInit(&route->replies, tokens, capacity) ||
        !xrtSshSessionCoreInit(self->state, native, (xsshrole)role, xrtSshChannelsResolve,
                               &route->channels, &route->replies)) {
        xl6SshPoolDrop(pool);
        xrtFree(self);
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    if (!xrtSshChannelsInit(&route->channels, native, config)) {
        xrtSshSessionCoreClear(self->state);
        xl6SshPoolDrop(pool);
        xrtFree(self);
        return -1;
    }
    route->state = &self->state->Connection;
    route->ready = true;
    self->pool = pool;
    *output = self;
    return 0;
}

int xl6SshSessionCoreInitDefault(uint32 role, size_t capacity, XL6SshSessionCore** output)
{
    return xl6SshSessionCoreInit(role, NULL, capacity, NULL, output);
}

int xl6SshSessionCoreInitConfig(uint32 role, const xsshchannelsconfig* config, size_t capacity, XL6SshSessionCore** output)
{
    return xl6SshSessionCoreInit(role, config, capacity, NULL, output);
}

void xl6SshSessionCoreClear(XL6SshSessionCore* self)
{
    if (!self->route.ready) return;
    self->route.ready = false;
    xrtSshSessionCoreClear(self->state);
    releaseWrite(self);
    xrtSshChannelsClear(&self->route.channels);
    self->route.replies = (xsshreplyqueue){0};
    xl6SshPoolDrop(self->pool);
    self->pool = NULL;
}

void xl6SshSessionCoreDrop(XL6SshSessionCore* self)
{
    if (!self) return;
    xl6SshSessionCoreClear(self);
    xrtFree(self);
}

void xl6SshSessionCoreFail(XL6SshSessionCore* self)
{
    xrtSshSessionCoreFail(self->state);
    releaseWrite(self);
}

uint32 xl6SshSessionCorePhase(XL6SshSessionCore* self, XL6SshTransportCore* core)
{
    return xrtSshSessionCorePhase(self->state, &core->value);
}

uint32 xl6SshSessionCoreAction(XL6SshSessionCore* self, XL6SshTransportCore* core)
{
    return xrtSshSessionCoreAction(self->state, &core->value);
}

uint32 xl6SshSessionCoreWritePending(XL6SshSessionCore* self)
{
    return self->state->WritePending;
}

uint32 xl6SshSessionCoreReadPending(XL6SshSessionCore* self)
{
    return self->state->ReadPending;
}

bool xl6SshSessionCoreWriteBound(XL6SshSessionCore* self)
{
    return self->state->WriteBound;
}

int xl6SshSessionCoreVersionPrepare(XL6SshSessionCore* self, XL6SshTransportCore* core, uint32 direction, xstrview version)
{
    return xrtSshSessionCoreVersionPrepare(self->state, &core->value, (xsshtransportdirection)direction, version);
}

int xl6SshSessionCoreVersionCommit(XL6SshSessionCore* self, XL6SshTransportCore* core)
{
    return xrtSshSessionCoreVersionCommit(self->state, &core->value);
}

int xl6SshSessionCoreVersionAbort(XL6SshSessionCore* self, XL6SshTransportCore* core)
{
    return xrtSshSessionCoreVersionAbort(self->state, &core->value);
}

/* The exchange borrows the server's public key through the generation.
 * A failed retry must not clobber the previously accepted blob. */
static int sessionKexBegin(XL6SshSessionCore* self, XL6SshTransportCore* core,
                           xbytesview host, const xbytesview* secret)
{
    unsigned next = self->slot ^ 1u;
    if (host.Size > sizeof(self->host[next])) return XSSH_ERROR_ARGUMENT;
    if (host.Size) {
        memcpy(self->host[next], host.Data, host.Size);
        host.Data = self->host[next];
    }
    int code = secret ? xrtSshSessionCoreKexBeginWithPrivate(self->state, &core->value, host, *secret)
                      : xrtSshSessionCoreKexBegin(self->state, &core->value, host);
    if (code == XSSH_OK) self->slot = next;
    return code;
}

int xl6SshSessionCoreKexBegin(XL6SshSessionCore* self, XL6SshTransportCore* core, xbytesview host)
{
    return sessionKexBegin(self, core, host, NULL);
}

int xl6SshSessionCoreKexBeginWithPrivate(XL6SshSessionCore* self, XL6SshTransportCore* core, xbytesview host,
    const void* data, size_t length)
{
    if (length != XSSH_CURVE25519_PRIVATE_SIZE) return XSSH_ERROR_ARGUMENT;
    xbytesview key = {data, length};
    return sessionKexBegin(self, core, host, &key);
}

bool xl6SshSessionCoreKex(XL6SshSessionCore* self, XL6SshKexVisit visit, void* context)
{
    if (!visit || self->state->WritePending || self->state->ReadPending) return false;
    xsshkexexchange* exchange = xrtSshSessionCoreKex(self->state);
    xsshkexsession* state = exchange ? xrtSshKexExchangeSession(exchange) : NULL;
    if (!state) return false;
    self->access.view = state;
    self->access.writable = state;
    bool ok = visit(&self->access, context);
    self->access.writable = NULL;
    self->access.view = NULL;
    return ok;
}

bool xl6SshSessionCoreKexConst(XL6SshSessionCore* self, XL6SshKexInspect inspect, void* context)
{
    const xsshkexexchange* exchange = xrtSshSessionCoreKexConst(self->state);
    const xsshkexsession* state = exchange ? xrtSshKexExchangeSessionConst(exchange) : NULL;
    if (!state || !inspect) return false;
    XL6SshKexView view = {.view = state};
    return inspect(&view, context);
}

int xl6SshSessionCoreAuthBegin(XL6SshSessionCore* self, XL6SshTransportCore* core, const xsshauthguardpolicy* policy, double timer)
{
    return xrtSshSessionCoreAuthBegin(self->state, &core->value, policy, timer);
}

int xl6SshSessionCoreAuthBeginDefault(XL6SshSessionCore* self, XL6SshTransportCore* core, double timer)
{
    return xl6SshSessionCoreAuthBegin(self, core, NULL, timer);
}

int xl6SshSessionCoreAuth(XL6SshSessionCore* self, double timer, uint32* decision)
{
    *decision = XSSH_AUTH_GUARD_DISCONNECT;
    if (self->state->WritePending || self->state->ReadPending) return XSSH_ERROR_STATE;
    xsshauthsession* auth = xrtSshSessionCoreAuth(self->state);
    if (!auth) return XSSH_ERROR_STATE;
    xsshauthguarddecision result = XSSH_AUTH_GUARD_DISCONNECT;
    int code = xrtSshAuthSessionCheck(auth, timer, &result);
    *decision = result;
    return code;
}

int xl6SshSessionCoreAuthConst(XL6SshSessionCore* self, xsshauthguard* budget)
{
    *budget = (xsshauthguard){0};
    const xsshauthsession* auth = xrtSshSessionCoreAuthConst(self->state);
    return auth ? xrtSshAuthSessionBudget(auth, budget) : XSSH_ERROR_STATE;
}

uint32 xl6SshSessionCoreAuthEvent(XL6SshSessionCore* self)
{
    const xsshauthsession* auth = xrtSshSessionCoreAuthConst(self->state);
    return auth ? xrtSshAuthSessionEvent(auth) : XSSH_AUTH_SESSION_EVENT_NONE;
}

bool xl6SshSessionCoreConnectionConst(XL6SshSessionCore* self)
{
    const xsshconnectionsession* connection = xrtSshSessionCoreConnectionConst(self->state);
    return connection && xrtSshConnectionSessionActive(connection);
}

static bool sessionCanChange(XL6SshSessionCore* self)
{
    return self->route.ready && !self->state->WritePending && !self->state->ReadPending &&
           xrtSshSessionCoreConnection(self->state) == self->route.state;
}

int xl6SshSessionCoreConnection(XL6SshSessionCore* self, uint32* local)
{
    *local = 0;
    if (!sessionCanChange(self)) return XSSH_ERROR_STATE;
    return xl6SshConnectionOpen(&self->route, local);
}

int xl6SshSessionCoreAccept(XL6SshSessionCore* self, const XL6SshConnectionPacket* packet, uint32* local)
{
    *local = 0;
    if (!sessionCanChange(self)) return XSSH_ERROR_STATE;
    return xl6SshConnectionAccept(&self->route, packet, local);
}

int xl6SshSessionCoreConsume(XL6SshSessionCore* self, uint32 local, uint32 amount)
{
    if (!sessionCanChange(self)) return XSSH_ERROR_STATE;
    return xl6SshConnectionConsume(&self->route, local, amount);
}

int xl6SshSessionCoreRemove(XL6SshSessionCore* self, uint32 local)
{
    if (!sessionCanChange(self)) return XSSH_ERROR_STATE;
    return xl6SshConnectionRemove(&self->route, local);
}

int xl6SshSessionCoreDiscard(XL6SshSessionCore* self, uint32 local)
{
    if (!sessionCanChange(self)) return XSSH_ERROR_STATE;
    return xl6SshConnectionDiscard(&self->route, local);
}

int xl6SshSessionCoreReserve(XL6SshSessionCore* self, uint32 local, size_t capacity)
{
    if (!sessionCanChange(self)) return XSSH_ERROR_STATE;
    return xl6SshConnectionReserve(&self->route, local, capacity);
}

void xl6SshSessionCoreLookup(XL6SshSessionCore* self, uint32 local, bool* found, XL6SshChannelInfo* info)
{
    xl6SshConnectionLookup(&self->route, local, found, info);
}

size_t xl6SshSessionCoreReplyCount(XL6SshSessionCore* self)
{
    return xl6SshConnectionReplyCount(&self->route);
}

size_t xl6SshSessionCoreCount(XL6SshSessionCore* self)
{
    return xl6SshConnectionCount(&self->route);
}

static int sessionPrepare(XL6SshSessionCore* self, XL6SshTransportCore* core, xbytesview payload,
                          double timer, int64 local, uint64 token, uint32* kind)
{
    xsshchannelcore* channel;
    xsshreplyqueue* queue;
    int code = xl6SshConnectionTargets(&self->route, payload, local, &channel, &queue);
    if (code != XSSH_OK) return code;
    xsshsessionpacketkind pending = XSSH_SESSION_PACKET_NONE;
    code = xrtSshSessionCoreWritePrepare(self->state, &core->value, payload, channel, queue, token, timer, &pending);
    if (code == XSSH_OK) *kind = pending;
    return code;
}

int xl6SshSessionCoreWritePrepare(XL6SshSessionCore* self, XL6SshTransportCore* core,
    const void* input, size_t length, const XL6SshRange* range, double timer, int64 local, uint64 token, uint32* kind)
{
    *kind = XSSH_SESSION_PACKET_NONE;
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    if (!self->route.ready || self->state->Failed || self->state->WritePending || self->state->ReadPending)
        return XSSH_ERROR_STATE;
    if (!payload.Size) return XSSH_ERROR_ARGUMENT;
    if (payload.Size > core->value.Codec.MaxPacketSize) return XSSH_ERROR_SPACE;
    self->staged = xrtMalloc(payload.Size);
    if (!self->staged) return XSSH_ERROR_SPACE;
    self->used = payload.Size;
    memcpy(self->staged, payload.Data, payload.Size);
    payload.Data = self->staged;
    int code = sessionPrepare(self, core, payload, timer, local, token, kind);
    if (code != XSSH_OK) releaseWrite(self);
    return code;
}

/* WriteBind validates the identity of the prepared span. Once bound, the
 * core checks only the ordinal and packet kind on commit or cancellation. */
static int sessionBind(XL6SshSessionCore* self, XL6SshTransportCore* core,
                       void* wire, size_t capacity, double timer, size_t* size)
{
    xbytesview payload = self->state->WritePayload;
    size_t written = 0;
    int code = xl6SshTransportCoreWritePrepare(core, wire, capacity, payload, timer, 0, &written);
    if (code != XSSH_OK) return code;
    code = xrtSshSessionCoreWriteBind(self->state, &core->value, payload);
    if (code != XSSH_OK) {
        if (xrtSshTransportCoreWriteAbort(&core->value) != XSSH_OK) xl6SshSessionCoreFail(self);
        return code;
    }
    releaseWrite(self);
    *size = written;
    return XSSH_OK;
}

int xl6SshSessionCoreWriteBind(XL6SshSessionCore* self, XL6SshTransportCore* core,
    void* wire, size_t capacity, double timer, size_t* size)
{
    *size = 0;
    if (!self->staged || !self->state->WritePending || self->state->WriteBound) return XSSH_ERROR_STATE;
    return sessionBind(self, core, wire, capacity, timer, size);
}

int xl6SshSessionCoreWriteTogether(XL6SshSessionCore* self, XL6SshTransportCore* core,
    void* wire, size_t capacity, const void* input, size_t length, const XL6SshRange* range,
    double timer, int64 local, uint64 token, uint32* kind, size_t* size)
{
    *kind = XSSH_SESSION_PACKET_NONE;
    *size = 0;
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload) ||
        xrtMemRangesOverlap(wire, capacity, payload.Data, payload.Size)) return XSSH_ERROR_ARGUMENT;
    if (!self->route.ready || self->state->Failed || self->state->WritePending || self->state->ReadPending)
        return XSSH_ERROR_STATE;
    int code = sessionPrepare(self, core, payload, timer, local, token, kind);
    if (code != XSSH_OK) return code;
    code = sessionBind(self, core, wire, capacity, timer, size);
    if (code != XSSH_OK) {
        *kind = XSSH_SESSION_PACKET_NONE;
        if (xl6SshSessionCoreWriteAbort(self, core) != XSSH_OK) xl6SshSessionCoreFail(self);
    }
    return code;
}

int xl6SshSessionCoreWriteCommit(XL6SshSessionCore* self, XL6SshTransportCore* core, double timer)
{
    xsshconnectionsession* connection = &self->state->Connection;
    xsshchannel* opening = connection->WritePending == XSSH_CONNECTION_PACKET_CHANNEL_OPEN
        ? (xsshchannel*)connection->Channel : NULL;
    int code = xrtSshSessionCoreWriteCommit(self->state, &core->value, timer);
    if (code == XSSH_OK && opening) opening->UserData = &self->route;
    return code;
}

int xl6SshSessionCoreWriteAbort(XL6SshSessionCore* self, XL6SshTransportCore* core)
{
    int code = xrtSshSessionCoreWriteAbort(self->state, &core->value);
    if (code == XSSH_OK) releaseWrite(self);
    return code;
}

/* The packet owns no spans. The existing transport and auth readers can
 * decode Payload against the same input, including its original offset. */
int xl6SshSessionCoreReadPrepare(XL6SshSessionCore* self, XL6SshTransportCore* core,
    const void* input, size_t length, const XL6SshRange* range, double timer, XL6SshSessionPacket* packet)
{
    *packet = (XL6SshSessionPacket){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshsessionpacket value;
    int code = xrtSshSessionCoreReadPrepare(self->state, &core->value, payload,
        self->access.peer, sizeof(self->access.peer), NULL, timer, &value);
    if (code != XSSH_OK) return code;
    return xl6SshSessionProject(self, input, &value, packet);
}

int xl6SshSessionProject(XL6SshSessionCore* self, const void* input, const xsshsessionpacket* value,
    XL6SshSessionPacket* packet)
{
    int code;
    packet->Kind = value->Kind;
    packet->Number = value->Number;
    packet->Payload = xl6SshMessageRange(input, value->Payload.Data, value->Payload.Size);
    switch (value->Kind) {
    case XSSH_SESSION_PACKET_UNIMPLEMENTED:
        packet->UnimplementedSequence = value->Message.UnimplementedSequence;
        break;
    case XSSH_SESSION_PACKET_KEX:
        packet->Kex = value->Message.Kex;
        break;
    case XSSH_SESSION_PACKET_AUTH:
        packet->Auth = value->Message.Auth;
        self->state->Auth.Request = (xsshauthrequest){0};
        self->state->Auth.Failure = (xsshauthfailure){0};
        self->state->Auth.Banner = (xsshauthbanner){0};
        self->state->Auth.Method = (xbytesview){0};
        break;
    case XSSH_SESSION_PACKET_CONNECTION:
        code = xl6SshConnectionProject(&self->route, input, &value->Message.Connection, &packet->Connection);
        if (code != XSSH_OK) {
            *packet = (XL6SshSessionPacket){0};
            xl6SshSessionCoreFail(self);
            return code;
        }
        break;
    default:
        break;
    }
    return XSSH_OK;
}

int xl6SshSessionCoreReadCommit(XL6SshSessionCore* self, XL6SshTransportCore* core, double timer)
{
    return xrtSshSessionCoreReadCommit(self->state, &core->value, timer);
}

int xl6SshSessionCoreReadAbort(XL6SshSessionCore* self)
{
    return xrtSshSessionCoreReadAbort(self->state);
}

static bool destroySessionCore(void* raw)
{
    xl6SshSessionCoreDrop(raw);
    return true;
}

static bool beginSessionCore(void* raw, void* scope)
{
    XL6SshSessionCore* session = raw;
    if (session->active) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    session->active = true;
    *(XL6SshSessionCore**)scope = session;
    return true;
}

static bool endSessionCore(void* scope)
{
    (*(XL6SshSessionCore**)scope)->active = false;
    return true;
}

static bool busySessionCore(const void* raw)
{
    return ((const XL6SshSessionCore*)raw)->active;
}

/* Block reentry. A close request defers physical release until the callback unwinds. */
const XL6_ForeignViewDescriptorV1 xl6SshSessionCorePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.session.core", .watchAlignment = 1,
    .callBytes = sizeof(XL6SshSessionScope), .callAlignment = _Alignof(XL6SshSessionScope),
    .CallBegin = beginSessionCore, .CallEnd = endSessionCore, .Busy = busySessionCore,
    .Destroy = destroySessionCore, .DestroyUnadopted = destroySessionCore,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};
