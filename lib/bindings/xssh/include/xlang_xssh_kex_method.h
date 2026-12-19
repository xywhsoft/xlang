#ifndef XLANG_XSSH_KEX_METHOD_H
#define XLANG_XSSH_KEX_METHOD_H

#include "xlang_xssh_messages.h"

typedef struct XL6SshEcdhInit {
    XL6SshRange ClientPublic;
} XL6SshEcdhInit;

typedef struct XL6SshEcdhReply {
    XL6SshRange ServerHostKey;
    XL6SshRange ServerPublic;
    XL6SshRange Signature;
} XL6SshEcdhReply;

typedef struct XL6SshKexTranscript {
    XL6SshRange ClientVersion;
    XL6SshRange ServerVersion;
    XL6SshRange ClientKexInit;
    XL6SshRange ServerKexInit;
} XL6SshKexTranscript;

static inline int xl6SshEcdhInitWrite(void* output, size_t capacity, xbytesview clientPublic,
                                      size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshEcdhInitWrite(&writer, clientPublic);
    *next = writer.Size;
    return code;
}

static inline int xl6SshEcdhInitRead(const void* input, size_t length, const XL6SshRange* range,
                                    XL6SshEcdhInit* result)
{
    xbytesview payload;
    xsshecdhinit value;
    *result = (XL6SshEcdhInit){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshEcdhInitRead(payload, &value);
    if (code == XSSH_OK) {
        result->ClientPublic = xl6SshMessageRange(input, value.ClientPublic.Data, value.ClientPublic.Size);
    }
    return code;
}

static inline int xl6SshEcdhInitReadAll(const void* input, size_t length, XL6SshEcdhInit* result)
{
    return xl6SshEcdhInitRead(input, length, NULL, result);
}

static inline int xl6SshEcdhReplyWrite(void* output, size_t capacity, xbytesview serverHostKey, xbytesview serverPublic, xbytesview signature,
                                      size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshEcdhReplyWrite(&writer, serverHostKey, serverPublic, signature);
    *next = writer.Size;
    return code;
}

static inline int xl6SshEcdhReplyRead(const void* input, size_t length, const XL6SshRange* range,
                                    XL6SshEcdhReply* result)
{
    xbytesview payload;
    xsshecdhreply value;
    *result = (XL6SshEcdhReply){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshEcdhReplyRead(payload, &value);
    if (code == XSSH_OK) {
        result->ServerHostKey = xl6SshMessageRange(input, value.ServerHostKey.Data, value.ServerHostKey.Size);
        result->ServerPublic = xl6SshMessageRange(input, value.ServerPublic.Data, value.ServerPublic.Size);
        result->Signature = xl6SshMessageRange(input, value.Signature.Data, value.Signature.Size);
    }
    return code;
}

static inline int xl6SshEcdhReplyReadAll(const void* input, size_t length, XL6SshEcdhReply* result)
{
    return xl6SshEcdhReplyRead(input, length, NULL, result);
}

static inline int xl6SshKexTranscriptInit(xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si)
{
    xsshkextranscript value;
    return xrtSshKexTranscriptInit(&value, cv, sv, ci, si);
}

static inline int xl6SshKexTranscriptMeasure(xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si,
                                             size_t* required)
{
    xsshkextranscript transcript = {cv, sv, ci, si};
    *required = 0;
    return xrtSshKexTranscriptMeasure(&transcript, required);
}

static inline int xl6SshKexTranscriptWrite(void* output, size_t capacity, xbytesview cv, xbytesview sv,
                                           xbytesview ci, xbytesview si, size_t size,
                                           XL6SshKexTranscript* result, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    xsshkextranscript input = {cv, sv, ci, si}, value;
    *result = (XL6SshKexTranscript){0};
    int code = xrtSshKexTranscriptWrite(&writer, &input, &value);
    *next = writer.Size;
    if (code == XSSH_OK) {
        result->ClientVersion = xl6SshMessageRange(output, value.ClientVersion.Data, value.ClientVersion.Size);
        result->ServerVersion = xl6SshMessageRange(output, value.ServerVersion.Data, value.ServerVersion.Size);
        result->ClientKexInit = xl6SshMessageRange(output, value.ClientKexInit.Data, value.ClientKexInit.Size);
        result->ServerKexInit = xl6SshMessageRange(output, value.ServerKexInit.Data, value.ServerKexInit.Size);
    }
    return code;
}

/* Fixed-size native inputs have no length arguments. Check each span before
 * dispatch. Private and shared material stay in caller-owned mutable buffers. */
static inline int xl6SshCurve25519KeyPair(void* secret, size_t privateSize, void* publicKey, size_t publicSize)
{
    if (privateSize < XSSH_CURVE25519_PRIVATE_SIZE || publicSize < XSSH_CURVE25519_PUBLIC_SIZE)
        return XSSH_ERROR_SPACE;
    if (privateSize != XSSH_CURVE25519_PRIVATE_SIZE || publicSize != XSSH_CURVE25519_PUBLIC_SIZE)
        return XSSH_ERROR_ARGUMENT;
    return xrtSshCurve25519KeyPair(secret, publicKey);
}

static inline int xl6SshCurve25519Public(const void* secret, size_t privateSize, void* output, size_t capacity)
{
    if (privateSize != XSSH_CURVE25519_PRIVATE_SIZE) return XSSH_ERROR_ARGUMENT;
    if (capacity < XSSH_CURVE25519_PUBLIC_SIZE) return XSSH_ERROR_SPACE;
    if (capacity != XSSH_CURVE25519_PUBLIC_SIZE) return XSSH_ERROR_ARGUMENT;
    return xrtSshCurve25519Public(secret, output);
}

static inline int xl6SshCurve25519Shared(const void* secret, size_t privateSize,
                                         const void* peer, size_t peerSize, void* output, size_t capacity)
{
    if (privateSize != XSSH_CURVE25519_PRIVATE_SIZE || peerSize != XSSH_CURVE25519_PUBLIC_SIZE)
        return XSSH_ERROR_ARGUMENT;
    if (capacity < XSSH_CURVE25519_SHARED_SIZE) return XSSH_ERROR_SPACE;
    if (capacity != XSSH_CURVE25519_SHARED_SIZE) return XSSH_ERROR_ARGUMENT;
    xerror* prior = xrtTakeError();
    int code = xrtSshCurve25519Shared(secret, peer, output);
    const xerror* error = xrtGetError();
    if (prior) {
        xrtSetErrorTake(prior);
    } else if (code == XSSH_ERROR_PROTOCOL && error && xrtErrorKind(error) == XERR_PROTOCOL &&
               xrtErrorFind(error, "xrt.crypto", XCRYPTO_ERROR_KEY_AGREEMENT) == error) {
        xrtClearError();
    }
    return code;
}

static inline int xl6SshKexHashSha256(xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si,
                                      xbytesview hostKey, xbytesview client, xbytesview server,
                                      const void* shared, size_t length, void* output, size_t capacity)
{
    if (capacity < XSSH_SHA256_SIZE) return XSSH_ERROR_SPACE;
    xsshkexhashsha256 input = {cv, sv, ci, si, hostKey, client, server, {shared, length}};
    return xrtSshKexHashSha256(&input, output);
}

static inline int xl6SshKexDeriveSha256(void* output, size_t length, const void* shared, size_t sharedSize,
                                        xbytesview hash, xbytesview id, uint8 letter)
{
    if (hash.Size != XSSH_SHA256_SIZE || id.Size != XSSH_SHA256_SIZE) return XSSH_ERROR_ARGUMENT;
    return xrtSshKexDeriveSha256(output, length, (xbytesview){shared, sharedSize}, hash.Data, id.Data, letter);
}

#endif
