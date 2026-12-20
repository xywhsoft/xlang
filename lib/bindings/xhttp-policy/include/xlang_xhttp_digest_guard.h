#ifndef XLANG_XHTTP_DIGEST_GUARD_H
#define XLANG_XHTTP_DIGEST_GUARD_H

#include "xlang_xhttp_policy.h"
#include "xlang_xhttp_auth.h"
#include <string.h>

extern const XL6_ForeignViewDescriptorV1 xl6XhttpReplayPolicy;

static inline int xl6XhttpReplayOpen(const xhttpdigestreplayconfig* config, xhttpdigestreplay** output)
{
    *output = xrtHttpDigestReplayCreate(config);
    return *output ? 0 : -1;
}

static inline int xl6XhttpReplayOpenDefault(xhttpdigestreplay** output)
{
    return xl6XhttpReplayOpen(NULL, output);
}

/* The native fixed-size key and salt parameters carry no length. Validate the
 * entire slice before passing the address on to XRT. */
static inline int xl6XhttpReplayKey(xbytesview user, xbytesview nonce, xbytesview client,
    void* output, size_t capacity, size_t* size)
{
    xhttpdigestreplaykey key;
    *size = sizeof(key);
    if (output && capacity < sizeof(key)) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    if (!xrtHttpDigestReplayKey(xl6XhttpBytesAsTextView(user), xl6XhttpBytesAsTextView(nonce),
            xl6XhttpBytesAsTextView(client), &key)) return 0;
    if (output) memcpy(output, key.Bytes, sizeof(key.Bytes));
    return 1;
}

static inline int xl6XhttpReplayCheckKey(xhttpdigestreplay* replay, xbytesview key,
    uint32 count, int64 issued, int64 now)
{
    xhttpdigestreplaykey fixed;
    if (key.Size != sizeof(fixed.Bytes)) {
        xrtSetErrorKind(XERR_RANGE);
        return XHTTP_DIGEST_REPLAY_ERROR;
    }
    memcpy(fixed.Bytes, key.Data, sizeof(fixed.Bytes));
    return xrtHttpDigestReplayCheckKey(replay, &fixed, count, issued, now);
}

static inline int xl6XhttpReplayCheck(xhttpdigestreplay* replay, xbytesview user,
    xbytesview nonce, xbytesview client, uint32 count, int64 issued, int64 now)
{
    return xrtHttpDigestReplayCheck(replay, xl6XhttpBytesAsTextView(user),
        xl6XhttpBytesAsTextView(nonce), xl6XhttpBytesAsTextView(client), count, issued, now);
}

static inline int xl6XhttpReplayStats(xhttpdigestreplay* replay, xhttpdigestreplaystats* stats)
{
    return xrtHttpDigestReplayStats(replay, stats) ? 1 : 0;
}

static inline int xl6XhttpNonceWrite(xbytesview key, xbytesview context, int64 issued, xbytesview salt,
    void* output, size_t capacity, size_t* size)
{
    if (salt.Size != XHTTP_DIGEST_NONCE_SALT_SIZE) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    return xrtHttpDigestNonceWrite(key, context, issued, salt.Data, output, capacity, size) ? 1 : 0;
}

static inline int xl6XhttpNonceCreate(xbytesview key, xbytesview context, int64 issued,
    void* output, size_t capacity, size_t* size)
{
    return xrtHttpDigestNonceCreate(key, context, issued, output, capacity, size) ? 1 : 0;
}

static inline int xl6XhttpNonceVerify(xbytesview nonce, xbytesview key, xbytesview context, int64 now,
    int64 lifetime, int64 skew, int64* issued)
{
    *issued = 0;
    return xrtHttpDigestNonceVerify(xl6XhttpBytesAsTextView(nonce), key, context, now, lifetime, skew, issued);
}

#endif
