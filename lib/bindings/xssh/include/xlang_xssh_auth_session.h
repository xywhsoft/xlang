#ifndef XLANG_XSSH_AUTH_SESSION_H
#define XLANG_XSSH_AUTH_SESSION_H

#include "xlang_xssh_auth.h"
#include "xlang_xssh_transport_core.h"

/* Only one incoming packet can be pending. Store offsets into the caller's
 * buffer, never a pointer or a second copy of the authentication data. */
typedef struct XL6SshAuthSession {
    xsshauthsession value;
    union {
        XL6SshAuthRequest request;
        XL6SshAuthFailure failure;
        XL6SshAuthBanner banner;
        XL6SshRange method;
    } fields;
} XL6SshAuthSession;

extern const XL6_ForeignViewDescriptorV1 xl6SshAuthSessionPolicy;
int xl6SshAuthSessionInit(uint32 role, XL6SshAuthSession** output);
void xl6SshAuthSessionDrop(XL6SshAuthSession* self);
void xl6SshAuthSessionClear(XL6SshAuthSession* self);
int xl6SshAuthSessionReadPrepare(XL6SshAuthSession* self, XL6SshTransportCore* core,
    const void* data, size_t length, const XL6SshRange* range, double timer, uint32* packet);

static inline int xl6SshAuthSessionBegin(XL6SshAuthSession* self, XL6SshTransportCore* core,
    const xsshauthguardpolicy* policy, double timer)
{
    return xrtSshAuthSessionBegin(&self->value, &core->value, policy, timer);
}

static inline int xl6SshAuthSessionBeginDefault(XL6SshAuthSession* self, XL6SshTransportCore* core, double timer)
{
    return xl6SshAuthSessionBegin(self, core, NULL, timer);
}

static inline uint32 xl6SshAuthSessionEvent(XL6SshAuthSession* self)
{
    return xrtSshAuthSessionEvent(&self->value);
}

static inline int xl6SshAuthSessionBudget(XL6SshAuthSession* self, xsshauthguard* budget)
{
    *budget = (xsshauthguard){0};
    return xrtSshAuthSessionBudget(&self->value, budget);
}

static inline int xl6SshAuthSessionCheck(XL6SshAuthSession* self, double timer, uint32* decision)
{
    xsshauthguarddecision result = XSSH_AUTH_GUARD_DISCONNECT;
    int status = xrtSshAuthSessionCheck(&self->value, timer, &result);
    *decision = result;
    return status;
}

static inline int xl6SshAuthSessionWritePrepare(XL6SshAuthSession* self, XL6SshTransportCore* core,
    const void* data, size_t length, const XL6SshRange* range, double timer)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(data, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshAuthSessionWritePrepare(&self->value, &core->value, payload, timer);
}

static inline int xl6SshAuthSessionWritePrepareAll(XL6SshAuthSession* self, XL6SshTransportCore* core,
    const void* data, size_t length, double timer)
{
    return xl6SshAuthSessionWritePrepare(self, core, data, length, NULL, timer);
}

static inline int xl6SshAuthSessionReadPrepareAll(XL6SshAuthSession* self, XL6SshTransportCore* core,
    const void* data, size_t length, double timer, uint32* packet)
{
    return xl6SshAuthSessionReadPrepare(self, core, data, length, NULL, timer, packet);
}

static inline int xl6SshAuthSessionRequest(XL6SshAuthSession* self, XL6SshAuthRequest* result)
{
    *result = (XL6SshAuthRequest){0};
    if (self->value.ReadPending != XSSH_AUTH_SESSION_PACKET_REQUEST) return XSSH_ERROR_STATE;
    *result = self->fields.request;
    return XSSH_OK;
}

static inline int xl6SshAuthSessionFailure(XL6SshAuthSession* self, XL6SshAuthFailure* result)
{
    *result = (XL6SshAuthFailure){0};
    if (self->value.ReadPending != XSSH_AUTH_SESSION_PACKET_FAILURE) return XSSH_ERROR_STATE;
    *result = self->fields.failure;
    return XSSH_OK;
}

static inline int xl6SshAuthSessionBanner(XL6SshAuthSession* self, XL6SshAuthBanner* result)
{
    *result = (XL6SshAuthBanner){0};
    if (self->value.ReadPending != XSSH_AUTH_SESSION_PACKET_BANNER) return XSSH_ERROR_STATE;
    *result = self->fields.banner;
    return XSSH_OK;
}

static inline int xl6SshAuthSessionMethod(XL6SshAuthSession* self, XL6SshRange* result)
{
    *result = (XL6SshRange){0};
    if (self->value.ReadPending != XSSH_AUTH_SESSION_PACKET_METHOD) return XSSH_ERROR_STATE;
    *result = self->fields.method;
    return XSSH_OK;
}

static inline int xl6SshAuthSessionWriteCommit(XL6SshAuthSession* self, XL6SshTransportCore* core)
{
    return xrtSshAuthSessionWriteCommit(&self->value, &core->value);
}

static inline int xl6SshAuthSessionReadCommit(XL6SshAuthSession* self, XL6SshTransportCore* core)
{
    return xrtSshAuthSessionReadCommit(&self->value, &core->value);
}

static inline int xl6SshAuthSessionWriteAbort(XL6SshAuthSession* self)
{
    return xrtSshAuthSessionWriteAbort(&self->value);
}

static inline int xl6SshAuthSessionReadAbort(XL6SshAuthSession* self)
{
    return xrtSshAuthSessionReadAbort(&self->value);
}

static inline void xl6SshAuthSessionFail(XL6SshAuthSession* self)
{
    xrtSshAuthSessionFail(&self->value);
}

static inline bool xl6SshAuthSessionComplete(XL6SshAuthSession* self, XL6SshTransportCore* core)
{
    return xrtSshAuthSessionComplete(&self->value, &core->value);
}

static inline uint32 xl6SshAuthSessionPhase(XL6SshAuthSession* self)
{
    return self->value.Phase;
}

static inline uint32 xl6SshAuthSessionReadPending(XL6SshAuthSession* self)
{
    return self->value.ReadPending;
}

static inline uint32 xl6SshAuthSessionWritePending(XL6SshAuthSession* self)
{
    return self->value.WritePending;
}

#endif
