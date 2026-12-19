#ifndef XLANG_XSSH_KEX_SESSION_H
#define XLANG_XSSH_KEX_SESSION_H

#include "xlang_xssh_kex_method.h"
#include "xlang_xssh_transport_core.h"

/* Session borrows both the transcript and the peer's public key across calls.
 * Keep two slots so a rejected rekey cannot invalidate the previous views. */
typedef struct XL6SshKexSession {
    xsshkexsession value;
    uint8* backing;
    uint8 local[2][768];
    /* Two SSH strings. The pinned method accepts only ssh-ed25519. */
    uint8 peer[8 + sizeof(XSSH_HOSTKEY_ED25519) - 1 + XSSH_ED25519_PUBLIC_SIZE];
} XL6SshKexSession;

extern const XL6_ForeignViewDescriptorV1 xl6SshKexSessionPolicy;
int xl6SshKexSessionInit(uint32 role, XL6SshKexSession** output);
void xl6SshKexSessionClear(XL6SshKexSession* self);
void xl6SshKexSessionDrop(XL6SshKexSession* self);
int xl6SshKexSessionBegin(XL6SshKexSession* self, XL6SshTransportCore* core,
    xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si, xbytesview host);
int xl6SshKexSessionBeginWithPrivate(XL6SshKexSession* self, XL6SshTransportCore* core,
    xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si, xbytesview host, const void* key, size_t length);
int xl6SshKexSessionReadPrepare(XL6SshKexSession* self, XL6SshTransportCore* core,
    const void* data, size_t length, const XL6SshRange* range, size_t* required);

static inline int xl6SshKexSessionReadPrepareAll(XL6SshKexSession* self, XL6SshTransportCore* core,
    const void* data, size_t length, size_t* required)
{
    return xl6SshKexSessionReadPrepare(self, core, data, length, NULL, required);
}

static inline uint32 xl6SshKexSessionEvent(XL6SshKexSession* self)
{
    return xrtSshKexSessionEvent(&self->value);
}

static inline int xl6SshKexSessionNegotiation(XL6SshKexSession* self, XL6SshKexSelection* result)
{
    *result = (XL6SshKexSelection){0};
    xsshkexnegotiation value;
    int code = xrtSshKexSessionNegotiation(&self->value, &value);
    if (code != XSSH_OK) return code;
    const void* client = self->value.Transcript.ClientKexInit.Data;
    if (value.KexAlgorithm.Size)
        result->KexAlgorithm = xl6SshMessageRange(client, value.KexAlgorithm.Data, value.KexAlgorithm.Size);
    if (value.ServerHostKeyAlgorithm.Size)
        result->ServerHostKeyAlgorithm = xl6SshMessageRange(client, value.ServerHostKeyAlgorithm.Data, value.ServerHostKeyAlgorithm.Size);
    if (value.CipherClientToServer.Size)
        result->CipherClientToServer = xl6SshMessageRange(client, value.CipherClientToServer.Data, value.CipherClientToServer.Size);
    if (value.CipherServerToClient.Size)
        result->CipherServerToClient = xl6SshMessageRange(client, value.CipherServerToClient.Data, value.CipherServerToClient.Size);
    if (value.MacClientToServer.Size)
        result->MacClientToServer = xl6SshMessageRange(client, value.MacClientToServer.Data, value.MacClientToServer.Size);
    if (value.MacServerToClient.Size)
        result->MacServerToClient = xl6SshMessageRange(client, value.MacServerToClient.Data, value.MacServerToClient.Size);
    if (value.CompressionClientToServer.Size)
        result->CompressionClientToServer = xl6SshMessageRange(client, value.CompressionClientToServer.Data, value.CompressionClientToServer.Size);
    if (value.CompressionServerToClient.Size)
        result->CompressionServerToClient = xl6SshMessageRange(client, value.CompressionServerToClient.Data, value.CompressionServerToClient.Size);
    return XSSH_OK;
}

static inline int xl6SshKexSessionCopy(int code, const xbytesview* view, void* data, size_t length, size_t* required)
{
    *required = 0;
    if (code != XSSH_OK) return code;
    *required = view->Size;
    if (length < view->Size) return XSSH_ERROR_SPACE;
    if (view->Size) memcpy(data, view->Data, view->Size);
    return XSSH_OK;
}

static inline int xl6SshKexSessionExchangeHash(XL6SshKexSession* self, void* data, size_t length, size_t* required)
{
    xbytesview view;
    int code = xrtSshKexSessionExchangeHash(&self->value, &view);
    return xl6SshKexSessionCopy(code, &view, data, length, required);
}

static inline int xl6SshKexSessionId(XL6SshKexSession* self, void* data, size_t length, size_t* required)
{
    xbytesview view;
    int code = xrtSshKexSessionId(&self->value, &view);
    return xl6SshKexSessionCopy(code, &view, data, length, required);
}

static inline int xl6SshKexSessionHostKey(XL6SshKexSession* self, void* data, size_t length, size_t* required)
{
    xbytesview view;
    int code = xrtSshKexSessionHostKey(&self->value, &view);
    return xl6SshKexSessionCopy(code, &view, data, length, required);
}

static inline int xl6SshKexSessionHostKeyAccept(XL6SshKexSession* self)
{
    return xrtSshKexSessionHostKeyAccept(&self->value);
}

static inline int xl6SshKexSessionReadAbort(XL6SshKexSession* self)
{
    return xrtSshKexSessionReadAbort(&self->value);
}

static inline int xl6SshKexSessionWriteAbort(XL6SshKexSession* self)
{
    return xrtSshKexSessionWriteAbort(&self->value);
}

static inline void xl6SshKexSessionFail(XL6SshKexSession* self)
{
    xrtSshKexSessionFail(&self->value);
}

static inline int xl6SshKexSessionEcdhInitPrepare(XL6SshKexSession* self,
    void* data, size_t length, size_t size, size_t* next)
{
    xsshwriter writer = {data, length, size};
    int code = xrtSshKexSessionEcdhInitPrepare(&self->value, &writer);
    *next = writer.Size;
    return code;
}

static inline int xl6SshKexSessionStatus(int code, xerror* prior)
{
    const xerror* error = xrtGetError();
    if (prior) {
        xrtSetErrorTake(prior);
    } else if (error && ((code == XSSH_ERROR_PROTOCOL && xrtErrorKind(error) == XERR_PROTOCOL &&
                          xrtErrorFind(error, "xrt.crypto", XCRYPTO_ERROR_KEY_AGREEMENT) == error) ||
                         (code == XSSH_ERROR_AUTHENTICATION &&
                          ((xrtErrorKind(error) == XERR_PROTOCOL &&
                            xrtErrorFind(error, "xrt.crypto", XCRYPTO_ERROR_SIGNATURE) == error) ||
                           (xrtErrorKind(error) == XERR_VALUE &&
                            xrtErrorFind(error, "xrt.crypto", XCRYPTO_ERROR_KEY) == error))))) {
        xrtClearError();
    }
    return code;
}

static inline int xl6SshKexSessionEcdhReplyPrepare(XL6SshKexSession* self,
    void* data, size_t length, xbytesview signature, size_t size, size_t* next)
{
    xsshwriter writer = {data, length, size};
    xerror* prior = xrtTakeError();
    int code = xrtSshKexSessionEcdhReplyPrepare(&self->value, &writer, signature);
    *next = writer.Size;
    return xl6SshKexSessionStatus(code, prior);
}

static inline int xl6SshKexSessionNewKeysPrepare(XL6SshKexSession* self,
    void* data, size_t length, size_t size, size_t* next)
{
    xsshwriter writer = {data, length, size};
    int code = xrtSshKexSessionNewKeysPrepare(&self->value, &writer);
    *next = writer.Size;
    return code;
}

static inline int xl6SshKexSessionReadCommit(XL6SshKexSession* self, XL6SshTransportCore* core)
{
    return xrtSshKexSessionReadCommit(&self->value, &core->value);
}

static inline int xl6SshKexSessionWriteCommit(XL6SshKexSession* self, XL6SshTransportCore* core)
{
    return xrtSshKexSessionWriteCommit(&self->value, &core->value);
}

static inline int xl6SshKexSessionActivateWrite(XL6SshKexSession* self, XL6SshTransportCore* core, double timer)
{
    return xrtSshKexSessionActivateWrite(&self->value, &core->value, timer);
}

static inline int xl6SshKexSessionActivateRead(XL6SshKexSession* self, XL6SshTransportCore* core, double timer)
{
    return xrtSshKexSessionActivateRead(&self->value, &core->value, timer);
}

static inline bool xl6SshKexSessionComplete(XL6SshKexSession* self, XL6SshTransportCore* core)
{
    return xrtSshKexSessionComplete(&self->value, &core->value);
}

static inline uint32 xl6SshKexSessionPhase(XL6SshKexSession* self)
{
    return self->value.Phase;
}

static inline uint32 xl6SshKexSessionReadPending(XL6SshKexSession* self)
{
    return self->value.ReadPending;
}

static inline uint32 xl6SshKexSessionWritePending(XL6SshKexSession* self)
{
    return self->value.WritePending;
}

#endif
