#include "client_reference.h"
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl6_native_handle.h>
#include <xl_foreign_net.h>
#include <string.h>

static int finish(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpClientMeasurement* output)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *output = (XhttpClientMeasurement){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

typedef struct TlsMeasurement {
    uint64 iterations;
    XhttpClientMeasurement* output;
} TlsMeasurement;

static bool measureOpenTls(xnetengine* engine, const xtlsclientconfig* tls, void* opaque)
{
    TlsMeasurement* sample = opaque;
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < sample->iterations; ++i) {
        xhttpclient* client = xrtHttpClientCreateTls(engine, tls->Context, tls->Verifier);
        if (!client) return false;
        checksum += 1 + xrtHttpClientState(client);
        bool drained = xrtHttpClientDrain(client);
        xrtHttpClientDestroy(client);
        if (!drained) return false;
    }
    return finish(&before, start, checksum, sample->output);
}

int xhttpClientBenchOpenTls(xvalue* engine, xvalue* context, uint64 iterations, XhttpClientMeasurement* output)
{
    const xstrview key = XRT_STR_LITERAL("handle");
    TlsMeasurement sample = {iterations, output};
    return xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, key), xrtValueObjectGet(context, key),
        measureOpenTls, &sample);
}

int xhttpClientBenchOpen(xvalue* engine, uint64 iterations, XhttpClientMeasurement* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return 0;
    XL6_ExecutionScopeV1 scope = {0};
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    bool ok = entered;
    if (entered) {
        xmemdebugsnapshot before;
        xrtMemDebugSnapshot(&before);
        double start = xrtTimer();
        uint64 checksum = 0;
        for (uint64 i = 0; i < iterations; ++i) {
            xhttpclient* client = xrtHttpClientCreate(scope.engine, NULL);
            if (!client) { ok = false; break; }
            checksum += 1 + xrtHttpClientState(client);
            ok = xrtHttpClientDrain(client);
            xrtHttpClientDestroy(client);
            if (!ok) break;
        }
        if (ok) finish(&before, start, checksum, output);
        xl6ExecutionResourceLeaveV1(&scope);
    }
    bool ended = xl6NativeHandleAccessEndV1(&access);
    return ok && ended;
}

int xhttpClientBenchStats(const xhttpclient* client, uint64 iterations, XhttpClientMeasurement* output)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpclientstats stats;
        if (!xrtHttpClientStats(client, &stats)) return 0;
        checksum += stats.RequestsCompleted + stats.ConnectionsOpened + stats.IdleConnections;
    }
    return finish(&before, start, checksum, output);
}

int xhttpClientBenchResult(const xfuture* future, uint64 iterations, XhttpClientMeasurement* output)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xfutureresult observed;
        if (!xrtFutureResult(future, &observed) || observed.State != XFUTURE_RESOLVED) return 0;
        xhttpresult* result = xrtHttpResultRef(observed.Value);
        if (!result) return 0;
        xhttpcallinfo info;
        bool ok = xrtHttpResultInfo(result, &info);
        xrtHttpResultDestroy(result);
        if (!ok) return 0;
        checksum += info.ResponseBodyBytes + info.State;
    }
    return finish(&before, start, checksum, output);
}

int xhttpClientBenchRetry(xhttpclient* client, xstrview url, uint64 iterations, XhttpClientMeasurement* output)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpresult* result = xrtHttpClientGetSync(client, url, NULL);
        if (!result) return 0;
        xhttpcallinfo info;
        bool observed = xrtHttpResultInfo(result, &info);
        xhttpresponse* response = xrtHttpResultTakeResponse(result);
        xrtHttpResultDestroy(result);
        if (!response) return 0;
        uint16 status = xrtHttpResponseStatus(response);
        xbytesview body = xrtHttpResponseBody(response);
        uint8* copy = NULL;
        if (observed && info.Retries == 1 && status == 200 && body.Size == 5 && !memcmp(body.Data, "ready", 5)) {
            copy = xrtMalloc(body.Size);
            if (copy) memcpy(copy, body.Data, body.Size);
        }
        xrtHttpResponseDestroy(response);
        if (!copy) return 0;
        checksum += info.Retries + status + body.Size + copy[0];
        xrtFree(copy);
    }
    return finish(&before, start, checksum, output);
}
