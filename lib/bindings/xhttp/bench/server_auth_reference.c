#include "server_auth_reference.h"
#include <string.h>

static int finish(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpServerAuthMeasurement* result)
{
    const double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpServerAuthMeasurement){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

int xhttpBenchServerBasic(const xhttpserverrequest* request, void* decoded, size_t capacity,
    uint64 iterations, XhttpServerAuthMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    const double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t size;
        xhttpbasicauth fields;
        if (xrtHttpServerRequestBasicAuth(request, decoded, capacity, &size, &fields) != XHTTP_NEXT_ITEM) return 0;
        checksum += size + fields.User.Size + fields.Password.Size;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchServerBearer(const xhttpserverrequest* request, uint64 iterations, XhttpServerAuthMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    const double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xstrview token;
        if (xrtHttpServerRequestProxyBearerAuth(request, &token) != XHTTP_NEXT_ITEM || !token.Size) return 0;
        uint8* copy = xrtMalloc(token.Size);
        if (!copy) return 0;
        memcpy(copy, token.Data, token.Size);
        checksum += token.Size + copy[0];
        xrtFree(copy);
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchServerDigest(const xhttpserverrequest* request, void* decoded, size_t capacity,
    uint64 iterations, XhttpServerAuthMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    const double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t size;
        xhttpdigestauth fields;
        if (xrtHttpServerRequestProxyDigestAuth(request, decoded, capacity, &size, &fields) != XHTTP_NEXT_ITEM)
            return 0;
        checksum += size + fields.Username.Size + fields.AlgorithmName.Size + fields.NonceCount;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchReplyChallenge(xhttpreply* reply, xbytesview realm, uint64 iterations,
    XhttpServerAuthMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    const double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        const xhttpbearerchallenge challenge = {
            .Flags = XHTTP_BEARER_HAS_REALM, .Realm = {(const char*)realm.Data, realm.Size}
        };
        if (!xrtHttpReplyAddBearerChallenge(reply, &challenge)) return 0;
        checksum += xrtHttpReplyRemoveHeader(reply, XRT_STR_LITERAL("WWW-Authenticate"));
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchReplyDigestInfo(xhttpreply* reply, xbytesview nextNonce, uint64 iterations,
    XhttpServerAuthMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    const double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        const xhttpdigestinfo info = {
            .Flags = XHTTP_DIGEST_INFO_HAS_NEXT_NONCE, .Algorithm = XHTTP_DIGEST_ALGORITHM_MD5,
            .Qop = XHTTP_DIGEST_QOP_NONE, .NextNonce = {(const char*) nextNonce.Data, nextNonce.Size}
        };
        if (!xrtHttpReplySetProxyDigestInfo(reply, &info)) return 0;
        checksum += xrtHttpReplyHeaderCount(reply);
    }
    return finish(&before, start, checksum, result);
}
