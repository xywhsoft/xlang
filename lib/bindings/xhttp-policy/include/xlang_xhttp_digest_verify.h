#ifndef XLANG_XHTTP_DIGEST_VERIFY_H
#define XLANG_XHTTP_DIGEST_VERIFY_H

#include "xlang_xhttp_digest_policy.h"

/* The decoded slices are validated before constructing a temporary XRT
 * descriptor. None of these views escape a single synchronous call. */
int xl6XhttpDigestCheck(const XL6XhttpDigestCredentials*, const void*, size_t,
    const XL6XhttpDigestChallenge*, const void*, size_t,
    xbytesview, xbytesview, xbytesview, xbytesview, uint32);
int xl6XhttpDigestCheckNonce(const XL6XhttpDigestCredentials*, const void*, size_t,
    const XL6XhttpDigestChallenge*, const void*, size_t,
    xbytesview, xbytesview, xbytesview, xbytesview, xbytesview, int64, int64,
    int64, xbytesview, uint32, int64*);
int xl6XhttpDigestHeader(const XL6XhttpDigestChallenge*, const void*, size_t,
    const XL6XhttpDigestChoice*, xbytesview, xbytesview, xbytesview, xbytesview, xbytesview,
    uint32, xbytesview, uint32, xbytesview, void*, size_t, size_t*);

static inline int xl6XhttpDigestProofText(uint32 algorithm, uint32 qop, uint32 count,
    xbytesview secret, xbytesview nonce, xbytesview cnonce, xbytesview target,
    xbytesview entity, bool response, xbytesview method, void* output, size_t capacity, size_t* size)
{
    xhttpdigestproof proof = {
        .Algorithm = algorithm, .Qop = qop, .NonceCount = count,
        .Secret = xl6XhttpBytesAsTextView(secret), .Nonce = xl6XhttpBytesAsTextView(nonce),
        .Cnonce = xl6XhttpBytesAsTextView(cnonce), .Uri = xl6XhttpBytesAsTextView(target),
        .EntityHash = xl6XhttpBytesAsTextView(entity)
    };
    return response ? xrtHttpDigestRspAuth(&proof, output, capacity, size)
        : xrtHttpDigestRequest(&proof, xl6XhttpBytesAsTextView(method), output, capacity, size);
}

#endif
