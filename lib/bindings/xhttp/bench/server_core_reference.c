#include "server_core_reference.h"
#include <string.h>

static int finish(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpServerCoreMeasurement* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpServerCoreMeasurement){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

int xhttpBenchServerFeed(xbytesview input, uint64 iterations, XhttpServerCoreMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttp1serverexchange* exchange = xrtHttp1ServerExchangeCreate(NULL, NULL);
        if (!exchange) return 0;
        size_t size;
        xhttp1serverfeedstatus status = xrtHttp1ServerExchangeFeed(exchange, input, false, &size);
        xrtHttp1ServerExchangeDestroy(exchange);
        if (status != XHTTP1_SERVER_FEED_COMPLETE) return 0;
        checksum += size;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchServerTarget(const xhttpserverrequest* request, uint64 iterations, XhttpServerCoreMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttptarget target;
        if (!xrtHttpServerRequestParseTarget(request, &target)) return 0;
        checksum += target.Form + target.Flags + target.Path.Size + target.Query.Size;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchServerAuthority(const xhttpserverrequest* request, uint64 iterations, XhttpServerCoreMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpauthority authority;
        if (!xrtHttpServerRequestAuthority(request, &authority)) return 0;
        checksum += authority.Flags + authority.Port + authority.Host.Size;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchReplyFields(const xhttpreply* reply, uint64 iterations, XhttpServerCoreMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        const xhttpheaders* headers = xrtHttpReplyHeaders(reply);
        if (!headers) return 0;
        checksum += xrtHttpHeadersCount(headers);
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchServerFreeze(const xhttpserverrequest* request, const xhttpreply* reply,
    uint64 iterations, XhttpServerCoreMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttp1serverresponse* response = xrtHttp1ServerResponseCreate(request, reply);
        if (!response) return 0;
        checksum += 1 + xrtHttp1ServerResponseClose(response);
        xrtHttp1ServerResponseDestroy(response);
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchServerOutput(xhttp1serverresponse* response, size_t limit, uint64 iterations,
    XhttpServerCoreMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xbytesview output;
        if (xrtHttp1ServerResponseOutput(response, limit, &output) != XHTTP1_SERVER_OUTPUT_DATA || !output.Size)
            return 0;
        uint8* copy = xrtMalloc(output.Size);
        if (!copy) return 0;
        memcpy(copy, output.Data, output.Size);
        checksum += output.Size + copy[0];
        xrtFree(copy);
    }
    return finish(&before, start, checksum, result);
}
