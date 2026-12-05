#include "auth_fields_reference.h"
#include <string.h>

static xstrview wireView(xbytesview view) { return (xstrview){(const char*)view.Data, view.Size}; }

static int report(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpHeadersBenchResult* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpHeadersBenchResult){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

static bool copyViews(const xstrview* views, size_t count, uint64* checksum)
{
    unsigned char* result[3] = {0};
    size_t i = 0;
    for (; i < count; ++i) {
        result[i] = xrtMalloc(views[i].Size);
        if (!result[i]) break;
        memcpy(result[i], views[i].Data, views[i].Size);
    }
    bool copied = i == count;
    while (i) {
        --i;
        if (copied) *checksum += views[i].Size + result[i][0];
        xrtFree(result[i]);
    }
    return copied;
}

int xhttpBenchAuthParse(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpauth auth;
        if (!xrtHttpAuthParse(wireView(wire), &auth)) return 0;
        const xstrview values[] = {auth.Scheme, auth.Data};
        if (!copyViews(values, 2, &checksum)) return 0;
        checksum += auth.Kind;
    }
    return report(&before, start, checksum, result);
}

int xhttpBenchAuthWrite(xbytesview scheme, xbytesview data, void* output, size_t capacity,
    uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t size;
        if (!xrtHttpAuthWrite(wireView(scheme), wireView(data), output, capacity, &size)) return 0;
        checksum += size;
    }
    return report(&before, start, checksum, result);
}

int xhttpBenchExtParse(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpextvalue value;
        if (!xrtHttpExtValueParse(wireView(wire), &value)) return 0;
        const xstrview views[] = {value.Charset, value.Language, value.Encoded};
        if (!copyViews(views, 3, &checksum)) return 0;
    }
    return report(&before, start, checksum, result);
}

int xhttpBenchExtRead(xbytesview charset, xbytesview language, xbytesview data, void* output, size_t capacity,
    uint64 iterations, XhttpHeadersBenchResult* result)
{
    const xhttpextvalue value = {wireView(charset), wireView(language), wireView(data)};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t size;
        if (!xrtHttpExtValueRead(&value, output, capacity, &size)) return 0;
        checksum += size;
    }
    return report(&before, start, checksum, result);
}

int xhttpBenchExtBuild(xbytesview language, xbytesview bytes, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t size;
        char* text = xrtHttpExtValueBuild((xstrview){NULL, 0}, wireView(language), bytes, &size);
        if (!text) return 0;
        checksum += size + (unsigned char)text[0];
        xrtFree(text);
    }
    return report(&before, start, checksum, result);
}

int xhttpBenchDigestAlgorithm(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) checksum += xrtHttpDigestAlgorithmParse(wireView(wire));
    return report(&before, start, checksum, result);
}
