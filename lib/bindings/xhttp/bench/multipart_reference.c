#include "multipart_reference.h"

static int finish(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpMultipartMeasurement* output)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *output = (XhttpMultipartMeasurement){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

int xhttpBenchFormParse(xbytesview input, const xmultipartboundary* boundary, uint64 iterations,
    XhttpMultipartMeasurement* output)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xformdata* form = xrtFormDataParse(input, boundary, NULL, NULL, NULL);
        if (!form) return 0;
        checksum += xrtFormDataCount(form) + xrtFormDataMetadata(form);
        xrtFormDataDestroy(form);
    }
    return finish(&before, start, checksum, output);
}

int xhttpBenchMultipartBatch(const xvalue* input, const xmultipartboundary* boundary, uint64 iterations,
    XhttpMultipartMeasurement* output)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xbytesview bytes;
        size_t count;
        if (!xrtValueGetBytes(input, &bytes) ||
            !xrtMultipartParse(bytes, boundary, NULL, 0, &count, NULL, NULL) || count != 2) return 0;
        xmultipartpart* parts = xrtMalloc(count * sizeof(*parts));
        if (!parts) return 0;
        if (!xrtMultipartParse(bytes, boundary, parts, count, &count, NULL, NULL)) {
            xrtFree(parts);
            return 0;
        }
        xvalue* retained = xrtValueRetain(input);
        if (!retained) {
            xrtFree(parts);
            return 0;
        }
        checksum += count + parts[1].Body.Size + parts[1].HeaderCount +
            (size_t)(parts[1].Body.Data - bytes.Data);
        xrtValueRelease(retained);
        xrtFree(parts);
    }
    return finish(&before, start, checksum, output);
}

int xhttpBenchFormBody(const xformdata* form, const xmultipartboundary* boundary, uint64 iterations,
    XhttpMultipartMeasurement* output)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpbody* body = xrtFormDataBody(form, boundary);
        if (!body) return 0;
        checksum += xrtHttpBodyLength(body);
        xrtHttpBodyDestroy(body);
    }
    return finish(&before, start, checksum, output);
}

int xhttpBenchMultipartField(const xmultipartboundary* boundary, void* buffer, size_t capacity,
    uint64 iterations, XhttpMultipartMeasurement* output)
{
    const xbytesview body = {(const uint8*)"black tea", 9};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t written;
        if (!xrtMultipartFieldWrite(boundary, XRT_STR_LITERAL("drink"), body, buffer, capacity, &written)) return 0;
        checksum += written;
    }
    return finish(&before, start, checksum, output);
}
