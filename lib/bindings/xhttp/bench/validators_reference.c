#include "validators_reference.h"

static void finish(double start, const xmemdebugsnapshot* before, uint64 checksum, XhttpHeadersBenchResult* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpHeadersBenchResult){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
}

int xhttpBenchTagParse(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xstrview wire = {(const char*)input.Data, input.Size};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpetag tag;
        if (!xrtHttpETagParse(wire, &tag)) return 0;
        char* owned = xrtMalloc(tag.Opaque.Size);
        if (!owned) return 0;
        memcpy(owned, tag.Opaque.Data, tag.Opaque.Size);
        checksum += tag.Opaque.Size + (uint8)owned[0] + tag.Weak;
        xrtFree(owned);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchTagBuild(xbytesview opaque, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xhttpetag tag = {{(const char*)opaque.Data, opaque.Size}, true};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t size;
        char* owned = xrtHttpETagBuild(&tag, &size);
        if (!owned) return 0;
        checksum += size + (uint8)owned[0];
        xrtFree(owned);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchTagList(xbytesview input, xbytesview opaque, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xstrview wire = {(const char*)input.Data, input.Size};
    xhttpetag tag = {{(const char*)opaque.Data, opaque.Size}, false};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        if (!xrtHttpETagListWeakHas(wire, &tag)) return 0;
        ++checksum;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchPrecondition(const xhttpheaders* headers, xbytesview opaque, uint64 iterations,
    XhttpHeadersBenchResult* result)
{
    const xhttprepresentation current = {
        .Exists = true, .HasETag = true, .ETag = {{(const char*)opaque.Data, opaque.Size}, false}
    };
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpprecondition decision = xrtHttpPreconditionsEvaluate(XRT_STR_LITERAL("GET"),
            xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), &current);
        if (decision == XHTTP_PRECONDITION_ERROR) return 0;
        checksum += decision;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchIfRange(xbytesview input, xbytesview opaque, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xstrview wire = {(const char*)input.Data, input.Size};
    const xhttprepresentation current = {
        .Exists = true, .HasETag = true, .ETag = {{(const char*)opaque.Data, opaque.Size}, false}
    };
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        if (!xrtHttpIfRangeMatch(wire, &current)) return 0;
        ++checksum;
    }
    finish(start, &before, checksum, result);
    return 1;
}
