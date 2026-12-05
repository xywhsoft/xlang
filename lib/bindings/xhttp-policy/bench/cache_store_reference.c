#include "cache_store_reference.h"
#include <string.h>

static int finish(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpPolicyBenchSample* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpPolicyBenchSample){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

int xhttpPolicyBenchRecordCreate(xbytesview uri, xbytesview body, uint64 iterations, XhttpPolicyBenchSample* result)
{
    const xhttpcachepart part = {0, body};
    const xhttpcacherecordinput input = {
        .Key = {.Method = XRT_STR_INIT("GET"), .URI = {(const char*)uri.Data, uri.Size}},
        .Version = XHTTP_VERSION_1_1, .Status = 200, .Reason = XRT_STR_INIT("OK"),
        .Flags = XHTTP_CACHE_RECORD_HAS_LENGTH | XHTTP_CACHE_RECORD_COMPLETE,
        .Parts = &part, .PartCount = 1, .Length = body.Size
    };
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpcacherecord* record = xrtHttpCacheRecordCreate(&input);
        if (!record) return 0;
        checksum += xrtHttpCacheRecordLength(record);
        xrtHttpCacheRecordRelease(record);
    }
    return finish(&before, start, checksum, result);
}

int xhttpPolicyBenchRecordMatch(const xhttpcacherecord* record, xbytesview uri, const xhttpheaders* request,
    uint64 iterations, XhttpPolicyBenchSample* result)
{
    const xhttpcachekey key = {XRT_STR_LITERAL("GET"), {(const char*)uri.Data, uri.Size}, {0},
        xrtHttpHeadersData(request), xrtHttpHeadersCount(request)};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        if (xrtHttpCacheRecordMatches(record, &key)) ++checksum;
    }
    return finish(&before, start, checksum, result);
}

int xhttpPolicyBenchRecordPart(const xhttpcacherecord* record, uint64 iterations, XhttpPolicyBenchSample* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        const xhttpcachepart* part = xrtHttpCacheRecordPartAt(record, 0);
        if (!part) return 0;
        uint8* copy = xrtMalloc(part->Data.Size);
        if (!copy) return 0;
        memcpy(copy, part->Data.Data, part->Data.Size);
        checksum += part->Offset + part->Data.Size + copy[0];
        xrtFree(copy);
    }
    return finish(&before, start, checksum, result);
}

int xhttpPolicyBenchCacheHit(xhttpcache* cache, xbytesview uri, const xhttpheaders* request,
    uint64 iterations, XhttpPolicyBenchSample* result)
{
    const xhttpcachekey key = {XRT_STR_LITERAL("GET"), {(const char*)uri.Data, uri.Size}, {0},
        xrtHttpHeadersData(request), xrtHttpHeadersCount(request)};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpcacherecord* current;
        if (xrtHttpCacheGet(cache, &key, &current) != XHTTP_CACHE_LOOKUP_HIT) return 0;
        checksum += xrtHttpCacheRecordLength(current);
        xrtHttpCacheRecordRelease(current);
    }
    return finish(&before, start, checksum, result);
}

int xhttpPolicyBenchCacheReplace(xhttpcache* cache, xhttpcacherecord* first, xhttpcacherecord* second,
    uint64 iterations, XhttpPolicyBenchSample* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpcacheput status = xrtHttpCacheReplace(cache, first, second);
        if (status != XHTTP_CACHE_PUT_REPLACED) return 0;
        checksum += (uint64)status;
        xhttpcacherecord* previous = first;
        first = second;
        second = previous;
    }
    return finish(&before, start, checksum, result);
}
