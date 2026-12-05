#include "vary_forward_reference.h"

static void finish(double start, const xmemdebugsnapshot* before, uint64 checksum, XhttpHeadersBenchResult* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpHeadersBenchResult){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
}

int xhttpBenchVaryPlan(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpvaryplan plan;
        if (!xrtHttpVaryPlan(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), &plan)) return 0;
        checksum += plan.JoinedSize + plan.NameCount;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchVaryFirst(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpvarycursor cursor;
        xhttpvaryitem item;
        xrtHttpVaryCursorInit(&cursor);
        if (xrtHttpVaryNext(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), &cursor, &item) !=
            XHTTP_NEXT_ITEM) return 0;
        char* owned = xrtMalloc(item.Name.Size);
        if (!owned) return 0;
        memcpy(owned, item.Name.Data, item.Name.Size);
        checksum += item.Name.Size + (uint8)owned[0];
        xrtFree(owned);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchVaryWrite(const xhttpheaders* headers, void* output, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t written;
        if (!xrtHttpVaryWrite(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), output, capacity, &written))
            return 0;
        checksum += written;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchForwardField(const xhttpheaders* headers, xbytesview name, uint64 iterations,
    XhttpHeadersBenchResult* result)
{
    xstrview field = {(const char*)name.Data, name.Size};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpnext status = xrtHttpHopField(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), field);
        if (status == XHTTP_NEXT_ERROR) return 0;
        checksum += status;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchForwardBudget(xbytesview value, void* output, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result)
{
    xstrview field = {(const char*)value.Data, value.Size};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        uint64 next;
        size_t written;
        if (xrtHttpMaxForwardsUpdate(field, 10, &next) != XHTTP_FORWARD_NEXT ||
            !xrtHttpMaxForwardsWrite(next, output, capacity, &written)) return 0;
        checksum += next + written;
    }
    finish(start, &before, checksum, result);
    return 1;
}
