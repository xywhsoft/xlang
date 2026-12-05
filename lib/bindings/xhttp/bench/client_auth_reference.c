#include "client_auth_reference.h"
#include <string.h>

static int finish(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpClientAuthMeasurement* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpClientAuthMeasurement){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

int xhttpBenchRequestBearer(xhttprequest* request, xbytesview token, uint64 iterations,
    XhttpClientAuthMeasurement* result)
{
    const xstrview view = {(const char*)token.Data, token.Size};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        if (!xrtHttpRequestSetBearerAuth(request, view)) return 0;
        checksum += 1;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchResponseBasic(const xhttpresponse* response, void* decoded, size_t capacity, uint64 iterations,
    XhttpClientAuthMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpauthcursor cursor = {0};
        xhttpbasicchallenge basic;
        size_t size;
        if (xrtHttpResponseBasicChallengeNext(response, &cursor, decoded, capacity, &size, &basic) != XHTTP_NEXT_ITEM)
            return 0;
        checksum += cursor.FieldIndex + size + basic.Realm.Size + basic.Utf8;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchResponseDigest(const xhttpresponse* response, void* decoded, size_t capacity, uint64 iterations,
    XhttpClientAuthMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpauthcursor cursor = {0};
        xhttpdigestchallenge digest;
        size_t size;
        if (xrtHttpResponseDigestChallengeNext(response, &cursor, decoded, capacity, &size, &digest) != XHTTP_NEXT_ITEM)
            return 0;
        checksum += cursor.FieldIndex + size + digest.Algorithm + digest.AlgorithmName.Size + digest.Realm.Size;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchResponseName(const xhttpresponse* response, uint64 iterations, XhttpClientAuthMeasurement* result)
{
    xhttpauthcursor cursor = {0};
    xhttpdigestchallenge digest;
    size_t size;
    if (xrtHttpResponseDigestChallengeNext(response, &cursor, NULL, 0, &size, &digest) != XHTTP_NEXT_ITEM ||
        !digest.AlgorithmName.Data || !digest.AlgorithmName.Size) return 0;
    const xstrview name = digest.AlgorithmName;
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        uint8* copy = xrtMalloc(name.Size);
        if (!copy) return 0;
        memcpy(copy, name.Data, name.Size);
        checksum += name.Size + copy[0];
        xrtFree(copy);
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchResponseInfo(const xhttpresponse* response, void* decoded, size_t capacity, uint64 iterations,
    XhttpClientAuthMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpdigestinfo info;
        size_t size;
        if (xrtHttpResponseDigestInfo(response, XHTTP_DIGEST_ALGORITHM_SHA256, decoded, capacity, &size, &info)
            != XHTTP_NEXT_ITEM) return 0;
        checksum += size + info.Flags + info.NextNonce.Size;
    }
    return finish(&before, start, checksum, result);
}
