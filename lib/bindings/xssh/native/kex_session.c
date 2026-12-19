#include "xlang_xssh_kex_session.h"

/* Only the owning class exposes init, begin, clear and drop. The access
 * record is the first member so those methods can recover the allocation. */
typedef struct XL6SshKexOwner {
    XL6SshKexSession access;
    xsshkexsession value;
    uint8* backing;
    uint8 local[2][768];
} XL6SshKexOwner;

int xl6SshKexSessionInit(uint32 role, XL6SshKexSession** output)
{
    *output = NULL;
    XL6SshKexOwner* self = xrtCalloc(1, sizeof(*self));
    if (!self) return -1;
    if (!xrtSshKexSessionInit(&self->value, (xsshrole)role)) {
        xrtFree(self);
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    self->access.view = &self->value;
    self->access.writable = &self->value;
    *output = &self->access;
    return 0;
}

static void releaseTranscript(XL6SshKexOwner* self, uint8* data)
{
    if (data && data != self->local[0] && data != self->local[1]) xrtFree(data);
}

void xl6SshKexSessionClear(XL6SshKexSession* access)
{
    XL6SshKexOwner* self = (XL6SshKexOwner*)access;
    xrtSshKexSessionClear(&self->value);
    releaseTranscript(self, self->backing);
    self->backing = NULL;
}

void xl6SshKexSessionDrop(XL6SshKexSession* self)
{
    if (!self) return;
    xl6SshKexSessionClear(self);
    xrtFree(self);
}

static bool destroyKexSession(void* raw)
{
    xl6SshKexSessionDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6SshKexSessionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.kex.session", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyKexSession, .DestroyUnadopted = destroyKexSession
};

/* TransportCore arguments already enter their declared call scope before dispatch. */
static int beginSession(XL6SshKexSession* access, XL6SshTransportCore* core,
    xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si, xbytesview host, const xbytesview* key)
{
    XL6SshKexOwner* self = (XL6SshKexOwner*)access;
    xsshkextranscript original = {cv, sv, ci, si}, packed;
    size_t size;
    int code = xrtSshKexTranscriptMeasure(&original, &size);
    if (code != XSSH_OK) return code;
    if (host.Size > SIZE_MAX - size) return XSSH_ERROR_OVERFLOW;
    const size_t total = size + host.Size;
    uint8* next = total <= sizeof(self->local[0]) ?
        self->local[self->backing == self->local[0]] : xrtMalloc(total);
    if (!next) return XSSH_ERROR_SPACE;
    xsshwriter writer = {next, size, 0};
    code = xrtSshKexTranscriptWrite(&writer, &original, &packed);
    if (code == XSSH_OK) {
        if (host.Size) {
            memcpy(next + size, host.Data, host.Size);
            host.Data = next + size;
        }
        code = key ? xrtSshKexSessionBeginWithPrivate(&self->value, &core->value, &packed, host, *key)
                   : xrtSshKexSessionBegin(&self->value, &core->value, &packed, host);
    }
    if (code == XSSH_OK) {
        releaseTranscript(self, self->backing);
        self->backing = next;
    } else {
        releaseTranscript(self, next);
    }
    return code;
}

int xl6SshKexSessionBegin(XL6SshKexSession* self, XL6SshTransportCore* core,
    xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si, xbytesview host)
{
    return beginSession(self, core, cv, sv, ci, si, host, NULL);
}

int xl6SshKexSessionBeginWithPrivate(XL6SshKexSession* self, XL6SshTransportCore* core,
    xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si, xbytesview host, const void* key, size_t length)
{
    if (length != XSSH_CURVE25519_PRIVATE_SIZE) return XSSH_ERROR_ARGUMENT;
    xbytesview secret = {key, length};
    return beginSession(self, core, cv, sv, ci, si, host, &secret);
}

int xl6SshKexSessionReadPrepare(XL6SshKexSession* self, XL6SshTransportCore* core,
    const void* data, size_t length, const XL6SshRange* range, size_t* required)
{
    xbytesview payload;
    *required = 0;
    if (!xl6SshMessagePayload(data, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xerror* prior = xrtTakeError();
    int code = xrtSshKexSessionReadPrepare(self->writable, &core->value, payload,
                                           self->peer, sizeof(self->peer), required);
    return xl6SshKexSessionStatus(code, prior);
}
