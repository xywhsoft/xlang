#include "xlang_xssh_kex_exchange.h"

struct XL6SshKexExchange {
    xsshkexexchange value;
    XL6SshPool* pool;
    XL6SshKexRef access;
    uint8 host[2][sizeof(((XL6SshKexRef*)0)->peer)];
    unsigned slot;
    bool active;
};

int xl6SshKexExchangeWithPool(uint32 role, XL6SshPool* pool, XL6SshKexExchange** output)
{
    *output = NULL;
    XL6SshKexExchange* self = xrtCalloc(1, sizeof(*self));
    if (!self) return -1;
    xnetbufpool* native = pool ? xl6SshPoolAcquire(pool) : NULL;
    if (pool && !native) {
        xrtFree(self);
        return -1;
    }
    if (!xrtSshKexExchangeInit(&self->value, native, (xsshrole)role)) {
        xl6SshPoolDrop(pool);
        xrtFree(self);
        if (!xrtGetError()) xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    self->pool = pool;
    *output = self;
    return 0;
}

int xl6SshKexExchangeInit(uint32 role, XL6SshKexExchange** output)
{
    return xl6SshKexExchangeWithPool(role, NULL, output);
}

void xl6SshKexExchangeClear(XL6SshKexExchange* self)
{
    xrtSshKexExchangeClear(&self->value);
    xl6SshPoolDrop(self->pool);
    self->pool = NULL;
}

void xl6SshKexExchangeDrop(XL6SshKexExchange* self)
{
    if (!self) return;
    xl6SshKexExchangeClear(self);
    xrtFree(self);
}

void xl6SshKexExchangeFail(XL6SshKexExchange* self)
{
    xrtSshKexExchangeFail(&self->value);
}

uint32 xl6SshKexExchangePhase(XL6SshKexExchange* self)
{
    return self->value.Phase;
}

uint32 xl6SshKexExchangePending(XL6SshKexExchange* self)
{
    return self->value.Pending;
}

int xl6SshKexExchangeVersionPrepare(XL6SshKexExchange* self, XL6SshTransportCore* core,
                                    uint32 direction, xstrview version)
{
    return xrtSshKexExchangeVersionPrepare(&self->value, &core->value, (xsshtransportdirection)direction, version);
}

int xl6SshKexExchangeKexInitPrepare(XL6SshKexExchange* self, XL6SshTransportCore* core,
                                    uint32 direction, const void* input, size_t size, const XL6SshRange* range)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(input, size, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshKexExchangeKexInitPrepare(&self->value, &core->value, (xsshtransportdirection)direction, payload);
}

int xl6SshKexExchangeVersionCommit(XL6SshKexExchange* self, XL6SshTransportCore* core)
{
    return xrtSshKexExchangeVersionCommit(&self->value, &core->value);
}

int xl6SshKexExchangeVersionAbort(XL6SshKexExchange* self, XL6SshTransportCore* core)
{
    return xrtSshKexExchangeVersionAbort(&self->value, &core->value);
}

int xl6SshKexExchangeKexInitCommit(XL6SshKexExchange* self, XL6SshTransportCore* core)
{
    return xrtSshKexExchangeKexInitCommit(&self->value, &core->value);
}

int xl6SshKexExchangeKexInitAbort(XL6SshKexExchange* self, XL6SshTransportCore* core)
{
    return xrtSshKexExchangeKexInitAbort(&self->value, &core->value);
}

bool xl6SshKexExchangeReady(XL6SshKexExchange* self, XL6SshTransportCore* core)
{
    return xrtSshKexExchangeReady(&self->value, &core->value);
}

int xl6SshKexExchangeComplete(XL6SshKexExchange* self, XL6SshTransportCore* core)
{
    return xrtSshKexExchangeComplete(&self->value, &core->value);
}

int xl6SshKexExchangeTranscriptSize(XL6SshKexExchange* self, size_t* required)
{
    xsshkextranscript record;
    *required = 0;
    int status = xrtSshKexExchangeTranscript(&self->value, &record);
    if (status != XSSH_OK) return status;
    return xrtSshKexTranscriptMeasure(&record, required);
}

int xl6SshKexExchangeTranscript(XL6SshKexExchange* self, void* data, size_t length, size_t size,
                                XL6SshKexTranscript* result, size_t* next)
{
    xsshkextranscript record;
    *result = (XL6SshKexTranscript){0};
    *next = size;
    int status = xrtSshKexExchangeTranscript(&self->value, &record);
    if (status != XSSH_OK) return status;
    return xl6SshKexTranscriptWrite(data, length, record.ClientVersion, record.ServerVersion,
                                    record.ClientKexInit, record.ServerKexInit, size, result, next);
}

/* XRT retains a borrow of the server public blob for the current generation.
 * Keep the last accepted blob untouched until a new begin succeeds. */
static int exchangeBegin(XL6SshKexExchange* self, XL6SshTransportCore* core,
                         xbytesview host, const xbytesview* secret)
{
    const unsigned next = self->slot ^ 1u;
    if (host.Size > sizeof(self->host[next])) return XSSH_ERROR_ARGUMENT;
    if (host.Size) {
        memcpy(self->host[next], host.Data, host.Size);
        host.Data = self->host[next];
    }
    int status = secret ? xrtSshKexExchangeBeginWithPrivate(&self->value, &core->value, host, *secret)
                        : xrtSshKexExchangeBegin(&self->value, &core->value, host);
    if (status == XSSH_OK) self->slot = next;
    return status;
}

int xl6SshKexExchangeBegin(XL6SshKexExchange* self, XL6SshTransportCore* core, xbytesview host)
{
    return exchangeBegin(self, core, host, NULL);
}

int xl6SshKexExchangeBeginWithPrivate(XL6SshKexExchange* self, XL6SshTransportCore* core,
                                      xbytesview host, const void* data, size_t size)
{
    if (size != XSSH_CURVE25519_PRIVATE_SIZE) return XSSH_ERROR_ARGUMENT;
    xbytesview key = {data, size};
    return exchangeBegin(self, core, host, &key);
}

bool xl6SshKexExchangeSession(XL6SshKexExchange* self, XL6SshKexVisit visit, void* context)
{
    xsshkexsession* state = xrtSshKexExchangeSession(&self->value);
    if (!state || !visit) return false;
    /* Peer storage must remain valid after the callback returns. */
    self->access.view = state;
    self->access.writable = state;
    bool ok = visit(&self->access, context);
    self->access.writable = NULL;
    self->access.view = NULL;
    return ok;
}

bool xl6SshKexExchangeSessionConst(XL6SshKexExchange* self, XL6SshKexInspect inspect, void* context)
{
    const xsshkexsession* state = xrtSshKexExchangeSessionConst(&self->value);
    if (!state || !inspect) return false;
    XL6SshKexView view = {.view = state};
    return inspect(&view, context);
}

static bool destroyKexExchange(void* raw)
{
    xl6SshKexExchangeDrop(raw);
    return true;
}

static bool beginKexExchange(void* raw, void* scope)
{
    XL6SshKexExchange* exchange = raw;
    if (exchange->active) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    exchange->active = true;
    *(XL6SshKexExchange**)scope = exchange;
    return true;
}

static bool endKexExchange(void* scope)
{
    (*(XL6SshKexExchange**)scope)->active = false;
    return true;
}

static bool busyKexExchange(const void* raw)
{
    return ((const XL6SshKexExchange*)raw)->active;
}

/* Block reentry. A close request defers physical release until the callback unwinds. */
const XL6_ForeignViewDescriptorV1 xl6SshKexExchangePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.kex.exchange", .watchAlignment = 1,
    .callBytes = sizeof(XL6SshExchangeScope), .callAlignment = _Alignof(XL6SshExchangeScope),
    .CallBegin = beginKexExchange, .CallEnd = endKexExchange, .Busy = busyKexExchange,
    .Destroy = destroyKexExchange, .DestroyUnadopted = destroyKexExchange,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};
