#include "headers_reference.h"

static void finish(double start, const xmemdebugsnapshot* before, uint64 checksum, XhttpHeadersBenchResult* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpHeadersBenchResult){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
}

int xhttpBenchCCold(xbytesview block, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpheaders* headers = xrtHttpHeadersParse(xl6XhttpBytesAsTextView(block), NULL, NULL);
        if (!headers) return 0;
        checksum += xrtHttpHeadersCount(headers);
        xrtHttpHeadersDestroy(headers);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCValue(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        const xhttpfield* field = xrtHttpHeadersGet(headers, XRT_STR_LITERAL("x-marker"));
        if (!field) return 0;
        checksum += field->Value.Size;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCSelect(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    static const xstrview tags[] = {XRT_STR_INIT("en-GB"), XRT_STR_INIT("fr-CA"), XRT_STR_INIT("en-US")};
    const xhttpfield* fields = xrtHttpHeadersData(headers);
    size_t count = xrtHttpHeadersCount(headers);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t selected;
        if (xrtHttpAcceptLanguageSelect(fields, count, tags, sizeof(tags) / sizeof(tags[0]), &selected)
            != XHTTP_NEXT_ITEM) return 0;
        checksum += selected;
    }
    finish(start, &before, checksum, result);
    return 1;
}
