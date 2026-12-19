#include "xlang_xssh_auth_session.h"

int xl6SshAuthSessionInit(uint32 role, XL6SshAuthSession** output)
{
    *output = NULL;
    XL6SshAuthSession* self = xrtCalloc(1, sizeof(*self));
    if (!self) return -1;
    if (!xrtSshAuthSessionInit(&self->value, (xsshrole)role)) {
        xrtFree(self);
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    *output = self;
    return 0;
}

void xl6SshAuthSessionClear(XL6SshAuthSession* self)
{
    xrtSshAuthSessionClear(&self->value);
    memset(&self->fields, 0, sizeof(self->fields));
}

void xl6SshAuthSessionDrop(XL6SshAuthSession* self)
{
    if (!self) return;
    xl6SshAuthSessionClear(self);
    xrtFree(self);
}

static bool destroyAuthSession(void* raw)
{
    xl6SshAuthSessionDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6SshAuthSessionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.auth.session", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyAuthSession, .DestroyUnadopted = destroyAuthSession
};

/* Consume the upstream view while the xlang argument is pinned. Commit,
 * cancellation and budget checks use ReadPending and the ordinal only. */
static int projectIncoming(XL6SshAuthSession* self, const void* data, xsshauthsessionpacket packet)
{
    int code;
    switch (packet) {
    case XSSH_AUTH_SESSION_PACKET_REQUEST: {
        xsshauthrequest value;
        code = xrtSshAuthSessionRequest(&self->value, &value);
        if (code != XSSH_OK) return code;
        self->fields.request.User = xl6SshMessageRange(data, value.User.Data, value.User.Size);
        self->fields.request.Service = xl6SshMessageRange(data, value.Service.Data, value.Service.Size);
        self->fields.request.Method = xl6SshMessageRange(data, value.Method.Data, value.Method.Size);
        self->fields.request.Fields = xl6SshMessageRange(data, value.Fields.Data, value.Fields.Size);
        break;
    }
    case XSSH_AUTH_SESSION_PACKET_FAILURE: {
        xsshauthfailure value;
        code = xrtSshAuthSessionFailure(&self->value, &value);
        if (code != XSSH_OK) return code;
        self->fields.failure.Methods = xl6SshMessageRange(data, value.Methods.Data, value.Methods.Size);
        self->fields.failure.PartialSuccess = value.PartialSuccess;
        break;
    }
    case XSSH_AUTH_SESSION_PACKET_BANNER: {
        xsshauthbanner value;
        code = xrtSshAuthSessionBanner(&self->value, &value);
        if (code != XSSH_OK) return code;
        self->fields.banner.Message = xl6SshMessageRange(data, value.Message.Data, value.Message.Size);
        self->fields.banner.Language = xl6SshMessageRange(data, value.Language.Data, value.Language.Size);
        break;
    }
    case XSSH_AUTH_SESSION_PACKET_METHOD: {
        xbytesview value;
        code = xrtSshAuthSessionMethod(&self->value, &value);
        if (code != XSSH_OK) return code;
        self->fields.method = xl6SshMessageRange(data, value.Data, value.Size);
        break;
    }
    default:
        break;
    }
    return XSSH_OK;
}

int xl6SshAuthSessionReadPrepare(XL6SshAuthSession* self, XL6SshTransportCore* core,
    const void* data, size_t length, const XL6SshRange* range, double timer, uint32* packet)
{
    xbytesview payload;
    xsshauthsessionpacket kind;
    *packet = XSSH_AUTH_SESSION_PACKET_NONE;
    if (!xl6SshMessagePayload(data, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshAuthSessionReadPrepare(&self->value, &core->value, payload, timer, &kind);
    if (code != XSSH_OK) return code;
    code = projectIncoming(self, data, kind);
    self->value.Request = (xsshauthrequest){0};
    self->value.Failure = (xsshauthfailure){0};
    self->value.Banner = (xsshauthbanner){0};
    self->value.Method = (xbytesview){0};
    if (code != XSSH_OK) {
        xrtSshAuthSessionFail(&self->value);
        return code;
    }
    *packet = kind;
    return XSSH_OK;
}
