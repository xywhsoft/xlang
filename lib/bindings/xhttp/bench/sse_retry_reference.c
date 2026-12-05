#include "sse_retry_reference.h"
#include <string.h>

static int finish(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpSseMeasurement* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpSseMeasurement){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

int xhttpBenchRetryAfter(xbytesview field, uint64 iterations, XhttpSseMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpretryafter retry;
        uint64 delay;
        if (!xrtHttpRetryAfterParse((xstrview){(const char*)field.Data, field.Size}, &retry) ||
            !xrtHttpRetryAfterDelay(&retry, 0, &delay)) return 0;
        checksum += delay;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchSseRead(xbytesview wire, uint64 iterations, XhttpSseMeasurement* result)
{
    xhttpsseparser* parser = xrtHttpSseParserCreate(NULL);
    if (!parser) return 0;
    size_t consumed;
    xhttpsseitem item;
    xhttpsseerrorinfo error;
    bool ok = xrtHttpSseParserRead(parser, wire, false, &consumed, &item, &error) == XHTTP_SSE_PARSE_ITEM;
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; ok && i < iterations; ++i) {
        xrtHttpSseParserReconnect(parser);
        ok = xrtHttpSseParserRead(parser, wire, false, &consumed, &item, &error) == XHTTP_SSE_PARSE_ITEM;
        if (ok) checksum += consumed + item.Kind;
    }
    if (ok) finish(&before, start, checksum, result);
    xrtHttpSseParserDestroy(parser);
    return ok;
}

static bool copyValue(xstrview value, xbytesview* result)
{
    if (!value.Size) return true;
    uint8* copy = xrtMalloc(value.Size);
    if (!copy) return false;
    memcpy(copy, value.Data, value.Size);
    *result = (xbytesview){copy, value.Size};
    return true;
}

int xhttpBenchSseSnapshot(xbytesview wire, uint64 iterations, XhttpSseMeasurement* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpsseparser* parser = xrtHttpSseParserCreate(NULL);
        if (!parser) return 0;
        size_t consumed;
        xhttpsseitem item;
        xhttpsseerrorinfo error;
        xbytesview copies[3] = {0};
        bool ok = xrtHttpSseParserRead(parser, wire, false, &consumed, &item, &error) == XHTTP_SSE_PARSE_ITEM &&
            copyValue(item.Message.Type, &copies[0]) && copyValue(item.Message.Data, &copies[1]) &&
            copyValue(item.Message.LastEventId, &copies[2]);
        xrtHttpSseParserDestroy(parser);
        for (size_t field = 0; field < 3; ++field) {
            if (copies[field].Data) checksum += copies[field].Size + copies[field].Data[0];
            xrtFree((void*)copies[field].Data);
        }
        if (!ok) return 0;
    }
    return finish(&before, start, checksum, result);
}
