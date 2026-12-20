#include "xlang_xoauth2_transport.h"
#include <xl_foreign_net.h>
#include <string.h>

/* The view is allocated before starting a transport. A failing view factory
 * can therefore roll back without waiting for a network engine to retire. */
struct XL6Xoauth2Transport {
    xoauth2httpxrt* http;
    xnetengine* borrowed;
    bool active;
    bool cleanupOnly;
};

void xl6Xoauth2TransportPending(int64 timeoutMs, bool* complete, size_t* pending)
{
    *pending = 0;
    *complete = xoauth2HttpXrtCleanupPending(timeoutMs, pending);
}

int xl6Xoauth2NewTransport(XL6Xoauth2Transport** out)
{
    *out = xrtCalloc(1, sizeof(XL6Xoauth2Transport));
    return *out ? 0 : -1;
}

void xl6Xoauth2RollbackTransport(XL6Xoauth2Transport* self)
{
    xrtFree(self);
}

static bool releaseEngine(XL6Xoauth2Transport* self)
{
    if (!self->borrowed) return true;
    if (!xrtNetEngineUnpin(self->borrowed)) return false;
    self->borrowed = NULL;
    return true;
}

bool xl6Xoauth2TransportCleanup(XL6Xoauth2Transport* self)
{
    self->active = false;
    self->cleanupOnly = true;
    if (self->http && !xoauth2HttpXrtCleanup(self->http)) return false;
    if (!releaseEngine(self)) return false;
    self->cleanupOnly = false;
    return true;
}

void xl6Xoauth2TransportUnit(XL6Xoauth2Transport* self)
{
    if (!self->http) return;
    self->active = false;
    /* Unit cannot confirm retirement. Require checked cleanup before reuse. */
    self->cleanupOnly = true;
    xoauth2HttpXrtUnit(self->http);
    if (self->borrowed) (void)releaseEngine(self);
}

bool xl6Xoauth2TransportDestroy(XL6Xoauth2Transport* self)
{
    if (!xl6Xoauth2TransportCleanup(self)) return false;
    if (self->http) xoauth2HttpXrtDestroy(self->http);
    self->http = NULL;
    return true;
}

static bool dropTransport(void* raw)
{
    if (!xl6Xoauth2TransportDestroy(raw)) return false;
    xrtFree(raw);
    return true;
}

static bool traceTransport(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6Xoauth2Transport* self = raw;
    return !self->borrowed || visit(xrtNetEngineOwnership(self->borrowed), context);
}

const XL6_ForeignViewDescriptorV1 xl6Xoauth2TransportPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xoauth2.transport",
    .watchAlignment = 1,
    .callAlignment = 1,
    .TraceRaw = traceTransport,
    .Destroy = dropTransport
};

static bool pinEngine(xnetengine* engine, const struct xtlsclientconfig* tls, void* data)
{
    XL6Xoauth2Transport* self = data;
    (void)tls;
    if (xrtNetEngineCurrent(engine)) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    if (!xrtNetEnginePin(engine)) return false;
    self->borrowed = engine;
    return true;
}

static bool configureTransport(XL6Xoauth2Transport* self, xvalue* engine,
                               const char* caPem, int64 timeoutMs, bool create)
{
    if (self->active || self->cleanupOnly || self->borrowed || (self->http != NULL) == create) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    if (engine && !xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")),
                                             NULL, pinEngine, self)) {
        (void)releaseEngine(self);
        return false;
    }
    if (create) {
        self->http = xoauth2HttpXrtCreate(self->borrowed, caPem, timeoutMs);
        self->active = self->http != NULL;
    } else {
        self->active = xoauth2HttpXrtInit(self->http, self->borrowed, caPem, timeoutMs);
        self->cleanupOnly = !self->active;
    }
    if (!self->active) {
        xerror* failure = xrtTakeError();
        (void)releaseEngine(self);
        if (failure) xrtSetErrorTake(failure);
    }
    return self->active;
}

bool xl6Xoauth2TransportCreate(XL6Xoauth2Transport* self, const char* caPem, int64 timeoutMs)
{
    return configureTransport(self, NULL, caPem, timeoutMs, true);
}

bool xl6Xoauth2TransportCreateOn(XL6Xoauth2Transport* self, xvalue* engine, const char* caPem, int64 timeoutMs)
{
    return configureTransport(self, engine, caPem, timeoutMs, true);
}

bool xl6Xoauth2TransportInit(XL6Xoauth2Transport* self, const char* caPem, int64 timeoutMs)
{
    return configureTransport(self, NULL, caPem, timeoutMs, false);
}

bool xl6Xoauth2TransportInitOn(XL6Xoauth2Transport* self, xvalue* engine, const char* caPem, int64 timeoutMs)
{
    return configureTransport(self, engine, caPem, timeoutMs, false);
}

int xl6Xoauth2TransportRequest(XL6Xoauth2Transport* self, const XL6Xoauth2Request* request,
                               char** body, size_t* length, int* status)
{
    *body = NULL;
    *length = 0;
    *status = 0;
    if (!self->active || (self->borrowed && xrtNetEngineCurrent(self->borrowed))) {
        xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    if (!xoauth2HttpXrt(request->method, request->url, request->body, request->authorization,
                        body, status, self->http)) return -1;
    if (*body) *length = strlen(*body);
    return 0;
}
