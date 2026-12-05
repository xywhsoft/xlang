#include "server_fields_reference.h"

static int finish(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpServerFieldsMeasurement* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpServerFieldsMeasurement){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

#define SERVER_PARAMS(Name, Native) \
int xhttpBenchServer##Name(const xhttpserverrequest* request, uint64 iterations, XhttpServerFieldsMeasurement* result) \
{ \
    xmemdebugsnapshot before; \
    xrtMemDebugSnapshot(&before); \
    double start = xrtTimer(); \
    uint64 checksum = 0; \
    for (uint64 i = 0; i < iterations; ++i) { \
        xqueryparams* params = Native(request, NULL, NULL); \
        if (!params) return 0; \
        checksum += xrtQueryParamsCount(params); \
        xrtQueryParamsDestroy(params); \
    } \
    return finish(&before, start, checksum, result); \
}

SERVER_PARAMS(Query, xrtHttpServerRequestQueryParams)
SERVER_PARAMS(Form, xrtHttpServerRequestForm)
#undef SERVER_PARAMS

int xhttpBenchServerFormOffset(const xhttpserverrequest* request, void* offset, size_t capacity,
    uint64 iterations, XhttpServerFieldsMeasurement* result)
{
    if (!offset || capacity < sizeof(size_t)) return 0;
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xqueryparams* params = xrtHttpServerRequestForm(request, NULL, offset);
        if (!params) return 0;
        size_t consumed;
        memcpy(&consumed, offset, sizeof(consumed));
        checksum += xrtQueryParamsCount(params) + consumed;
        xrtQueryParamsDestroy(params);
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchServerCookie(const xhttpserverrequest* request, uint64 iterations, XhttpServerFieldsMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xcookiepair pair;
        if (xrtHttpServerRequestCookie(request, XRT_STR_LITERAL("theme"), &pair) != XCOOKIE_NEXT_ITEM) return 0;
        uint8* name = xrtMalloc(pair.Name.Size);
        if (!name) return 0;
        uint8* value = xrtMalloc(pair.Value.Size);
        if (!value) {
            xrtFree(name);
            return 0;
        }
        memcpy(name, pair.Name.Data, pair.Name.Size);
        memcpy(value, pair.Value.Data, pair.Value.Size);
        checksum += pair.Name.Size + pair.Value.Size + name[0] + value[0];
        xrtFree(value);
        xrtFree(name);
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchServerCookieBatch(const xhttpserverrequest* request, uint64 iterations, XhttpServerFieldsMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t count;
        if (!xrtHttpServerRequestCookies(request, NULL, 0, &count)) return 0;
        xcookiepair* pairs = xrtMalloc(count * sizeof(*pairs));
        if (!pairs) return 0;
        if (!xrtHttpServerRequestCookies(request, pairs, count, &count)) {
            xrtFree(pairs);
            return 0;
        }
        xhttpserverrequest* kept = xrtHttpServerRequestRef((xhttpserverrequest*)request);
        if (!kept) {
            xrtFree(pairs);
            return 0;
        }
        checksum += count;
        xrtHttpServerRequestDestroy(kept);
        xrtFree(pairs);
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchServerContentType(const xhttpserverrequest* request, uint64 iterations, XhttpServerFieldsMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xmediatype type;
        if (xrtHttpServerRequestContentType(request, &type) != XHTTP_NEXT_ITEM) return 0;
        checksum += type.Type.Size + type.Subtype.Size + type.Parameters.Size;
    }
    return finish(&before, start, checksum, result);
}
