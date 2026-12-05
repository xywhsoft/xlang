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

int xhttpBenchCMimeLookup(uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index)
        checksum += xrtMimeByExt(XRT_STR_LITERAL(".TXT")).Size;
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCMediaParse(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xstrview text = xl6XhttpBytesAsTextView(input);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xmediatype media;
        if (!xrtHttpMediaTypeParse(text, &media)) return 0;
        if (xrtHttpMediaTypeCompressible(&media)) ++checksum;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCMediaRange(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xstrview list = xl6XhttpBytesAsTextView(input);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpmediarange range;
        size_t startOffset = 0;
        if (xrtHttpMediaRangeNext(list, &startOffset, &range) != XHTTP_NEXT_ITEM) return 0;
        checksum += range.Quality;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCAcceptSelect(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    static const xstrview available[] = {XRT_STR_INIT("application/json"), XRT_STR_INIT("text/html"), XRT_STR_INIT("image/png")};
    const xhttpfield* fields = xrtHttpHeadersData(headers);
    size_t count = xrtHttpHeadersCount(headers);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t selected;
        if (xrtHttpAcceptSelect(fields, count, available, sizeof(available) / sizeof(available[0]), &selected)
            != XHTTP_NEXT_ITEM) return 0;
        checksum += selected;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCBodyCopy(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpbody* body = xrtHttpBodyCopy(input);
        if (!body) return 0;
        checksum += xrtHttpBodyLength(body);
        xrtHttpBodyDestroy(body);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCBodyNext(xhttpbody* body, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xhttpbodyreader* reader = xrtHttpBodyOpen(body);
    if (!reader) return 0;
    xhttpbodychunk chunk = {0};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        if (xrtHttpBodyNext(reader, 64, &chunk) != XHTTP_BODY_DATA) {
            xrtHttpBodyReaderDestroy(reader);
            return 0;
        }
        checksum += chunk.Size;
        xrtHttpBodyChunkRelease(&chunk);
    }
    finish(start, &before, checksum, result);
    xrtHttpBodyReaderDestroy(reader);
    return 1;
}
