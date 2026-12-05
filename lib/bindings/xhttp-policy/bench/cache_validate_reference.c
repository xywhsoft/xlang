#include "cache_validate_reference.h"
#include <string.h>

static void finish(double start, const xmemdebugsnapshot* before, uint64 checksum, XhttpPolicyBenchSample* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpPolicyBenchSample){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
}

static xhttpcacheentry entry(const xhttpheaders* headers)
{
    return (xhttpcacheentry){xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), 0, 0};
}

int xhttpPolicyBenchValidationPlan(const xhttpheaders* first, const xhttpheaders* second,
    uint64 iterations, XhttpPolicyBenchSample* result)
{
    const xhttpcacheentry entries[] = {entry(first), entry(second)};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpcachevalidateplan plan;
        if (xrtHttpCacheValidatePlan(entries, 2, false, &plan) == XHTTP_CACHE_VALIDATE_ERROR) return 0;
        checksum += plan.Actions + plan.ETagCount + plan.ETagSize;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpPolicyBenchValidation304(const xhttpheaders* response, const xhttpheaders* first, const xhttpheaders* second,
    void* output, size_t capacity, uint64 iterations, XhttpPolicyBenchSample* result)
{
    const xhttpcacheentry entries[] = {entry(first), entry(second)};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t selected;
        xhttpcacheupdatematch match = xrtHttpCache304Select(xrtHttpHeadersData(response), xrtHttpHeadersCount(response),
            entries, 2, output, capacity / sizeof(size_t), &selected);
        if (match == XHTTP_CACHE_UPDATE_MATCH_ERROR) return 0;
        checksum += match + selected;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpPolicyBenchCachedCondition(const xhttpheaders* request, const xhttpheaders* stored, uint64 iterations,
    XhttpPolicyBenchSample* result)
{
    const xhttpcacheentry candidate = entry(stored);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpprecondition decision = xrtHttpCachePreconditionsEvaluate(XRT_STR_LITERAL("GET"),
            xrtHttpHeadersData(request), xrtHttpHeadersCount(request), &candidate);
        if (decision == XHTTP_PRECONDITION_ERROR) return 0;
        checksum += decision;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpPolicyBenchInvalidationCursor(const xhttpheaders* response, xbytesview target, uint64 iterations,
    XhttpPolicyBenchSample* result)
{
    const xstrview uri = {(const char*)target.Data, target.Size};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpcacheinvalidatecursor cursor;
        xhttpcacheinvalidateitem item;
        xrtHttpCacheInvalidationCursorInit(&cursor);
        if (xrtHttpCacheInvalidationNext(XRT_STR_LITERAL("POST"), 204, uri,
                xrtHttpHeadersData(response), xrtHttpHeadersCount(response), &cursor, &item) != XHTTP_NEXT_ITEM) return 0;
        char* owned = xrtMalloc(item.Reference.Size);
        if (!owned) return 0;
        memcpy(owned, item.Reference.Data, item.Reference.Size);
        checksum += item.Reference.Size + item.Kind + (uint8)owned[0];
        xrtFree(owned);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpPolicyBenchInvalidationWrite(xbytesview target, xbytesview reference, void* output, size_t capacity,
    uint64 iterations, XhttpPolicyBenchSample* result)
{
    const xstrview uri = {(const char*)target.Data, target.Size};
    const xhttpcacheinvalidateitem item = {{(const char*)reference.Data, reference.Size}, 0,
        XHTTP_CACHE_INVALIDATE_LOCATION};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t written;
        if (!xrtHttpCacheInvalidationWrite(uri, &item, output, capacity, &written)) return 0;
        checksum += written;
    }
    finish(start, &before, checksum, result);
    return 1;
}
